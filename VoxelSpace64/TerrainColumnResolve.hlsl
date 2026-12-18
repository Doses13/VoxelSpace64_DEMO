#include "TerrainColumnConstants.hlsli"
#include "TerrainColumnMath.hlsli"
StructuredBuffer<ColumnPixel> columnPixels : register(t0);
StructuredBuffer<uint4> columnStates : register(t1);
struct Output {float4 color:SV_TARGET; float depth:SV_DEPTH;};
Output PSMain(float4 screen:SV_POSITION)
{
    float2 ndc=screen.xy/float2(columnViewport)*float2(2,-2)+float2(-1,1);
    float4 farPoint=mul(float4(ndc,0,1),columnInverseWVP);
    float3 ray=farPoint.xyz/farPoint.w-columnCamera;
    float horizontal=max(length(ray.xz),1.e-10);
    float azimuth=ColumnAngle(ray.z,ray.x)-columnAngles.x;
    azimuth-=floor(azimuth/6.28318530718)*6.28318530718;
    float elevation=ColumnAngle(ray.y,horizontal);
    float2 uv=float2(azimuth/columnAngles.y,(columnAngles.w-elevation)/(columnAngles.w-columnAngles.z));
    if (any(uv<0) || any(uv>=1)) discard;
    uint2 pixel=min(uint2(uv*columnSize),columnSize-1);
    if (pixel.y<columnStates[(pixel.y/columnSegmentHeight)*columnSize.x+pixel.x].x) discard;
    ColumnPixel terrain=columnPixels[ColumnPixelIndex(pixel.x,pixel.y)];
    // A sight line through the roof gap may end in open sky.
    if(terrain.radius<=0) discard;
    float denominator=ray.y/horizontal-terrain.gradient;
    float radius=abs(denominator)>1.e-10?(terrain.intercept-columnCamera.y)/denominator:terrain.radius;
    if (radius<=0 || radius>terrain.radius*1.02) radius=terrain.radius;
    float3 position=columnCamera+ray*(radius/horizontal);
    if (!columnTiled && (any(position.xz<0) || any(position.xz>float2(columnMapSize-1)*columnScale))) discard;
    float3 world=mul(float4(position,1),columnWorld).xyz;
    if (columnLimit>0 && length(world-columnLODOrigin)>=columnLimit) discard;
    float4 clip=mul(float4(position,1),columnWVP);
    if (clip.w<=0 || clip.z<0 || clip.z>clip.w) discard;
    Output output;
    output.color=float4(terrain.color&255,(terrain.color>>8)&255,(terrain.color>>16)&255,terrain.color>>24)/255.0;
    output.depth=clip.z/clip.w;
    return output;
}
