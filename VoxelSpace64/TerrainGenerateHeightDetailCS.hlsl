#include "TerrainGenerationConstants.hlsli"
#include "TerrainGenerationDetails.hlsli"
ByteAddressBuffer baseHeights : register(t0);
RWByteAddressBuffer heights : register(u0);
[numthreads(8,8,1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if(any(id.xy>=outputSize)) return;
    uint address=id.y*rowPitch+id.x*4;
    float height=asfloat(baseHeights.Load(address)),altitude=height-seaLevel;
    float2 p=WorldPosition(id.xy);
    uint2 lo=uint2(id.x?id.x-1:0,id.y?id.y-1:0),hi=min(id.xy+1,outputSize-1);
    float spacing=lod0Spacing*sampleStep;
    float dx=(asfloat(baseHeights.Load(id.y*rowPitch+hi.x*4))-asfloat(baseHeights.Load(id.y*rowPitch+lo.x*4)))
        /((hi.x-lo.x)*spacing);
    float dz=(asfloat(baseHeights.Load(hi.y*rowPitch+id.x*4))-asfloat(baseHeights.Load(lo.y*rowPitch+id.x*4)))
        /((hi.y-lo.y)*spacing);
    float slope=length(float2(dx,dz));
    float water=WaterAt(id.xy);
    float4 materials=GroundDetail(p,altitude,water,slope);
    // Fade geometry stamps over the swash zone while preserving dry-sand
    // color detail. A tiny negative stamp must not create a water pocket.
    float dry=(padding&8) ? smoothstep(.055,.46,height-water) : 1;
    if(!(padding&4))
        materials.w=max(materials.w,smoothstep(max(1,islandHeight*.35),max(2,islandHeight*.8),altitude)*.6);
    [loop] for(uint i=0;i<detailCount;++i)
    {
        DetailLayer layer=detailLayers[i];
        float slopeFade=(layer.slopeMin<=0?1:smoothstep(layer.slopeMin-.1,layer.slopeMin+.1,slope))
            *(1-smoothstep(layer.slopeMax-.1,layer.slopeMax+.1,slope));
        float weight=MaterialWeight(materials,layer.material)*LayerMask(layer,p,altitude)*slopeFade*dry;
        float fade=1-smoothstep(layer.tileMeters*.25,layer.tileMeters,lod0Spacing*sampleStep);
        if(weight*fade>0) height+=DetailSample(i,layer,p).x*layer.heightStrength*weight*fade;
    }
    heights.Store(address,asuint(height));
}
