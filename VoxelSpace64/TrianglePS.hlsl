
struct PixelInput
{
    float4 position : SV_POSITION;
    float3 color : COLOR0;
};

float4 PSMain(PixelInput input) : SV_TARGET0
{
    return float4(input.color, 1.0f);
}