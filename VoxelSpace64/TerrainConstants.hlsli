cbuffer TerrainConstants : register(b0)
{
    row_major float4x4 worldViewProjection;
    row_major float4x4 world;
    float3 lodOriginWorld; float innerRadius;
    float2 viewportSize; float splatSizePixels; float outerRadius;
    float2 gridOrigin; float sampleStep; float horizontalScale;
    uint2 mapSize; uint2 gridSize;
    uint2 baseMapSize; float baseSampleStep; uint tileSize;
    uint atlasColumns; uint detailEnabled; float detailHeightScale; uint tiled;
    // Up to eight surviving X blocks, packed as three-bit column indices.
    uint blockWidth; uint packedColumns; uint fullWidth; uint blockPadding;
    // Flags: generated source=1, water=2, source-limited footprint=4, waves=8,
    // curvature=16 (asfloat(mapSize) is local eye XZ, asfloat(tileSize) radius).
    float2 sourceOrigin; float sourceSpacing; uint generated;
};
