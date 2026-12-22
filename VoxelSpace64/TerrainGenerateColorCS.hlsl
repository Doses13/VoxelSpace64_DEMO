#include "TerrainGenerationConstants.hlsli"
#include "TerrainGenerationDetails.hlsli"
ByteAddressBuffer heights : register(t0);
ByteAddressBuffer sections : register(t3);
RWByteAddressBuffer colors : register(u0);
float Height(uint2 p) { return asfloat(heights.Load(p.y*rowPitch+p.x*4)); }

// Project hanging thickets onto the distant cliff. The local tangent
// estimates the five-metre drop once the height texels are metres wide.
float HorizonThickets(float2 p,Habitat b,float2 gradient,float path,bool lake,float spacing)
{
    float grade=length(gradient);
    float chance=CliffDensity(p,b.summit,grade,5*grade,CliffMoisture(p))*(1-path);
    if(chance<=0) return 0;
    float size=CliffScale(grade,lake);
    // The centre of the foliage hangs downhill from the root.
    float2 uphill=gradient/grade;
    float2 root=p+uphill*(1.9*size);
    int2 first=int2(floor(root/CliffSpacing-.5));
    float height=0;
    [unroll] for(int i=0;i<4;i++)
    {
        int2 cell=first+int2(i&1,i>>1);
        if(Random(cell,CliffSalt+2)>=chance) continue;
        float scale=(.59+.52*Random(cell,CliffSalt+5))*size;
        float2 delta=p-PlantSite(cell,CliffSpacing,CliffSalt)+uphill*(2.75*scale);
        // A steep face puts more vertical space between neighbouring roots.
        float along=dot(delta,uphill);
        float d=sqrt(dot(delta,delta)+.20*grade*grade*along*along);
        height=max(height,4.7*scale*(1-smoothstep(1.3*scale,3.6*scale+1,d)));
    }
    float relief=1-smoothstep(2,10,grade);
    float detail=.5+.6*Random(int2(floor(p/4)),CliffSalt+8);
    return lerp(height,3.5*size*chance,smoothstep(5,18,spacing))*lerp(.27,1,relief)*detail;
}

// At the horizon a terrain texel is several metres across. Sample the
// four surrounding forest sites and store the envelope of their crowns.
// The terrain sample supplies the local climate, grade and water level.
float HorizonCrowns(float2 p,Habitat b,float elevation,float grade,bool lake,
                    float cover,float jungle,float path,float spacing,float bankOpening)
{
    float3 mix=ForestMix(p,b,cover,jungle);
    float chance=mix.x+mix.y+mix.z;
    float density=chance*(1-path)*(1-smoothstep(.32,1.04,grade));
#ifdef VS64_ARCHIPELAGO_V2
    if(lake) density*=1-bankOpening;
#endif
    float height=0;
    int2 first=int2(floor(p/7.3-.5));
    [unroll] for(int i=0;i<4;i++)
    {
        int2 cell=first+int2(i&1,i>>1);
        if(Random(cell,2917+2)>=density) continue;
        float choose=Random(cell,2917+4)*chance;
        float scale=.76+.52*Random(cell,2917+5);
        bool hardwood=choose>=mix.x && choose<mix.x+mix.y;
        if(hardwood) scale*=HardwoodScale(cell,jungle);
        float radius=(hardwood?5.9:2.7)*scale;
        float top=(hardwood?13.8:5.8)*scale;
        float d=distance(p,PlantSite(cell,7.3,2917));
        height=max(height,top*(1-smoothstep(.43*radius,radius+1.5,d)));
    }
    if(!lake && elevation>=1.2 && elevation<280)
    {
        int2 cell=int2(floor(p/7));
        float palms=PalmDensity(p,cover,elevation)*(1-b.inlet-b.dry-b.ravine);
        if(Random(cell,1433+2)<palms*(1-path)*(1-smoothstep(.32,.72,grade)))
        {
            float scale=.76+.52*Random(cell,1433+5);
            float d=distance(p,PlantSite(cell,7,1433));
            height=max(height,scale*12*(1-smoothstep(1,5,d)));
        }
    }
    // Subpixel groves converge to average cover on very coarse tiles.
    float average=12*saturate(density)*(.82+.55*jungle);
#ifdef VS64_ARCHIPELAGO_V2
    average*=1+1.64*OldGrowth(p)*jungle;
#endif
    return lerp(height,average,smoothstep(8,32,spacing));
}

float3 IslandSurface(float2 p,float elevation,float altitude,float2 gradient,bool lake,float spacing,out uint biome)
{
    biome=0;
    float scale=length(gradient);
    float3 normal=normalize(float3(-gradient.x,1,-gradient.y));
    float3 deep=lake ? float3(.028,.17,.205) : seabedColor.rgb;
    float3 shallow=lake ? float3(.12,.46,.39) : shallowColor.rgb;
    float3 sand=sandColor.rgb;
    if(altitude<=0)
    {
        float shoal=exp2(altitude/shoreBlend);
        float ripple=Noise(p/19,2458)*.065+Noise(p/76,2459)*.11;
        float3 water=lerp(deep,shallow,saturate(shoal*(1+ripple)));
        float3 bank=lake ? float3(.32,.41,.255) : lerp(sand,float3(.21,.33,.18),TidalFlat(p));
        return lerp(water,bank*.82,smoothstep(-.95,0,altitude));
    }
    Habitat b=Habitats(p,elevation,altitude,scale,lake);
    biome=DominantHabitat(b);
    float canopy=Fractal(p/(vegetationScale*2.5),809);
    float cover=smoothstep(-.38,.32,Grove(p));
    float detail=Noise(p/8,2450)*.14+Noise(p/2,2451)*.065;
    float fringe=saturate(.58+.62*canopy+.24*detail);
    float bedding=elevation+Noise(p/104,2452)*7+Noise(p/11,2453)*.6;
    float seam=Noise(float2((p.x+p.y)*.018,bedding*.15),413);
    float3 basalt=lerp(rockColor.rgb,cliffColor.rgb,smoothstep(-.6,.8,Noise(p/85,412)+.42*seam));
    float stain=smoothstep(.19,.77,Noise(p/24,2454)+.31*seam);
    basalt*=lerp(1,float3(.54,.62,.69),stain);
    float3 green=lerp(grassColor.rgb*float3(1.9,1.12,.72),grassColor.rgb*float3(.38,.54,.76),cover);
    float3 strand=lerp(sand,green,smoothstep(1.4,4.2,altitude+.72*canopy+detail+.68*cover));
    float3 forest=lerp(float3(.05,.235,.18),float3(.285,.48,.14),fringe)*(1.1-.35*cover);
    float3 mud=lerp(float3(.26,.215,.14),float3(.085,.285,.15),cover);
    float3 moss=lerp(float3(.086,.205,.184),float3(.34,.49,.23),fringe);
    float3 dry=lerp(float3(.385,.305,.15),float3(.77,.65,.33),fringe);
    float3 ash=lerp(float3(.20,.185,.225),float3(.47,.335,.27),fringe);
    float3 bank=lerp(float3(.58,.49,.30),moss,smoothstep(.06,1.8,altitude+.27*cover));
    float3 land=b.beach*sand+b.strand*strand+b.forest*forest+b.inlet*mud+b.lake*bank+
        b.ravine*green*float3(.47,.72,.85)+b.dry*dry+b.cloud*moss+b.summit*ash+b.cliff*basalt;
    float scree=smoothstep(.35,1.05,scale+.23*canopy+.12*detail);
    land=lerp(land,basalt,scree*(.5+.5*b.summit));
    land=lerp(land,moss,stain*b.cliff*(1-smoothstep(1.15,2.7,scale))*(1-smoothstep(1200,1650,elevation))*.71);
    if (elevation>snowHeight*.96)
        land=lerp(land,snowColor.rgb,smoothstep(.96,1.13,elevation/snowHeight)*(1-scree));
#ifdef VS64_ARCHIPELAGO_V2
    float clearing=(1-cover)*(b.forest+b.ravine+b.dry);
    land=lerp(land,lerp(float3(.32,.52,.19),float3(.67,.75,.29),fringe),clearing);
    float rock=smoothstep(.38,1.31,scale);
    float shore=lake ? 0 : (1-smoothstep(9,16,elevation))*OutcropBelt(p);
    float layer=elevation*.37+.55*Noise(p/76,9366)+.105*Noise(p/8,9368);
    float jointLine=1-smoothstep(.025,.096,abs(frac(layer)-.5));
    float bed=Noise(float2(dot(p,float2(.035,.019)),floor(layer)),9369);
    float3 shale=lerp(rockColor.rgb,cliffColor.rgb,.54+.39*Noise(p/29,9371)+.16*bed);
    float3 grey=lerp(float3(.165,.207,.28),float3(.53,.59,.67),fringe);
    float3 face=lerp(shale,grey,shore)*(1-.21*jointLine+.09*bed+.25*detail);
    land=lerp(land,face,max(rock,shore*max(smoothstep(.09,.36,scale),.84*smoothstep(1.,4.,elevation))));
#endif
    // Cool indirect light, warm exposed faces. Avoid painting dark stripes
    // into the sand when the water meets an almost-flat beach.
    float sun=saturate(dot(normal,normalize(float3(-.66,.72,-.32))));
    float3 light=lerp(float3(.42,.51,.68),float3(1.22,1.15,.99),sun);
    land*=lerp(1,light,reliefShading);
    land*=1+colorVariation*(canopy+detail*3);
    // Dark organic soil and dappled gaps under the denser canopy. This
    // broad ground treatment stays visible past the mesh draw distance.
    float understory=b.forest+b.cloud+b.ravine+b.inlet+.62*b.strand+.42*b.lake;
    float litter=saturate(.54+.48*Noise(p/6,2480)+.33*Noise(p/2.2,2481)+detail);
    land*=lerp(1,float3(.37,.52,.68),cover*understory*litter);
    if(elevation>=1.2 && elevation<280 && !lake && spacing<=1)
    {
        int2 cell=int2(floor(p/7));
        float2 site=PlantSite(cell,7,1433);
        float radial=1-smoothstep(.18,1.55,distance(p,site));
        float chance=PalmDensity(site,smoothstep(-.38,.32,Grove(site)),elevation);
        float soil=radial*(Random(cell,1435)<chance ? 1 : 0);
        land*=lerp(1,float3(.39,.51,.68),soil*(1-scree));
    }
    if(padding&128)
    {
        float jungle=Rainforest(p,b,cover);
        float trees=(b.forest+b.cloud+.62*b.ravine)*(.15+.85*cover);
        float crowns=smoothstep(-.71,.55,Noise(p/9,3002)+.4*Noise(p/4,3003));
        float height=(11*trees+14*jungle+4*b.inlet)*(.45+.72*crowns);
        height*=.43+.57*smoothstep(-.68,.02,Noise(p/23,3020));
        // Preserve broken groves along the shore after the palm meshes fade.
        height+=b.strand*cover*smoothstep(2,5,elevation)*11*smoothstep(-.1,.65,Noise(p/5,3017));
        float edge=lake ? 1-smoothstep(2,12,altitude) : 0;
        float gallery=RiverCover(p,edge);
        float riverside=max(jungle,.79*gallery);
        float path=JunglePath(p)*smoothstep(.1,.37,riverside);
#ifdef VS64_ARCHIPELAGO_V2
        jungle=riverside;
#endif
        // Fine tiles keep continuous cover for local fog and undergrowth.
        if(spacing>=4)
            height=HorizonCrowns(p,b,elevation,scale,lake,cover,jungle,path,spacing,edge-gallery);
        float wall=0;
        if(spacing>=4 && scale>.4 && (!lake || altitude>=6.5))
            wall=HorizonThickets(p,b,gradient,path,lake,spacing);
        // Reserve the low bit on horizon tiles for the cliff leaf material.
        float top=max(height,wall);
#ifdef VS64_ARCHIPELAGO_V2
        // Keep the first 16 m (and the mist mask) at full precision.
        // The upper half stores 16–80 m. See ColumnSurface.
        top=min(top,16)+.25*max(0,top-16);
#endif
        biome=uint(round(saturate(top/32)*255));
        if(spacing>=4) biome=(biome&254) | uint(wall>height);
        land*=lerp(1,float3(.58,.73,.79),jungle);
        if(spacing>=.5 && spacing<64 && elevation<1080 && scale<.91)
        {
            // Integrate the same flowering clearings into coarser ground
            // samples. Near tiles stay untouched under the actual blooms.
            float2 colony=FlowerColony(p,b,cover,edge,elevation,scale,path);
            float3 petals=lerp(float3(1,.52,.095),float3(1,.105,.48),
                smoothstep(TorchLimit-.05,TorchLimit+.05,colony.y));
            petals=lerp(petals,float3(.12,.49,1),smoothstep(BlueLimit-.05,BlueLimit+.05,colony.y));
            float fleck=lerp(.26,.93,Random(int2(floor(p/FlowerSpacing)),FlowerSalt+2));
            float weight=colony.x*smoothstep(.4,1.15,spacing)*(1-smoothstep(12,64,spacing));
            land=lerp(land,petals,weight*lerp(fleck,.53,smoothstep(2,12,spacing)));
        }
        land=lerp(land,float3(.48,.37,.205)*(.62+.71*litter+detail+.23*Noise(p/.49,3419)),path*.94);
    }
    // A narrow damp band on the exposed beach meets the underwater sand.
    if(!lake) land*=lerp(float3(.85,.88,.91),1,smoothstep(0,.15,altitude));
    return land;
}
[numthreads(8,8,1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if(any(id.xy>=outputSize)) return;
    uint2 p=id.xy;
    uint left=p.x?p.x-1:0,right=min(p.x+1,outputSize.x-1);
    uint top=p.y?p.y-1:0,bottom=min(p.y+1,outputSize.y-1);
    float spacing=lod0Spacing*sampleStep;
    float2 gradient=float2((Height(uint2(right,p.y))-Height(uint2(left,p.y)))/((right-left)*spacing),
        (Height(uint2(p.x,bottom))-Height(uint2(p.x,top)))/((bottom-top)*spacing));
    float slope=length(gradient),altitude=Height(p)-WaterAt(p); float2 world=WorldPosition(p);
    if(padding&4)
    {
        uint biome;
        float3 rgb=IslandSurface(world,Height(p)-seaLevel,altitude,gradient,WaterAt(p)>seaLevel,spacing,biome);
        [branch] if((padding&16) && f16tof32(sections.Load(p.y*rowPitch+p.x*4)>>16)>0)
        {
            biome=11;
            float growth=saturate(.59+.56*Noise(world/48,6640)+.27*Noise(world/9,6641));
            float3 turf=lerp(float3(.075,.31,.105),float3(.66,.84,.135),growth);
            float3 stone=lerp(float3(.31,.27,.225),float3(.72,.63,.49),growth);
            rgb=lerp(turf,stone,smoothstep(.7,2.2,slope));
        }
        uint3 bytes=uint3(round(saturate(rgb)*255));
        colors.Store(p.y*rowPitch+p.x*4,bytes.x|(bytes.y<<8)|(bytes.z<<16)|(biome<<24));
        return;
    }
    float4 weights=MaterialWeights(world,altitude,slope);
    float shelf=exp2(min(altitude,0)/shoreBlend);
    float4 color=lerp(seabedColor,shallowColor,shelf);
    color=lerp(color,sandColor,smoothstep(-shoreBlend*.3,0,altitude));
    float canopy=Fractal(world/(vegetationScale*2.5),809)*.5+.5;
    float4 vegetation=grassColor;
    vegetation.rgb*=lerp(1,lerp(.65,1.3,canopy),saturate(colorVariation*10));
    color=lerp(color,vegetation,smoothstep(0,beachHeight,altitude));
    float strata=Noise(float2(world.x*.012,altitude*.09),337)*.5+.5;
    color=lerp(color,lerp(rockColor,cliffColor,strata),weights.w);
    color=lerp(color,dirtColor,weights.z);
    color=lerp(color,snowColor,smoothstep(snowHeight*.85,snowHeight,Height(p)-seaLevel));
    float mottling=Fractal(world/vegetationScale,307)*.6+Noise(world/2,317)*.4;
    color.rgb*=1+colorVariation*mottling;
    float3 normal=normalize(float3(-gradient.x,1,-gradient.y));
    float light=saturate(dot(normal,normalize(float3(-.45,.8,-.3))));
    color.rgb*=lerp(1,.55+.45*light,reliefShading*smoothstep(-2,5,altitude));
    uint4 rgba=uint4(round(saturate(color)*255));
    colors.Store(p.y*rowPitch+p.x*4,rgba.x|(rgba.y<<8)|(rgba.z<<16)|(rgba.w<<24));
}
