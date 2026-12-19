#include "TerrainGenerationConstants.hlsli"
#include "ArchipelagoRelief.hlsli"
RWByteAddressBuffer heights : register(u0);
RWByteAddressBuffer waterHeights : register(u1);
RWByteAddressBuffer clearances : register(u2);
float GenerateHeight(float2 p,out float water,out float2 section)
{
    section=0;
    water=seaLevel;
    if(landCoverage<=0) return seaLevel-seaFloorDepth;
    float2 warp=float2(Fractal(p/(maxRadius*.8),311),Fractal(p/(maxRadius*.8),479));
    float2 q=p+warp*(maxRadius*domainWarp);
    int2 cell=int2(floor(q/islandSpacing));
    float coast=Fractal(p/(maxRadius*.17),91),growth=sqrt(landCoverage/.25);
    float runner=0,shape=0,peak=0,type=0,normalizedDistance=1;
    float shoreRadius=minRadius,cove=0,seaCliff=0;
    float2 islandLocal=0; int2 islandRegion=0; uint islandSalt=0;
    float nominalRadius=0;
    [loop] for(int z=-1;z<=1;++z)
    [loop] for(int x=-1;x<=1;++x)
    {
        int2 region=cell+int2(x,z);
        float2 center=(float2(region)+.5+float2(Random(region,7)-.5,Random(region,13)-.5)*.5)*islandSpacing;
        float bound=chainLength*.5+maxRadius*islandElongation*(1+coastDistortion)*growth;
        // Include the sideways bend when rejecting an entire chain.
        bound+=chainBend*chainLength*.12;
        if(dot(q-center,q-center)>bound*bound) continue;
        float angle=Random(region,17)*6.2831853;
        float2 axis=float2(cos(angle),sin(angle)),perp=float2(-axis.y,axis.x);
        float phase=Random(region,19)*6.2831853;
        [unroll] for(int bead=-3;bead<=3;++bead)
        {
            uint salt=uint(bead+4)*127; float t=float(bead)/3;
            float2 islandCenter=center+axis*(t*chainLength*.5)
                +perp*(sin(t*2.4+phase)*chainBend*chainLength*.12);
            float size=pow(Random(region,salt+23),2.2);
            if(bead==0) size=lerp(.65,1,size);
            float baseRadius=lerp(minRadius,maxRadius,size)*growth;
            float radius=baseRadius*(1+coast*coastDistortion);
            float2 delta=q-islandCenter;
            float2 local=float2(dot(delta,axis)/islandElongation,dot(delta,perp));
            float d=length(local)/max(radius,.001),weight=saturate(1-d);
            runner=max(runner,min(shape,weight));
            if(weight>shape)
            {
                shape=weight; normalizedDistance=d;
                peak=islandHeight*lerp(1-heightVariation,1,Random(region,salt+37))
                    *(heightSizePower>0 ? lerp(.03,1,pow(saturate(baseRadius/maxRadius),heightSizePower))
                        : lerp(.35,1,sqrt(max(size,.01))));
                islandLocal=local; islandRegion=region; islandSalt=salt;
                nominalRadius=baseRadius;
                type=Random(region,salt+53);
                shoreRadius=radius;
                // A seeded angular sector gives each island a broad approach;
                // the opposite shore drops into the sea. Remaining sectors
                // keep the narrow beach/bluff profile, with blended ends.
                float coveAngle=Random(region,salt+71)*6.2831853;
                float facing=dot(local/max(length(local),.001),float2(cos(coveAngle),sin(coveAngle)));
                cove=smoothstep(.35,.85,facing)*coveStrength*coastVariation;
                seaCliff=smoothstep(.05,.65,-facing)*coastVariation;
            }
        }
    }
    // Fade competing island profiles into a common low saddle instead
    // of switching cliff exposure and peak heights at a hard seam.
    float separate=1-smoothstep(.015,.13,runner)*(1-smoothstep(0,.12,shape-runner));
    if(padding&8) { cove*=separate; seaCliff*=separate; }
    // Recess the cove shoreline slightly instead of merely recoloring a cliff.
    shape-=cove*min(.065,beachWidth*.35/max(shoreRadius,1))*(1-smoothstep(.25,.55,shape));
    shape=lerp(shape,1,smoothstep(.85,1,landCoverage));
    peak=max(peak,islandHeight*.15*smoothstep(.85,1,landCoverage));
    // Keep each basin's plane constant: never derive water level from noise
    // evaluated at this pixel. Domain warping changes its outline, not its level.
    float islandPeak=peak;
    peak*=lerp(1-macroVariation*.4,1,Noise(p/(islandSpacing*.75),223)*.5+.5);
    float core=saturate((shape-.20)/.8);
    float shelf=-seaFloorDepth*(1-smoothstep(0,.2,shape));
    if(shape<=0) return seaLevel-seaFloorDepth;
    float result;
    [branch] if (padding&8)
    {
        result=ArchipelagoHeight(p,(shape-.2)*shoreRadius,shoreRadius,peak,core,
            type,cove,seaCliff,normalizedDistance,section);
        if(separate<1)
        {
            float saddle=lerp(-seaFloorDepth,0,smoothstep(0,.2,shape))+core*islandHeight*.16;
            result=lerp(saddle,result,separate);
        }
        CutRiver(p,islandLocal,islandRegion,islandSalt,nominalRadius,islandPeak,result,water);
    }
    else
    {
    float mountains=ErodedNoise(p/erosionScale,127);
    float ridge=1-abs(Fractal(p/(erosionScale*2.7),157));
    float height=peak*pow(core,shorePower)*(1+hills*mountains);
    height+=peak*ridgeStrength*.4*core*(ridge*ridge-.3);
    float drainage=pow(saturate(1-abs(Fractal(p/(erosionScale*.7)+warp,179))),10);
    height-=peak*erosionStrength*.22*drainage*core;
    height+=peak*cliffStrength*(1-cove)*(.3*smoothstep(.02,.045,core)
        +.35*smoothstep(.10,.13,core)*sqrt(core));
    float terraceSize=max(peak*.12,1),terrace=height/terraceSize;
    float stepped=(floor(terrace)+smoothstep(.65,.92,frac(terrace)))*terraceSize;
    height=lerp(height,stepped,terraceStrength*smoothstep(.38,.75,type)*core*(1-cove));
    if(type<volcanoChance)
    {
        float cone=peak*pow(core,.7);
        float crater=exp(-pow(normalizedDistance/.17,4))*peak*craterDepth;
        height=lerp(height,cone-crater,.85*core);
    }
    height+=peak*fantasyStrength*smoothstep(.89,.98,type)*pow(core,.3);
    if(!(padding&1)) height+=detailHeight*Fractal(p/detailWavelength,211)*smoothstep(0,.3,core);
    result=shelf+max(height,0);
    // Sea cliffs cross sea level within a few meters: no mandatory sand shelf.
    float edgeWidth=min(.025,2/max(shoreRadius,1));
    float cliffProfile=lerp(-seaFloorDepth,peak*cliffStrength*.18,
        smoothstep(.2-edgeWidth,.2+edgeWidth,shape))+max(height,0);
    result=lerp(result,cliffProfile,seaCliff*cliffStrength);
    // Cove beaches slope gently, then join the inland terrain over several
    // beach widths. Suppressing ledges above also removes the compulsory wall.
    float inland=(shape-.2)*shoreRadius;
    float width=max(.1,min(beachWidth,shoreRadius*.22));
    float gentle=inland<0?max(-seaFloorDepth,inland*.3):inland*beachSlope;
    float approach=1-smoothstep(width,width*4,max(inland,0));
    result=lerp(result,gentle,cove*approach);
    }
    // Drainage-enabled islands already include their own source and
    // overflow lakes. An independent bowl here could sever a channel.
    bool rivers=(padding&8) && nominalRadius>=1850 && islandPeak>=100;
    [branch] if(!rivers && lakeChance>0 && nominalRadius>=lakeMinIslandRadius)
    {
        [unroll] for(uint basin=0;basin<3;++basin)
        {
            uint salt=islandSalt+1001+basin*61;
            if(Random(islandRegion,salt)>=lakeChance) continue;
            float angle=Random(islandRegion,islandSalt+997)*6.2831853+basin*2.0943951;
            float2 center=float2(cos(angle),sin(angle))*nominalRadius*lerp(.18,.32,Random(islandRegion,salt+1));
            // A skewed size distribution retains ponds alongside rare broad lakes.
            float radius=min(lerp(lakeMinRadius,lakeMaxRadius,pow(Random(islandRegion,salt+2),4)),nominalRadius*.13);
            float2 delta=islandLocal-center;
            float r=length(delta)/radius;
            if(r>((padding&8) ? 4.3 : 2.2)) continue;
            r*=1+.12*Fractal(delta/(radius*.65),salt+3);
            float plane=islandPeak*lerp(lakeElevationMin,lakeElevationMax,Random(islandRegion,salt+4));
            float depth=min(lakeDepth*lerp(.5,1.5,Random(islandRegion,salt+5)),radius*.2);
            float bowl=plane+depth*(r*r-1);
            if(padding&8)
            {
                // Uneven basin margins without tilting the water plane.
                float ledge=smoothstep(.72,1.23,r)*(1-smoothstep(1.23,1.7,r));
                bowl+=ledge*min(2.8,depth*.28)*Noise(p/27,2420);
            }
            // A raised dry rim hides the transition back to the surrounding
            // terrain and to the sea-level water value outside this basin.
            float basinWeight=1-smoothstep(1.25,1.85,r);
            if(padding&8)
            {
                float bank=max(0,r-1.18)*radius;
                float toe=plane+.39*depth+bank*(.25+.12*Noise(p/137,2421));
                bowl=lerp(bowl,toe,smoothstep(1.18,1.6,r));
                basinWeight=1-smoothstep(1.18,3.2,r);
            }
            result=lerp(result,bowl,basinWeight);
            if(section.y>0)
            {
                section.y=lerp(section.y,bowl,basinWeight);
                section.x*=1-basinWeight;
            }
            water=max(water,seaLevel+plane*(1-smoothstep(1.25,1.75,r)));
        }
    }
    return seaLevel+result;
}
[numthreads(8,8,1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if(any(id.xy>=outputSize)) return;
    float water; float2 section;
    uint address=((padding&2)?detailOffset:0)+id.y*rowPitch+id.x*4;
    heights.Store(address,asuint(GenerateHeight(WorldPosition(id.xy),water,section)));
    if(padding&16)
    {
        if(water>seaLevel) section=0;
        clearances.Store(address,f32tof16(section.x)|(f32tof16(section.y)<<16));
    }
    waterHeights.Store(address,asuint(water));
}
