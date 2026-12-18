struct DetailLayer
{
    uint material; float tileMeters,heightStrength,colorStrength;
    float patchMeters,coverage,minHeight,maxHeight;
    float4 colorA,colorB;
    uint seed; float slopeMin,slopeMax,padding;
};
StructuredBuffer<float4> detailTable : register(t1);
StructuredBuffer<DetailLayer> detailLayers : register(t2);
ByteAddressBuffer waterHeights : register(t4);
float WaterAt(uint2 p) { return asfloat(waterHeights.Load(p.y*rowPitch+p.x*4)); }
static const uint DetailStride=5461;
uint MipOffset(uint mip) { return (16384u-(16384u>>(2*mip)))/3u; }
float PathMask(float2 p,float altitude,float slope)
{
    float bend=Fractal(p/(maxRadius*.35),601);
    float pathDistance=abs(Noise(p/(maxRadius*.07)+bend,613));
    return (1-smoothstep(.018,.055,pathDistance))*smoothstep(beachHeight,beachHeight*3,altitude)
        *(1-smoothstep(.45,1,slope))*pathStrength;
}
float4 MaterialWeights(float2 p,float altitude,float slope)
{
    float rock=smoothstep(rockSlope*.55,rockSlope,slope)*smoothstep(-shoreBlend*.5,0,altitude);
    float sand=(1-smoothstep(beachHeight*.5,beachHeight*1.8,altitude))
        *smoothstep(-shoreBlend,0,altitude)*(1-rock);
    float dry=smoothstep(lushness*.7,.9,Noise(p/vegetationScale,617)*.5+.5);
    float dirt=max(dry*.6,PathMask(p,altitude,slope))*(1-rock)*(1-sand)*smoothstep(0,beachHeight,altitude);
    float grass=(1-sand)*(1-rock)*(1-dirt)*smoothstep(0,beachHeight,altitude);
    return float4(grass,sand,dirt,rock);
}
// Keep dry grass, wet soil and cinder out of the generic bright grass and
// sand stamps. Use identical patch weights for the height and color passes.
float4 GroundDetail(float2 p,float elevation,float water,float slope)
{
    float altitude=elevation-(water-seaLevel);
    if(!(padding&4)) return MaterialWeights(p,altitude,slope);
    if(altitude<=0) return 0;
    Habitat b=Habitats(p,elevation,altitude,slope,water>seaLevel);
    float pebble=smoothstep(.33,.95,slope+.15*Noise(p/11,2456));
    float grass=b.forest+b.ravine+.75*b.cloud+.6*b.strand+.65*b.lake;
    float sand=b.beach+b.strand*(1-smoothstep(1.5,4.5,altitude));
    float dirt=b.inlet+.74*b.dry+.35*b.lake+.2*b.forest+.27*b.ravine;
    float rock=b.cliff+b.summit;
    return lerp(float4(grass,sand,dirt,rock),float4(0,0,0,1),pebble);
}
float MaterialWeight(float4 weights,uint material)
{
    return weights[material];
}
float LayerMask(DetailLayer layer,float2 p,float altitude)
{
    float noise=Noise(p/layer.patchMeters,layer.seed+701)*.5+.5;
    float mask=layer.coverage>=1?1:(layer.coverage<=0?0:smoothstep(1-layer.coverage-.12,1-layer.coverage+.12,noise));
    float fade=min(1.0,(layer.maxHeight-layer.minHeight)*.1);
    return mask*smoothstep(layer.minHeight,layer.minHeight+fade,altitude)
        *(1-smoothstep(layer.maxHeight-fade,layer.maxHeight,altitude));
}
float4 DetailSample(uint layerIndex,DetailLayer layer,float2 p)
{
    float footprint=lod0Spacing*sampleStep;
    uint mip=uint(clamp(floor(log2(max(footprint*64/layer.tileMeters,1))),0,6));
    uint side=64u>>mip;
    // Fixed per-layer rotation, shared in world coordinates. True GPU box mips.
    float2 uv=p/layer.tileMeters;
    if(layer.seed&1) uv=uv.yx;
    if(layer.seed&2) uv.x=-uv.x;
    float2 texel=frac(uv+float2(.17,.31)*layer.seed)*side-.5;
    int2 lo=int2(floor(texel)); float2 f=frac(texel);
    uint2 a=uint2(lo)&(side-1),b=uint2(lo+1)&(side-1);
    uint offset=layerIndex*DetailStride+MipOffset(mip);
    return lerp(lerp(detailTable[offset+a.y*side+a.x],detailTable[offset+a.y*side+b.x],f.x),
        lerp(detailTable[offset+b.y*side+a.x],detailTable[offset+b.y*side+b.x],f.x),f.y);
}
