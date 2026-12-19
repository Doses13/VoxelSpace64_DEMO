Texture2D<float4> atlas : register(t0);
SamplerState nearest : register(s0);
void PSMain(float4 position:SV_POSITION,float2 uv:TEXCOORD,float4 color:COLOR,nointerpolation float fade:TEXCOORD1)
{
    // Only one representation casts into the cached tile.
    clip(abs(fade)-.5);
    clip(atlas.SampleLevel(nearest,uv,0).a-.5);
}
