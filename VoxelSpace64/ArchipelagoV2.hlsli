// Shared island addresses for elevation, material and scatter. The renderer may
// rebase, change resolution or generate just a strip. Only world metres enter.
struct Island
{
    int2 key;
    float2 q;       // Across the range, then downstream
    float radius;
    float moisture;
};

Island IslandAt(float2 p)
{
#ifdef VS64_V2_SCATTER
    float period=geography.x, small=geography.y, large=geography.z, coverage=geography.w;
#else
    float period=islandSpacing, small=minRadius, large=maxRadius, coverage=landCoverage;
#endif
    int2 region=int2(floor(p/period+.5));
    int2 key=region*2971;
    float2 center=region*period+period*.09*(float2(Random(key,9003),Random(key,9004))-.5);
    // Reserve a deep ocean margin at every region boundary. Satellite islands
    // each fit inside a single subcell and never truncate the parent coast.
    // Every piece of land, including surf rocks, ends inside 1.27 radii.
    // Two opposite headlands can therefore never be 24 km apart.
    float limit=min(9440.,min(large,.335*period));
    float roll=Random(key,9000);
    float radius=limit*(roll<coverage ? .80+.20*Random(key,9002) : .16+.36*Random(key,9001));
    radius=max(radius,min(small,limit));
    int2 minor=int2(floor(p/(period*.2)+.5));
    int2 sub=minor*1327+71;
    float rMax=min(limit,.057*period);
    float r=lerp(min(small,rMax),rMax,pow(Random(sub,9015),1.65));
    // Use all the available room in each cell. Cluster small islands
    // along chains, leaving stretches of empty sea between them.
    float jitter=.097*period-1.31*r;
    float2 islet=minor*(period*.2)+jitter*(2*float2(Random(sub,9013),Random(sub,9014))-1);
    float chain=1-smoothstep(.13,.54,abs(Noise(minor*.31,9017)));
    if(distance(islet,center)>1.28*radius+1.31*r && distance(p,islet)<1.31*r &&
       Random(sub,9016)<min(.87,coverage*(.17+1.53*chain)))
    {
        center=islet;
        radius=r;
        key=sub;
    }
    float s,c;
    sincos(6.2831853*Random(key,9009),s,c);
    Island a;
    a.key=key;
    a.q=mul(float2x2(c,s,-s,c),p-center);
    a.radius=radius;
    a.moisture=Random(key,9005);
    return a;
}

float2 FromSummit(Island a)
{
    float2 center=float2(.84*(Random(a.key,9600)-.5),-.24-.22*Random(a.key,9605));
    return a.q/a.radius-center;
}

// Long wet belts cross the smaller stands and clearings. The prevailing
// wet side varies by island. Arid islands never get a giant forest.
float OldGrowth(float2 p)
{
    Island a=IslandAt(p);
    float2 u=a.q/a.radius;
    float side=Random(a.key,9603)<.5 ? 1 : -1;
    float2 center=float2(.37*side,.32);
    float d=length((u-center)*float2(.82,1.21));
    float border=.065*Noise(p/843,9680)+.021*Noise(p/283,9681);
    float core=1-smoothstep(.20,.31,d+border);
    float distant=smoothstep(.35,.62,Noise(p/2180,9682)+border);
    return max(core,distant)*smoothstep(.49,.78,a.moisture)*smoothstep(1800,5200,a.radius);
}

// Signed distance in island radii to the gentler side of the range.
float Shoulder(float2 v)
{
    return v.y+.23*v.x;
}

// Long clearings along valleys and headlands. A broad grove has an edge,
// a patchy understory and a core. Leave sight lines hundreds of metres long.
float Woodland(float2 p)
{
    float2 bend=92*float2(Noise(p/347,9310),Noise(p/416,9311));
    float value=Noise((p+bend)/float2(224,391),9312)+.38*Noise(p/109,9313);
    Island a=IslandAt(p);
    float2 v=FromSummit(a);
    // Broken, winding grassland follows the accessible shoulder. Make the
    // approach legible from below even on the wettest forested islands.
    float crossSlope=abs(Shoulder(v)*a.radius+min(.014*a.radius,135.)*Noise(p/497,9314));
    float width=clamp(.006*a.radius,18.,112.);
    float pass=(1-smoothstep(width*.33,width,crossSlope))*smoothstep(-.68,-.46,v.x)*(1-smoothstep(-.05,.01,v.x));
    float grove=smoothstep(-.24,.23,value+.40*(a.moisture-.52));
    return lerp(grove,.99,OldGrowth(p))*(1-pass);
}

float OutcropBelt(float2 p)
{
    return smoothstep(-.08,.30,Noise(p/156,9340)+.36*Noise(p/42,9341));
}
