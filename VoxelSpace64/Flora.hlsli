cbuffer Flora : register(b0)
{
    row_major float4x4 wvp;
    float2 offset; float seaLevel; uint worldSeed;
    float3 origin; float limit;
    uint levelCount; float lodRadius; float windTime; float lighting;
    float4 levels[15]; // rebased first texel, spacing, texture width
    float3 light; float planetRadius;
    float2 cameraXZ; float weatherTime; float eyeY;
    float projectionScale; float detailScale; uint flags; float cullScale;
    uint4 layers[12]; // Grid side, first site, first source and first baked draw.
    uint4 drawBases[13];
    float4 contact[11]; // Feet in terrain space, body height (trailing samples decay).
    float4 motion;
};
struct Plant
{
    float3 root; float scale;
    float2 rotation; float tint; float shade;
    float2 grade; // Local slope for loose objects and low foliage.
};
struct DrawRef { uint slot; float fade; };
uint DrawBase(uint model) { return drawBases[model/4][model%4]; }
