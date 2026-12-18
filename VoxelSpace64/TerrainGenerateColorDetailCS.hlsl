#include "TerrainGenerationConstants.hlsli"
#include "TerrainGenerationDetails.hlsli"
ByteAddressBuffer heights : register(t0);
ByteAddressBuffer baseColors : register(t3);
RWByteAddressBuffer colors : register(u0);
float Height(uint2 p) { return asfloat(heights.Load(p.y*rowPitch+p.x*4)); }
[numthreads(8,8,1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    uint2 p=id.xy;
    if(any(p>=outputSize)) return;
    uint address=p.y*rowPitch+p.x*4;
    uint packed=baseColors.Load(address);
    float3 color=float3(packed&255,(packed>>8)&255,(packed>>16)&255)/255.0;
    uint left=p.x?p.x-1:0,right=min(p.x+1,outputSize.x-1);
    uint top=p.y?p.y-1:0,bottom=min(p.y+1,outputSize.y-1);
    float spacing=lod0Spacing*sampleStep;
    float2 gradient=float2((Height(uint2(right,p.y))-Height(uint2(left,p.y)))/((right-left)*spacing),
        (Height(uint2(p.x,bottom))-Height(uint2(p.x,top)))/((bottom-top)*spacing));
    float slope=length(gradient),altitude=Height(p)-seaLevel;
    float2 world=WorldPosition(p); float4 weights=GroundDetail(world,altitude,WaterAt(p),slope);
    [loop] for(uint i=0;i<detailCount;++i)
    {
        DetailLayer layer=detailLayers[i];
        float slopeFade=(layer.slopeMin<=0?1:smoothstep(layer.slopeMin-.1,layer.slopeMin+.1,slope))
            *(1-smoothstep(layer.slopeMax-.1,layer.slopeMax+.1,slope));
        float weight=MaterialWeight(weights,layer.material)*LayerMask(layer,world,altitude)*slopeFade*layer.colorStrength;
        if(weight>0)
        {
            float4 detail=DetailSample(i,layer,world);
            color=lerp(color,detail.yzw,weight);
        }
    }
    uint3 rgb=uint3(round(saturate(color)*255));
    colors.Store(address,rgb.x|(rgb.y<<8)|(rgb.z<<16)|(packed&0xff000000));
}
