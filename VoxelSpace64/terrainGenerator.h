#pragma once

#include <DirectXMath.h>
#include <cstdint>
#include <vector>
#include <memory>
#include "terrainHeightCache.h"

namespace VS64
{
    // Distances and heights are meters in terrain-local space. Height is positive up.
    // This stage describes the shape, including ground below sea level.
    struct TerrainDepthGenerator
    {
        float seaLevel = 0.0f;
        float islandSpacing = 8192.0f; // Regional chain spacing, not a repeating map.
        float minIslandRadius = 80.0f;
        float maxIslandRadius = 1400.0f;
        float islandHeight = 600.0f;
        float seaFloorDepth = 100.0f;
        float shorePower = 1.15f;
        float coastDistortion = 0.42f;
        float hills = 0.45f;
        float detailHeight = 1.0f;
        float detailWavelength = 8.0f;
        // Coverage is a monotonic land-density control, not an exact local quota.
        float landCoverage = 0.22f;
        float chainLength = 7200.0f;
        float chainBend = 0.65f;
        float domainWarp = 0.35f;
        float ridgeStrength = 0.65f;
        float erosionStrength = 0.55f;
        float cliffStrength = 0.65f;
        float terraceStrength = 0.35f;
        float volcanoChance = 0.18f;
        float craterDepth = 0.65f;
        float pathStrength = 0.35f;
        float fantasyStrength = 0.2f;
        float heightVariation = 0.6f;
        float islandElongation = 1.5f;
        float erosionScale = 160.0f;
        float macroVariation = 0.6f;
        float beachWidth = 110.0f; // Maximum cove beach width in meters.
        float beachSlope = 0.035f; // Gentle cove rise/run before the inland ramp.
        float coveStrength = 1.0f;
        float coastVariation = 1.0f; // Mix coves, beach/bluffs and sea cliffs.
        float lakeChance = 0.3f; // Up to three seeded basins on eligible islands.
        float lakeMinIslandRadius = 3500.0f;
        float lakeMinRadius = 35.0f;
        float lakeMaxRadius = 1200.0f; // Most basins are small; occasional kilometer-wide lakes.
        float lakeDepth = 20.0f;
        float lakeElevationMin = 0.18f, lakeElevationMax = 0.5f; // Fraction of island peak height.
        float heightSizePower = 0.0f; // Positive: scale relief by (radius/maxRadius)^power. 0 retains the compact-island profile.
        bool coastalShelves = false; // Isolated tidal caves in exposed headlands.
        bool pillarKarst = false; // Inland towers with broad, vegetated crowns.
        bool archipelagoRelief = false; // Coupled coastal, ridge and catchment profiles.
    };

    // The color shader reads the generated heights and derives slope from neighbors.
    // These are terrain colors; water itself is a separate future render pass.
    struct TerrainColorGenerator
    {
        float beachHeight = 5.0f; // Above sea level.
        float snowHeight = 1400.0f; // Tropical peaks remain green by default.
        float rockSlope = 1.25f; // Rise/run, not degrees.
        float variation = 0.1f;
        DirectX::XMFLOAT4 seabed{0.025f, 0.14f, 0.22f, 1.0f};
        DirectX::XMFLOAT4 sand{0.88f, 0.78f, 0.51f, 1.0f};
        DirectX::XMFLOAT4 grass{0.16f, 0.43f, 0.1f, 1.0f};
        DirectX::XMFLOAT4 rock{0.32f, 0.29f, 0.23f, 1.0f};
        DirectX::XMFLOAT4 snow{0.88f, 0.90f, 0.91f, 1.0f};
        float shoreBlend = 12.0f;
        float vegetationScale = 110.0f;
        float lushness = 0.85f;
        float reliefShading = 0.35f; // Optional baked relief; set 0 for unlit albedo.
        DirectX::XMFLOAT4 dirt{0.43f, 0.29f, 0.14f, 1.0f};
        DirectX::XMFLOAT4 shallow{0.08f, 0.51f, 0.48f, 1.0f};
        DirectX::XMFLOAT4 cliff{0.55f, 0.48f, 0.32f, 1.0f};
        bool tropicalBiomes = false; // Coastal groves and lowland vegetation palette.
    };

    enum class TerrainDetailMaterial : uint32_t { Grass, Sand, Dirt, Rock };
    // One entry generates a periodic 64x64 height/color tile and its GPU mips.
    // Large world-coordinate masks place patches of these tiles on the terrain.
    struct TerrainDetailLayer
    {
        TerrainDetailMaterial material = TerrainDetailMaterial::Grass;
        float tileMeters = 1.0f;
        float heightStrength = 0.04f;
        float colorStrength = 0.3f;
        float patchMeters = 16.0f;
        float coverage = 0.7f;
        float minHeight = -10000.0f, maxHeight = 10000.0f; // Relative to sea level.
        DirectX::XMFLOAT4 colorA{0.12f,0.32f,0.07f,1};
        DirectX::XMFLOAT4 colorB{0.3f,0.5f,0.12f,1};
        uint32_t seed = 1;
        float slopeMin = 0, slopeMax = 1000;
        float padding = 0;
    };
    static_assert(sizeof(TerrainDetailLayer) == 80);

    // A generator owns one recipe for its lifetime, including CPU ground exports.
    enum class TerrainShaderSet { Classic, ArchipelagoV2 };

    // A description of a procedural source, not a scene object or a GPU allocation.
    // The same seed/settings/world sample coordinate always describe the same land.
    class TerrainGenerator
    {
    public:
        explicit TerrainGenerator(uint32_t seed = 1, TerrainShaderSet shaders = TerrainShaderSet::Classic);
        TerrainShaderSet getShaderSet() const { return m_shaders; }
        TerrainGenerator(const TerrainGenerator&) = delete;
        TerrainGenerator& operator=(const TerrainGenerator&) = delete;
        void setSeed(uint32_t seed) { if (seed != m_seed) { m_seed = seed; ++m_revision; ++m_baseRevision; m_baseMaps.setSourceRevision(m_baseRevision); } }
        uint32_t getSeed() const { return m_seed; }
        uint64_t getRevision() const { return m_revision; }
        uint64_t getBaseMapRevision() const {return m_baseRevision;}
        TerrainHeightCache& getBaseMapCache() const {m_baseMaps.setSourceRevision(m_baseRevision);return m_baseMaps;}

        // Logical samples per reference-area side, NOT a physical texture dimension.
        // 1024m / 65536 = 1/64m per LOD 0 sample. LOD n doubles this n times.
        void setLOD0SamplesPerSide(uint32_t samples);
        uint32_t getLOD0SamplesPerSide() const { return m_lod0SamplesPerSide; }
        void setReferenceSize(float meters);
        float getReferenceSize() const { return m_referenceSize; }
        float getLOD0SampleSpacing() const;

        void setDepthGenerator(const TerrainDepthGenerator& generator);
        const TerrainDepthGenerator& getDepthGenerator() const { return m_depth; }
        void setColorGenerator(const TerrainColorGenerator& generator);
        const TerrainColorGenerator& getColorGenerator() const { return m_color; }
        void setDetailLayers(std::vector<TerrainDetailLayer> layers);
        const std::vector<TerrainDetailLayer>& getDetailLayers() const { return m_details; }
        // Conservative limits for rendering; no CPU evaluation of terrain noise.
        DirectX::XMFLOAT2 getHeightBounds() const;

    private:
        friend class TerrainGenerationPipeline;
        std::shared_ptr<const unsigned char> m_lifetime=std::make_shared<const unsigned char>(0);
        const TerrainShaderSet m_shaders;
        uint32_t m_seed = 1;
        uint64_t m_revision = 1;
        uint64_t m_baseRevision = 1;
        mutable TerrainHeightCache m_baseMaps;
        uint32_t m_lod0SamplesPerSide = 65536;
        float m_referenceSize = 1024.0f;
        TerrainDepthGenerator m_depth;
        TerrainColorGenerator m_color;
        std::vector<TerrainDetailLayer> m_details;
    };
}
