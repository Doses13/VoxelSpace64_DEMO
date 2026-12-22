#include "Flora.hlsli"
#include "TerrainBiomes.hlsli"
Texture2D<float> heights[15] : register(t0);
Texture2D<float> water[15] : register(t16);
RWStructuredBuffer<Plant> plants : register(u0);
RWByteAddressBuffer arguments : register(u1);

RWStructuredBuffer<DrawRef> refs : register(u2);
RWByteAddressBuffer nearby : register(u3);
SamplerState terrainLinear : register(s0);

void Emit(uint model,uint slot,float fade)
{
    if(fade==0) return;
    DrawRef item;
    item.slot=slot;
    item.fade=fade;
    uint index;
    arguments.InterlockedAdd(16*model+4,1,index);
    refs[DrawBase(model)+index]=item;
}

float2 TerrainUV(float2 local,uint lod)
{
    float4 tile=levels[lod];
    return ((local-tile.xy)/tile.z+.5)/tile.w;
}

// Fit the roots to streamed terrain while keeping site coordinates fixed.
[numthreads(8,8,1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    // Each layer owns a disjoint set of meshes, one instance per cell at most.
    static const float steps[12]={7,1.25,7.3,1.75,1.05,CliffSpacing,.89,1.82,3.68,1.48,FlowerSpacing,1.12};
    static const uint salts[12]={1433,2371,2917,2939,2963,CliffSalt,3037,3101,3119,3163,FlowerSalt,3203};
    uint layer=id.z;
    uint side=layers[layer].x;
    if(any(id.xy>=side)) return;
    uint slot=layers[layer].y+id.y*side+id.x;
    float spacing=steps[layer], range=min(limit,spacing*(side*.5-4));
    if(layer<2 && abs(origin.y-seaLevel-140)>140+range) return;
    int2 cell=int2(floor((origin.xz+offset)/spacing))+int2(id.xy)-int(side/2);
    uint salt=salts[layer];
    float2 p=PlantSite(cell,spacing,salt);
    float2 local=p-offset;
    float horizontal=distance(local,origin.xz);
    if(horizontal>range) return;

    // Preserve near site choices. Beyond the original footprint, stagger
    // the move to coarser resident height tiles across individual sites.
    float reach=max(spacing*60,horizontal*(1+.18*Random(cell,salt+21)));
    uint lod=NonUniformResourceIndex(min(levelCount-1,uint(ceil(log2(max(1,reach/lodRadius))))));
    float4 tile=levels[lod];
    int2 ij=int2(round((local-tile.xy)/tile.z));
    if(any(ij<1) || any(ij>=int(tile.w)-1)) return;
    float h=heights[lod].Load(int3(ij,0));
    float plane=water[lod].Load(int3(ij,0));
    float elevation=h-seaLevel;
    // Leave the whole local shadow volume intact even behind the viewer.
    // Reject offscreen distant cells before evaluating all habitat noises.
    bool collect=(flags&4) && horizontal<12 && (layer<=2 || layer==5 || layer==8);
    bool caster=((flags&2) && horizontal<225) || collect;
    if(!caster && layer!=7)
    {
        float4 clipPos=mul(float4(local.x,h,local.y,1),wvp);
        float margin=(layer==2?81:layer==0||layer==5?26:layer==8?20:6)*cullScale;
        if(any(abs(clipPos.xy)>clipPos.w+margin)) return;
    }
    if(layer==7)
    {
        // Locate plunge pools by a rapid rise of the water surface
        // behind a submerged point. Ignore dry banks and level lakes.
        if(plane<=seaLevel+.6 || h>=plane-.12 || abs(plane-origin.y)>range) return;
        float2 ax=float2(3.7,0);
        float2 rise=float2(water[lod].SampleLevel(terrainLinear,TerrainUV(local+ax,lod),0)-
                           water[lod].SampleLevel(terrainLinear,TerrainUV(local-ax,lod),0),
                           water[lod].SampleLevel(terrainLinear,TerrainUV(local+ax.yx,lod),0)-
                           water[lod].SampleLevel(terrainLinear,TerrainUV(local-ax.yx,lod),0));
        if(length(rise)<4) return;
        float2 dir=-normalize(rise);
        float uphill=water[lod].SampleLevel(terrainLinear,TerrainUV(local-3.7*dir,lod),0);
        float pool=water[lod].SampleLevel(terrainLinear,TerrainUV(local+2*dir,lod),0);
        if(uphill-plane<4 || abs(plane-pool)>1.2) return;
        Plant spray=(Plant)0;
        spray.root=float3(local.x,plane+.09,local.y);
        spray.rotation=dir;
        spray.scale=.76+1.25*Random(cell,salt+5);
        spray.tint=Random(cell,salt+6);
        plants[slot]=spray;
        Emit(19,slot,1-smoothstep(.64*range,range,distance(spray.root,origin)));
        return;
    }
    if(h<=plane-.42 || abs(h-origin.y)>range) return;
    float2 slope=float2(heights[lod].Load(int3(ij+int2(1,0),0))-heights[lod].Load(int3(ij-int2(1,0),0)),
                        heights[lod].Load(int3(ij+int2(0,1),0))-heights[lod].Load(int3(ij-int2(0,1),0)))/(2*tile.z);
    float cover=smoothstep(-.38,.32,Grove(p));
    Habitat b=Habitats(p,elevation,h-plane,length(slope),plane>seaLevel);
    if(h<=plane+.06 && (layer!=2 || b.inlet<.55)) return;
    float edge=plane>seaLevel ? 1-smoothstep(2,12,h-plane) : 0;
    float gallery=RiverCover(p,edge);
    float jungle=max(Rainforest(p,b,cover),.79*gallery);
    float path=JunglePath(p)*smoothstep(.1,.37,jungle);
    float thicket=smoothstep(.06,.55,jungle);
    float clearing=smoothstep(-.49,.26,Noise(p/11,3299));
    float density=0;
    uint model=0;
    float choose=Random(cell,salt+4);
    float tint=Random(cell,salt+7);
    float bloom=0;
#ifdef VS64_ARCHIPELAGO_V2
    float3 woods=StandMix(p);
#endif
    if(layer==0)
    {
        if(plane>seaLevel || elevation<1.2)return;
        density=PalmDensity(p,cover,elevation)*(1-b.inlet-b.dry-b.ravine);
        model=NeighbourRoll(p,36,3540,choose,thicket)<.43 ? 1 : 0;
    }
    else if(layer==1)
    {
#ifdef VS64_ARCHIPELAGO_V2
        if(elevation<1.7 || h-plane<.38) return;
#else
        if(plane>seaLevel || elevation<2.8)return;
#endif
        // Tight hibiscus clumps fit the narrow strip behind the beach.
        // Inland, the same small groups merge into larger stands.
        float seed=Noise(p/6,391);
        float strand=smoothstep(.12,.52,seed)*(.13+.68*cover);
        float inland=smoothstep(.19,.56,Noise(p/17,392)+.39*seed)*(.25+.62*cover);
        density=lerp(inland,strand,Strand(elevation))*Lowland(elevation)*(1-b.inlet-b.dry-b.ravine);
#ifdef VS64_ARCHIPELAGO_V2
        float margin=4*cover*(1-cover);
        float stand=smoothstep(.19,.51,Noise(p/31,9361)+.32*seed);
        float sunny=woods.z*b.forest*(.46*cover+.61*margin)*Lowland(elevation);
        density=max(.55*density,stand*(.74*margin+.63*b.strand+.6*b.lake+.41*edge+sunny));
#endif
        model=2;
    }
    else if(layer==2)
    {
        float3 mix=ForestMix(p,b,cover,jungle);
        density=mix.x+mix.y+mix.z;
        model=choose*density<mix.x ? 3 : choose*density<mix.x+mix.y ? 4 : 5;
    }
    else if(layer==3)
    {
        float fern=b.ravine*.83+b.cloud*.68+b.inlet*.36+b.forest*.41;
        float broad=b.forest*.39+b.lake*.48+b.ravine*.62;
#ifdef VS64_ARCHIPELAGO_V2
        fern*=.78+1.52*woods.y;
        broad*=.72+.97*woods.x;
#endif
        density=(fern+broad)*cover*smoothstep(-.6,.4,Noise(p/12,2969))+.31*thicket;
        model=NeighbourRoll(p,12,3542,choose,thicket)*(fern+broad)<fern ? 6 : 7;
#ifdef VS64_ARCHIPELAGO_V2
        // Tangled colonies replace some of the smaller rosettes. Follow
        // stream banks, humid glades and the sheltered side of the strand.
        float damp=saturate(b.forest+.86*b.lake+b.ravine+.56*b.strand+.45*b.cloud);
        float colony=smoothstep(.04,.5,Noise(p/24,9860)+.39*Noise(p/7,9861));
        float leaves=damp*colony*saturate(.32+.65*jungle+.44*edge+.34*cover);
        density=max(density,.84*leaves);
        if(choose<.86*leaves)
        {
            model=Monstera;
            // Separated pigment families avoid muddy colors in transition.
            bool ruby=Noise(p/77,9862)+.24*Noise(p/19,9863)>.24;
            float hue=saturate(.5+.69*Noise(p/17,9864)+.31*(tint-.5));
            tint=(ruby?.51:0)+.48*hue;
        }
#endif
    }
    else if(layer==4)
    {
        float sedge=.90*b.lake+.23*b.ravine+.076*b.strand;
        float tussock=.81*b.dry+.18*b.summit+.07*b.cliff;
        density=(sedge+tussock)*smoothstep(-.32,.38,Noise(p/9,2981));
        model=NeighbourRoll(p,9,3544,choose,thicket)*(sedge+tussock)<sedge ? 8 : 9;
    }
    else if(layer==5)
    {
        // Sample several metres across the fall line so bushes can take
        // root on the gentler shelf immediately above the exposed rock.
        float2 dx=float2(4,0), dz=dx.yx;
        float localGrade=length(slope);
        slope=float2(heights[lod].SampleLevel(terrainLinear,TerrainUV(local+dx,lod),0)-
                     heights[lod].SampleLevel(terrainLinear,TerrainUV(local-dx,lod),0),
                     heights[lod].SampleLevel(terrainLinear,TerrainUV(local+dz,lod),0)-
                     heights[lod].SampleLevel(terrainLinear,TerrainUV(local-dz,lod),0))/8;
        float grade=length(slope);
        // Leave wet rock islands in the middle of cascades exposed.
        if(grade<.34 || (plane>seaLevel && h-plane<6.5)) return;
        float drop=h-heights[lod].SampleLevel(terrainLinear,TerrainUV(local-5*slope/grade,lod),0);
        float damp=CliffMoisture(p);
        density=CliffDensity(p,b.summit,localGrade,drop,damp);
        tint=saturate(.28+.48*tint+.24*Noise(p/22,3055)-.17*damp);
        model=10;
    }
    else if(layer==6)
    {
        float patch=smoothstep(-.41,.35,Noise(p/4,3059));
        float stones=.59*(.024+.14*b.ravine+.17*b.lake+.12*b.dry+.086*b.beach+.15*b.summit)
            *smoothstep(-.5,.37,Noise(p/8,3061));
        float leaves=(.58*jungle+.16*b.forest+.25*b.strand+.29*b.cloud+.37*b.ravine+.18*b.inlet)*patch;
        float wrack=plane<=seaLevel ? b.beach*smoothstep(.06,.23,elevation)*(1-smoothstep(.59,1.52,elevation)) : 0;
        float shells=.009*wrack;
        float kelp=.004*wrack*smoothstep(-.55,.28,Noise(p/9,3062));
        density=stones*(1-.72*patch)+leaves+shells+kelp;
        float pick=choose*density;
        float variant=Random(cell,salt+9);
        if(pick<shells) model=31;
        else if(pick<shells+kelp) model=32;
        else if(pick<shells+kelp+leaves)
        {
            float colony=NeighbourRoll(p,5,3546,variant,thicket);
            model=colony<.34 ? 12 : colony<.65 ? 13 : 30;
        }
        else
        {
            float damp=saturate(b.lake+b.ravine+b.inlet+b.forest+b.cloud+.33*b.strand);
            model=variant<.48*damp ? 29 : variant<.66 ? 11 : 28;
        }
    }
    else if(layer==8)
    {
        // Fruit trees and the occasional sunny pineapple patch.
        float warm=1-smoothstep(380,770,elevation);
        float patch=smoothstep(-.4,.13,Noise(p/28,3262));
        density=warm*(thicket*.38+.17*b.strand+.14*b.forest+.15*b.lake)*(.14+.86*patch);
        float grove=NeighbourRoll(p,21,3548,choose,.58*thicket);
#ifdef VS64_ARCHIPELAGO_V2
        // Small sunlit orchards on the dry side, bananas beneath palms.
        float orchard=saturate(.93*b.dry+.69*woods.z*b.forest);
        density+=.34*warm*orchard*patch*cover;
        grove=lerp(grove,1.,orchard*.8)-.24*woods.x*b.forest;
#endif
        model=grove<.44+.19*edge+.09*cover ? 20 : grove<.87-.11*cover ? 21 : 22;
    }
    else if(layer==9)
    {
        density=thicket*(.28+.55*clearing)+.18*cover*(b.strand+b.inlet);
        model=NeighbourRoll(p,10,3550,choose,thicket)<.65 ? 23 : 24;
#ifdef VS64_ARCHIPELAGO_V2
        density+=.35*woods.y*b.forest*cover;
#endif
    }
    else if(layer==10)
    {
        float2 colony=FlowerColony(p,b,cover,edge,elevation,length(slope),path);
        bloom=colony.x;
        // Keep small, mixed groups in shade and beside natural paths.
        float shade=smoothstep(.02,.49,Noise(p/8,3272)+.36*Noise(p/3,3273));
        float scattered=(thicket*.72+.19*b.strand+.36*b.lake)*(.025+.94*shade);
        scattered*=(1-path)*smoothstep(4,11,elevation)*(1-smoothstep(.32,1.1,length(slope)));
        density=max(scattered,bloom);
        float family=colony.y+(choose-.5)*lerp(.42,.13,bloom);
        model=family<TorchLimit ? 25 : 26;
        if(model==26) tint=family>BlueLimit ? .06+.25*tint : .51+.44*tint;
    }
    else
    {
        density=thicket*.26*smoothstep(-.55,.24,Noise(p/7,3282));
        model=27;
    }
#ifdef VS64_ARCHIPELAGO_V2
    // Keep open country clear of scattered saplings. Riparian cover and
    // the occasional flowering bank give a player landmarks to navigate by.
    float grove=smoothstep(.015,.51,max(cover,edge));
    if(layer!=5 && layer!=6)
        density*=1-(edge-gallery)*(layer==4 ? .67 : 1.);
    if(layer==3 || layer==8 || layer==9 || layer==11)
        density*=max(grove,b.lake);
    if(plane<=seaLevel && elevation<10 && layer!=6)
        density*=1-.95*OutcropBelt(p)*(1-smoothstep(6,10,elevation));
    if(layer==6 && b.beach<.1) density*=lerp(.25,1.,grove);
#endif
    if(layer!=10)
    {
        // Small ferns, loose stone and runners encroach on the trail fringe.
        density*=1-path*(model==11 || model==27 || model==28 || model==29 ? .51 : layer==6 ? .86 : 1);
        if(layer==8 || layer==9) density*=smoothstep(4,11,elevation);
        if(layer!=5)
            density*=1-smoothstep(.32,layer==2 ? 1.04 : layer>=3 ? 1.1 : .72,length(slope));
    }
    if (Random(cell,salt+2)>=density) return;
    uint formBase=0;
#ifdef VS64_ARCHIPELAGO_V2
    // Shuffle each world-space triplet independently. At most ceil(side/3)+1
    // instances of one form fit in a row, even across the negative axes.
    int groupX=(cell.x>=0?cell.x:cell.x-2)/3;
    uint shuffle=Hash(asuint(groupX)^Hash(asuint(cell.y))^worldSeed^salt);
    uint form=(uint(cell.x-3*groupX)+(shuffle%3))%3;
    formBase=FormStride*form;
    if(model==2 && form==2) tint=.41+.59*tint;
    if(layer==0 || layer==2 || (layer==3 && model!=Monstera) || layer==9)
        tint=saturate(.78*tint+.11+.19*woods.z+.09*woods.x-.19*woods.y);
#endif
    float dist=distance(float3(local.x,h,local.y),origin);
    bool tall=layer==0 || layer==2 || layer==5;
    float end=range*(tall ? .97+.03*Random(cell,salt+3) : .89+.11*Random(cell,salt+3));
    if (dist>=end) return;
    float coverage=1-smoothstep((tall?.81:.72)*end,end,dist);

    // Blend root elevations into the next coarser tile before crossing
    // a ring. Plant IDs, scale and habitat stay locked to the fixed site.
    float ring=log2(max(1,dist/lodRadius));
    uint fine=min(lod,uint(ceil(ring)));
    float2 uv=TerrainUV(local,fine);
    if(any(uv<0) || any(uv>=1)) return;
    uint src=NonUniformResourceIndex(fine);
    float ground=heights[src].SampleLevel(terrainLinear,uv,0);
    if(fine<lod)
    {
        float next=heights[NonUniformResourceIndex(fine+1)].SampleLevel(terrainLinear,TerrainUV(local,fine+1),0);
        float blend=fine==0 ? smoothstep(.7,1,dist/lodRadius) : smoothstep(fine-.42,float(fine),ring);
        ground=lerp(ground,next,blend);
    }
    float clearance=ground-water[src].SampleLevel(terrainLinear,uv,0);
    // Salt-tolerant mangroves already passed a fixed tidal habitat
    // test. Keep their crowns opaque while the roots are in the surf.
    if(model!=3) coverage*=smoothstep(-.08,.03,clearance);
    if(coverage<=0) return;

    Plant plant=(Plant)0;
    plant.root=float3(local.x,ground,local.y);
    plant.scale=(layer==1 || layer>=3 ? .59 : .76)+.52*Random(cell,salt+5);
    if(model==4) plant.scale*=HardwoodScale(cell,jungle);
#ifdef VS64_ARCHIPELAGO_V2
    if(model==2) plant.scale*=1.25+.65*Random(cell,salt+16);
    if(model==Monstera) plant.scale*=1.08+.54*Random(cell,salt+16);
#endif
    if(model==9 && b.summit>.5) plant.scale*=.52;
    if(model==10) plant.scale*=CliffScale(length(slope),plane>seaLevel);
    if(model==23 || model==24) plant.scale*=.73+.88*Random(cell,salt+11);
    if(model==20 || model==22) plant.scale*=1.26;
    if(model==25 || model==26) plant.scale*=1.24+1.02*bloom;
    if(model==23) plant.scale*=1.07;
    if(model==27) plant.root.y+=.035;
    if(layer==6) plant.grade=clamp(slope,-.45,.45);
    if(model==31 || model==32) plant.scale*=.82+.88*Random(cell,salt+10);
    if(model==11 || model==28 || model==29) plant.scale*=.46+1.65*pow(Random(cell,salt+10),3);
    float angle=6.2831853*Random(cell,salt+6);
    sincos(angle,plant.rotation.y,plant.rotation.x);
    if(model==10) plant.rotation=-normalize(slope);
    plant.tint=tint;
    plant.shade=.84+.26*Random(cell,salt+8);
    if(model==4 || model==10) plant.shade*=.82+.46*Random(cell,salt+11);

    if(!caster && layer==2)
    {
        // Tighten the broad habitat bound once we know the species
        // and the true scale of this tree.
        float4 center=mul(float4(plant.root+float3(0,7*plant.scale,0),1),wvp);
        if(any(abs(center.xy)>center.w+12*plant.scale*cullScale)) return;
    }
    // Compact the original sites before view-dependent LOD selection.
    if(collect)
    {
        uint n;
        nearby.InterlockedAdd(0,1,n);
        if(n<512)
        {
            uint address=4+36*n;
            nearby.Store4(address,asuint(float4(plant.root-float3(cameraXZ.x,eyeY,cameraXZ.y),plant.scale)));
            nearby.Store4(address+16,asuint(float4(plant.rotation,plant.tint,plant.shade)));
            nearby.Store(address+32,formBase+model);
        }
    }
    plants[slot]=plant;
    // Select by projected size. Big specimens and narrow lenses retain
    // detail longer. The comparison uses identical sites and outer fades.
    uint card=layers[layer].w;
    if((flags&1) || !card)
    {
        Emit(formBase+model,slot,coverage);
        return;
    }
    // The third understory card follows the two rosettes (6, 7, 33).
    card+=model==Monstera ? 2 : model-layers[layer].z;
    if(model==26 && tint<.35) ++card; // Second petal pigment.
    float viewDistance=distance(plant.root,float3(cameraXZ.x,eyeY,cameraXZ.y));
    float scale=clamp(plant.scale,.83,1.7);
    float projected=clamp(projectionScale*scale,1.,2.6)*detailScale;
    float metric=viewDistance/projected;
    uint proxy=model<=1 ? model+14 : model==3 || model==4 ? model+13 : model==10 ? 18 : 0;
    float coarse=proxy ? smoothstep(144,216,metric) : 0;
    // Keep true depth on nearby rock faces. Small plants transition
    // sooner, while their silhouette still covers several pixels.
    bool small=layer==1 || layer==3 || layer==9 || layer==10;
    float cardWeight=model==10 ? smoothstep(304,425,metric) :
        proxy ? smoothstep(262,392,metric) : small ? smoothstep(104,163,metric) : smoothstep(155,242,metric);
    if(cardWeight>0)
    {
        Emit(formBase+(proxy?proxy:model),slot,coverage*(1-cardWeight));
        Emit(formBase+card,slot,-coverage*cardWeight);
    }
    else
    {
        Emit(formBase+model,slot,coverage*(1-coarse));
        if(proxy) Emit(formBase+proxy,slot,-coverage*coarse);
    }
}
