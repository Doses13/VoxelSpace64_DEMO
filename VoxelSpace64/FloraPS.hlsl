Texture2D<float4> atlas : register(t0);
SamplerState nearest : register(s0);
float4 PSMain(float4 position:SV_POSITION,float2 uv:TEXCOORD,float4 color:COLOR) : SV_TARGET
{
    float4 texel=atlas.SampleLevel(nearest,uv,0);
    clip(texel.a-.5);
    return float4(texel.rgb*color.rgb,color.a);
}
