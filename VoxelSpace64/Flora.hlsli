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
    uint4 drawBases[14];
    float4 contact[11]; // Feet in terrain space, body height (trailing samples decay).
    float4 motion;
    float4 geography; // V2 region spacing, min/max radius and land coverage
};
struct Plant
{
    float3 root; float scale;
    float2 rotation; float tint; float shade;
    float2 grade; // Local slope for loose objects and low foliage.
};
struct DrawRef { uint slot; float fade; };
static const uint FormStride=52;
static const uint FirstCard=34;
static const uint Monstera=33;
// Match FloraModels::Tile. Both passes need the same atlas pitch.
static const uint SwissCheeseTile=21;
static const uint AtlasTiles=22;
uint DrawBase(uint draw)
{
    uint model=draw%FormStride;
    return drawBases[model/4][model%4]+(draw/FormStride)*drawBases[13].w;
}
