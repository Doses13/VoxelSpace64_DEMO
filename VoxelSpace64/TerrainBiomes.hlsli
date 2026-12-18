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
