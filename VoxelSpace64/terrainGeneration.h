#pragma once

// Engine implementation: scheduling this work and caching its output will belong
// to Renderer. Games configure TerrainGenerator without using ezD3D12 directly.
#include "terrainGenerator.h"
#include <ezD3D12/ezD3D12.h>
#include <memory>
#include <utility>

namespace VS64
{
    struct TerrainGenerationRegion
    {
        // First interior sample in the fixed LOD 0 lattice; negatives are allowed.
        int32_t originX = 0, originZ = 0;
        uint32_t width = 256, height = 256;
        uint32_t lod = 0; // Step in that lattice = 2^lod.
        bool layered = false; // Reuse the splat length slot for a roof and floor.
        bool canopy = false; // Live tropical columns use color alpha for distant foliage.
    };

    struct GeneratedTerrainTile
    {
        TerrainGenerationRegion region;
        float sampleSpacing = 0;
        // Each texture is (width+2) x (height+2), with a one-sample neighbor border.
        // The first interior sample is texel (1,1). Heights are float meters;
        // Water levels are float meters. RGBA8 alpha stores habitat ID or canopy coverage.
        // Layered columns use the length textures for a pair of half floats,
        // the gap above the lower surface and its elevation relative to sea.
        std::unique_ptr<ezD3D12::Texture2D> height, color, length, water;
        // Reusable destination for overlap copies when the cache moves.
        std::unique_ptr<ezD3D12::Texture2D> alternateHeight, alternateColor, alternateLength, alternateWater;
        std::weak_ptr<const unsigned char> generatorSource;
        uint64_t generatorRevision=0;
    };

    class TerrainGenerationPipeline
    {
    public:
        explicit TerrainGenerationPipeline(ezD3D12::GraphicsContext& graphics);
        // Record height/detail/length/color work and GPU texture copies during
        // an active frame on the owning context; this never waits.
        // Keep this pipeline alive until its submitted work has completed.
        GeneratedTerrainTile Generate(const TerrainGenerator& generator, const TerrainGenerationRegion& region);
        // Reuse allocations and retain overlapping samples. Discard contents
        // when the generator revision changes; teleports regenerate in place.
        void Update(const TerrainGenerator& generator,GeneratedTerrainTile& tile,
            const TerrainGenerationRegion& region,bool discardContents=false);
        // Shared base-height export path: no microdetail, material stamps or
        // grass. Record successive row strips; pass readback on the final strip.
        void GenerateBaseMapRows(const TerrainGenerator& generator,ChunkCoordinate chunk,
            uint32_t firstRow,uint32_t rowCount,ezD3D12::ReadbackBuffer* readback=nullptr);
    private:
        ezD3D12::GraphicsContext& m_graphics;
        std::unique_ptr<ezD3D12::RootSignature> m_depthRoot, m_colorRoot, m_tableRoot;
        struct Recipe
        {
            std::unique_ptr<ezD3D12::ComputePipeline> depth, color;
        };
        Recipe m_classic, m_v2;
        Recipe& recipe(const TerrainGenerator& generator);
        std::unique_ptr<ezD3D12::ComputePipeline> m_lengthPipeline;
        std::unique_ptr<ezD3D12::ComputePipeline> m_heightDetailPipeline, m_tablePipeline;
        std::unique_ptr<ezD3D12::ComputePipeline> m_colorDetailPipeline;
        struct DetailCache
        {
            std::weak_ptr<const unsigned char> source;
            uint64_t revision=0;
            std::unique_ptr<ezD3D12::GPUBuffer> parameters, table;
        };
        std::vector<DetailCache> m_detailCaches;
        std::unique_ptr<ezD3D12::GPUBuffer> m_heights,m_baseHeights,m_colors,m_water;
        std::unique_ptr<ezD3D12::GPUBuffer> m_feedbackHeights,m_feedbackWater,m_unusedClearance;
        struct ConstantFrame
        {
            uint64_t sequence=0;
            size_t used=0;
            std::vector<std::unique_ptr<ezD3D12::Buffer>> pages;
        };
        std::array<ConstantFrame,ezD3D12::GraphicsContext::FramesInFlight> m_constants;
        std::pair<ezD3D12::Buffer*,size_t> Snapshot(const void* data,size_t bytes);
        void GenerateArea(const TerrainGenerator& generator,const TerrainGenerationRegion& region,
            GeneratedTerrainTile& tile,uint32_t x,uint32_t z,uint32_t width,uint32_t height);
        uint64_t m_generatedSamples=0,m_generationJobs=0;
    };
}
