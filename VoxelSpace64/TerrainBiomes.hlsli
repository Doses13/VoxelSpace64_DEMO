uint Hash(uint value)
{
    value ^= value >> 16; value *= 0x7feb352d;
    value ^= value >> 15; value *= 0x846ca68b;
    return value ^ (value >> 16);
}
float Random(int2 cell, uint salt)
{
    return (Hash(asuint(cell.x) ^ Hash(asuint(cell.y)) ^ worldSeed ^ salt) >> 8) * (1.0 / 16777216.0);
}
float Noise(float2 p, uint salt)
{
    int2 cell = int2(floor(p));
    float2 f = frac(p); f = f*f*(3-2*f);
    return lerp(lerp(Random(cell, salt), Random(cell+int2(1,0), salt), f.x),
                lerp(Random(cell+int2(0,1), salt), Random(cell+int2(1,1), salt), f.x), f.y)*2-1;
}

// Shared by terrain color and plant scatter. All distances are local meters.
// B01 open beach, B02 palm strand, B03 lowland forest.
float Grove(float2 p)
{
    return .68 * Noise(p/54, 1349) + .32 * Noise(p/17, 1351);
}
float Lowland(float elevation)
{
    return 1 - smoothstep(220, 280, elevation);
}
float Strand(float elevation)
{
    return 1 - smoothstep(12, 20, elevation);
}

float2 PlantSite(int2 cell, float spacing, uint salt)
{
    float2 jitter=float2(Random(cell,salt),Random(cell,salt+1));
    return (float2(cell)+.12+.76*jitter)*spacing;
}
float PalmDensity(float cover,float elevation)
{
    return lerp(.08,.45,Strand(elevation))*cover*Lowland(elevation);
}

// The same warped channel network cuts the relief, darkens wet rock and
// guides fern growth. Short tributaries die out away from a main valley.
float Catchment(float2 p)
{
    float2 q=p+float2(Noise(p/180,2211),Noise(p/170,2212))*42;
    float stream=abs(Noise(q/470,2213)+.16*Noise(q/120,2214));
    float fork=abs(Noise(q/158,2215));
    return max(1-smoothstep(.018,.205,stream),
               .64*(1-smoothstep(.02,.2,fork))*(1-smoothstep(.08,.40,stream)));
}
float Rain(float2 p)
{
    return .5+.35*Noise(p/1380,2311)+.15*Noise(p/355,2312);
}
float TidalFlat(float2 p)
{
    return smoothstep(.56,.78,Rain(p))*smoothstep(-.15,.48,Noise(p/320,2313));
}

// Continuous habitat weights. Cliffs and freshwater override regional
// climate, so a high lake can still have a reed margin beneath a bare ridge.
struct Habitat
{
    float beach, strand, forest, inlet, lake, ravine, cliff, dry, cloud, summit;
};
Habitat Habitats(float2 p,float elevation,float aboveWater,float slope,bool freshwater)
{
    Habitat b;
    float relief=elevation+140*Noise(p/550,2320)+45*Noise(p/150,2321);
    float rain=Rain(p);
    float left=1;
    b.cliff=left*smoothstep(.64,1.28,slope); left-=b.cliff;
    b.lake=freshwater ? left*(1-smoothstep(2,7,aboveWater)) : 0; left-=b.lake;
    b.inlet=freshwater ? 0 : left*TidalFlat(p)*(1-smoothstep(.9,2.4,elevation))*(1-smoothstep(.10,.30,slope));
    left-=b.inlet;
    b.beach=left*(1-smoothstep(1.2,3.3,aboveWater)); left-=b.beach;
    b.summit=left*smoothstep(1450,1840,relief); left-=b.summit;
    b.ravine=left*Catchment(p)*smoothstep(14,55,elevation)*(1-smoothstep(750,1050,elevation));
    left-=b.ravine;
    b.dry=left*(1-smoothstep(.23,.47,rain))*smoothstep(7,27,elevation)*(1-smoothstep(400,620,elevation));
    left-=b.dry;
    b.strand=left*Strand(elevation); left-=b.strand;
    b.cloud=left*smoothstep(530,850,relief); left-=b.cloud;
    b.forest=left;
    return b;
}

// Wet valleys and cloud forest share a broken canopy. Keep open glades
// at the same world coordinates in both scatter and distant columns.
float Rainforest(float2 p, Habitat b, float cover)
{
    float wet=smoothstep(.32,.64,Rain(p)+.13*Noise(p/146,3001));
    return saturate((b.forest*wet+b.cloud*.86+b.ravine*.92)*(.43+.57*cover));
}

// Contours of a warped field leave winding paths through the wet
// understory. Keep the same clearings at every foliage LOD.
float JunglePath(float2 p)
{
    float2 q=p+float2(Noise(p/26,3410),Noise(p/24,3411))*5;
    float field=Noise(q/57,3412);
    float d=abs(field+.08*Noise(q/15,3413));
    float2 slope=float2(Noise((q+float2(1,0))/57,3412),Noise((q+float2(0,1))/57,3412))-field;
    float width=clamp(length(slope)+.003,.008,.034);
    return 1-smoothstep(1.02*width,2.1*width,d);
}

// Patch recruitment. A shared seed source biases nearby plants toward
// one species, with more interlopers in the wet, tangled understory.
float NeighbourRoll(float2 p,float metres,uint salt,float individual,float thicket)
{
    float local=Noise(p/metres,salt)+.31*Noise(p/(.32*metres),salt+1);
    return clamp(.5+(.93-.31*thicket)*local+(.42+.59*thicket)*(individual-.5),0,.99999);
}

static const float FlowerSpacing=1.62;
static const uint FlowerSalt=3181;
static const float TorchLimit=-.12, BlueLimit=.44;

// X is flowering cover in openings. Y selects a regional colony of
// torches, pink flowers or blue flowers. Use the same field in the
// coarse colour tiles once individual flowers fall below a pixel.
float2 FlowerColony(float2 p,Habitat b,float cover,float edge,float elevation,float grade,float path)
{
    float2 q=p+10*float2(Noise(p/25,3520),Noise(p/22,3521));
    float patch=Noise(q/42,3522)+.35*Noise(q/14,3523)+.19*Noise(p/5,3524);
    float opening=saturate(1-.91*cover+.48*b.dry+.67*edge+.23*b.strand);
    float habitat=b.forest+.87*b.strand+.87*b.dry+b.lake+.84*b.ravine+.39*b.cloud;
    float bloom=smoothstep(.22,.61,patch+.16*edge)*opening*habitat;
    bloom*=smoothstep(4,11,elevation)*(1-smoothstep(720,1080,elevation));
    bloom*=(1-path)*(1-smoothstep(.32,.91,grade));
    // Drier ridges favour torch flowers and damp banks favour blues.
    // Small daughter patches break up the boundaries of larger stands.
    float family=Noise(q/95,3525)+.14*Noise(q/31,3526)+.13*Noise(p/8,3527)+.19*edge-.21*b.dry;
    return float2(bloom,family);
}

// Shared by the hanging meshes and their distant column silhouettes.
static const float CliffSpacing=5.35;
static const uint CliffSalt=3023;

float CliffDensity(float2 p,float summit,float localGrade,float drop,float damp)
{
    float rim=smoothstep(2,6,drop)*(1-smoothstep(1.5,8,localGrade));
    float face=smoothstep(5,16,drop)*.78;
    float seam=Noise(p/41,3053)+.33*Noise(p/12,3054)+damp;
    float clump=smoothstep(-.38,.04,seam+.19*rim);
    return saturate(1.67*max(rim,face))*(1-summit)*(.024+.976*clump);
}

float CliffMoisture(float2 p)
{
    return .43*(Rain(p)-.5)+.26*Catchment(p);
}

float CliffScale(float grade,bool freshwater)
{
    return freshwater ? 1.35 : 1.96+.67*smoothstep(1.5,7,grade);
}

// The live forest and the horizon columns share the same species weights,
// variation in height and site IDs. These are evaluated in world metres.
float3 ForestMix(float2 p,Habitat b,float cover,float jungle)
{
    float canopy=(b.forest*.39+b.cloud*.43+b.ravine*.12)*(.18+.82*cover)+.64*jungle;
    canopy*=.25+.75*smoothstep(-.6,.05,Noise(p/23,3020));
    float ferns=(b.ravine*.55+b.cloud*.23+b.forest*.085)*cover;
    // Tree fern groves replace a share of hardwoods along wet gullies.
    float fernStand=smoothstep(-.37,.44,Noise(p/38,3530));
    ferns*=.29+1.94*fernStand;
    return float3(b.inlet*.96,canopy,ferns);
}

float HardwoodScale(int2 cell,float jungle)
{
    return (.86+.68*jungle)*(.78+.85*pow(Random(cell,2917+10),2));
}

uint DominantHabitat(Habitat b)
{
    float weights[10]={b.beach,b.strand,b.forest,b.inlet,b.lake,b.ravine,b.cliff,b.dry,b.cloud,b.summit};
    uint id=0;
    float best=0;
    [unroll] for(uint i=0;i<10;i++)
    {
        if(weights[i]>best){ id=i+1; best=weights[i]; }
    }
    return id;
}
