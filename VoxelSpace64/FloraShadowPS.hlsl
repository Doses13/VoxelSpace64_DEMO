Texture2D<float4> atlas : register(t0);
SamplerState nearest : register(s0);
void PSMain(float4 position:SV_POSITION,float2 uv:TEXCOORD)
{
    clip(atlas.SampleLevel(nearest,uv,0).a-.5);
}
