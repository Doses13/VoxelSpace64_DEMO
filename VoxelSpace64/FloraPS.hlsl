#include "Flora.hlsli"
Texture2D<float4> atlas : register(t0);
Texture2D<float4> impostors : register(t2);
SamplerState nearest : register(s0);
float4 PSMain(float4 position:SV_POSITION,float2 uv:TEXCOORD,float4 color:COLOR,nointerpolation float fade:TEXCOORD1,
              nointerpolation float2 pose:TEXCOORD2) : SV_TARGET
{
    // Complementary cutouts preserve opaque depth in the overlap.
    float threshold=frac(52.982*frac(dot(floor(position.xy),float2(.06711,.00584))));
    clip(fade<0 ? threshold-(1+fade) : fade-threshold);
    if(uv.x<0) return color;
    if(uv.x>1)
    {
        // Dither between adjacent directions with one point sample.
        // A separate mask keeps coverage independent of the LOD fade.
        float2 jitter=frac(floor(position.xy)*float2(.75488,.56984)+floor(position.yx)*.41421);
        uint2 frame=uint2(floor(pose+jitter));
        frame.x=frame.x%12+12*(uint(uv.x)-1);
        uint width,height;
        impostors.GetDimensions(width,height);
        float2 sheetUV=(frame+frac(uv))*(64./float2(width,height));
        float4 tile=impostors.SampleLevel(nearest,sheetUV,0);
        float coverage=frac(52.982*frac(dot(floor(position.yx),float2(.06711,.00584))));
        clip(tile.a-max(.001,coverage));
        return float4(tile.rgb*color.rgb,color.a);
    }
    float4 texel=atlas.SampleLevel(nearest,uv,0);
    clip(texel.a-.5);
    // Cross the grain with another part of the same boulder photograph.
    uint material=uint(uv.x*AtlasTiles);
    if(material==12)
    {
        float2 st=frac(float2(uv.y,uv.x*AtlasTiles)*1.83+.27);
        float3 grain=atlas.SampleLevel(nearest,float2((12+st.x)/AtlasTiles,st.y),0).rgb;
        texel.rgb=lerp(texel.rgb,grain,.39);
    }
    // Pale photographic petals take the flower's pigment in the vertex shader.
    if(material==15) texel.rgb=texel.rrr;
    if(material==SwissCheeseTile) texel.rgb=texel.ggg;
    return float4(texel.rgb*color.rgb,color.a);
}
