cbuffer ColumnConstants : register(b0)
{
    row_major float4x4 columnWorld;
    row_major float4x4 columnWVP;
    row_major float4x4 columnInverseWVP;
    float3 columnCamera; float columnScale;
    float3 columnLODOrigin; float columnLOD0;
    uint2 columnViewport; uint2 columnSize;
    float4 columnAngles; // azimuth start/span, elevation min/max
    float columnRadius; float columnStart; float columnLimit; float columnDetailScale;
    uint2 columnMapSize; uint columnBaseCount; uint columnDetailCount;
    uint columnBoundsCount; uint columnHasDetail; uint columnTiled; uint columnAtlasColumns;
    float columnMinHeight; float columnMaxHeight; float columnDetailPeak; float columnAngularScale;
    float columnWorldScale; float columnLODOffset; uint columnSegmentHeight; uint columnSegments;
    uint4 columnBoundOffsets[4];
    // Generated flags include waves (8), curvature (16) and one coastal shelf (32).
    uint columnGenerated; float columnSeaLevel; uint2 columnGeneratedPadding;
    float4 columnGeneratedLevels[15]; // texture origin X/Z, sample spacing, texture side.
};

// A visible terrain segment h(r)=gradient*r+intercept, shared by its filled span.
// Resolve intersects each actual camera ray with this segment to recover depth.
struct ColumnPixel { float gradient, intercept, radius; uint color; };
