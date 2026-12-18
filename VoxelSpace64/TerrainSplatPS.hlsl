struct PixelInput
{
    float4 position : SV_POSITION;
    nointerpolation float4 color : COLOR0;
};

float4 PSMain(PixelInput input) : SV_TARGET
{
    return input.color;
}
