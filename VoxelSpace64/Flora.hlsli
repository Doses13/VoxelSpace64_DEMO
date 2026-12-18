cbuffer Flora : register(b0)
{
    row_major float4x4 wvp;
    float2 offset; float seaLevel; uint worldSeed;
    float3 origin; float limit;
    uint levelCount; float lodRadius; float windTime; float lighting;
    float4 levels[15]; // rebased first texel, spacing, texture width
    float3 light; float planetRadius;
    float2 cameraXZ; float2 padding;
};
struct Plant
{
    float3 root; float scale;
    float2 rotation; float tint; float shade;
};
// Each model belongs to exactly one dispatch plane.
static const uint Grid = 128;
