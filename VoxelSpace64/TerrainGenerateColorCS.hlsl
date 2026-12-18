#include "TerrainGenerationConstants.hlsli"
#include "TerrainGenerationDetails.hlsli"
ByteAddressBuffer heights : register(t0);
RWByteAddressBuffer colors : register(u0);
float Height(uint2 p) { return asfloat(heights.Load(p.y*rowPitch+p.x*4)); }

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
        float chance=PalmDensity(smoothstep(-.38,.32,Grove(site)),elevation);
        float soil=radial*(Random(cell,1435)<chance ? 1 : 0);
        land*=lerp(1,float3(.39,.51,.68),soil*(1-scree));
    }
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
