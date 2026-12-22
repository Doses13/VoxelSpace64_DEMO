#include "pch.h"
#include "terrainGenerator.h"
#include <cmath>
#include <stdexcept>

namespace
{
    bool Positive(float value) { return std::isfinite(value) && value > 0; }
    bool Nonnegative(float value) { return std::isfinite(value) && value >= 0; }
    bool Unit(float value) { return Nonnegative(value) && value <= 1; }
    bool Color(const DirectX::XMFLOAT4& color)
    {
        const float values[]{color.x, color.y, color.z, color.w};
        for (float value : values)
            if (!std::isfinite(value) || value < 0 || value > 1) return false;
        return true;
    }
}

VS64::TerrainGenerator::TerrainGenerator(uint32_t seed, TerrainShaderSet shaders) : m_shaders(shaders), m_seed(seed)
{
    auto add=[&](TerrainDetailMaterial material,float tile,float height,float strength,float patch,float coverage,
        DirectX::XMFLOAT4 a,DirectX::XMFLOAT4 b,uint32_t salt) {
        TerrainDetailLayer layer;
        layer.material=material; layer.tileMeters=tile; layer.heightStrength=height;
        layer.colorStrength=strength; layer.patchMeters=patch; layer.coverage=coverage;
        layer.colorA=a; layer.colorB=b; layer.seed=salt; m_details.push_back(layer);
    };
    add(TerrainDetailMaterial::Grass,1.25f,.38f,.5f,18,.85f,{.1f,.3f,.055f,1},{.28f,.5f,.11f,1},11);
    add(TerrainDetailMaterial::Grass,3,.55f,.35f,45,.4f,{.16f,.36f,.06f,1},{.42f,.57f,.16f,1},29);
    add(TerrainDetailMaterial::Sand,.75f,.025f,.25f,12,.9f,{.7f,.59f,.36f,1},{.96f,.86f,.62f,1},43);
    add(TerrainDetailMaterial::Sand,2.5f,.06f,.18f,27,.25f,{.51f,.43f,.29f,1},{.85f,.76f,.53f,1},61);
    add(TerrainDetailMaterial::Dirt,1.7f,.045f,.32f,25,.6f,{.28f,.19f,.09f,1},{.56f,.39f,.2f,1},83);
    add(TerrainDetailMaterial::Rock,3.5f,.16f,.35f,32,.8f,{.22f,.23f,.17f,1},{.57f,.52f,.37f,1},107);
}

void VS64::TerrainGenerator::setLOD0SamplesPerSide(uint32_t samples)
{
    if (!samples || (samples & (samples - 1)) || samples > (1u << 24))
        throw std::invalid_argument("LOD 0 samples per side must be a power of two up to 16777216.");
    if (!Positive(m_referenceSize / samples))
        throw std::invalid_argument("LOD 0 sample spacing must be representable and positive.");
    m_lod0SamplesPerSide = samples;
    ++m_revision;
}

void VS64::TerrainGenerator::setReferenceSize(float meters)
{
    if (!Positive(meters) || !Positive(meters / m_lod0SamplesPerSide))
        throw std::invalid_argument("Terrain reference size and sample spacing must be finite and positive.");
    m_referenceSize = meters;
    ++m_revision;
}

float VS64::TerrainGenerator::getLOD0SampleSpacing() const
{
    return m_referenceSize / m_lod0SamplesPerSide;
}

void VS64::TerrainGenerator::setDepthGenerator(const TerrainDepthGenerator& g)
{
    // Classic looks up a 3x3 neighbourhood of chains. V2 reserves a strip of
    // ocean inside each region and caps the effective radius in IslandAt.
    if (!std::isfinite(g.seaLevel) || !Positive(g.islandSpacing) ||
        !Positive(g.minIslandRadius) || !Positive(g.maxIslandRadius) ||
        g.maxIslandRadius < g.minIslandRadius ||
        !Nonnegative(g.islandHeight) || !Positive(g.seaFloorDepth) || !Positive(g.shorePower) ||
        !Nonnegative(g.coastDistortion) || g.coastDistortion > 0.5f ||
        !Nonnegative(g.hills) || g.hills > 1 || !Nonnegative(g.detailHeight) ||
        !Positive(g.detailWavelength) || !Unit(g.landCoverage) || !Nonnegative(g.chainLength) ||
        !Unit(g.chainBend) || !Unit(g.domainWarp) || !Unit(g.ridgeStrength) || !Unit(g.erosionStrength) ||
        !Unit(g.cliffStrength) || !Unit(g.terraceStrength) || !Unit(g.volcanoChance) || !Unit(g.craterDepth) ||
        !Unit(g.pathStrength) || !Unit(g.fantasyStrength) || !Unit(g.heightVariation) ||
        !Positive(g.islandElongation) || g.islandElongation<1 || g.islandElongation>2 || !Positive(g.erosionScale) || !Unit(g.macroVariation) ||
        !Positive(g.beachWidth) || !Positive(g.beachSlope) || g.beachSlope>1 || !Unit(g.coveStrength) || !Unit(g.coastVariation) ||
        !Unit(g.lakeChance) || !Positive(g.lakeMinIslandRadius) || !Positive(g.lakeMinRadius) ||
        !Positive(g.lakeMaxRadius) || g.lakeMaxRadius<g.lakeMinRadius || !Positive(g.lakeDepth) ||
        !Unit(g.lakeElevationMin) || !Unit(g.lakeElevationMax) || g.lakeElevationMin>=g.lakeElevationMax ||
        !Nonnegative(g.heightSizePower) || g.heightSizePower>4 ||
        (m_shaders==TerrainShaderSet::Classic &&
         g.chainLength*(.5f+g.chainBend*.12f)+g.maxIslandRadius*g.islandElongation*(1+g.coastDistortion)*2>1.24f*g.islandSpacing))
        throw std::invalid_argument("Invalid depth settings; chain length and island radii must fit the regional neighborhood.");
    m_depth = g;
    ++m_revision;
    ++m_baseRevision;
    m_baseMaps.setSourceRevision(m_baseRevision);
}

void VS64::TerrainGenerator::setColorGenerator(const TerrainColorGenerator& g)
{
    if (!Positive(g.beachHeight) || !Positive(g.snowHeight) || g.snowHeight <= g.beachHeight ||
        !Positive(g.rockSlope) || !Nonnegative(g.variation) || g.variation > 1 ||
        !Positive(g.shoreBlend) || !Positive(g.vegetationScale) || !Unit(g.lushness) || !Unit(g.reliefShading) ||
        !Color(g.seabed) || !Color(g.sand) || !Color(g.grass) || !Color(g.rock) || !Color(g.snow) ||
        !Color(g.dirt) || !Color(g.shallow) || !Color(g.cliff))
        throw std::invalid_argument("Invalid terrain color settings; colors must be finite RGBA values in [0,1].");
    m_color = g;
    ++m_revision;
}

void VS64::TerrainGenerator::setDetailLayers(std::vector<TerrainDetailLayer> layers)
{
    if (layers.size()>16) throw std::invalid_argument("Terrain supports up to 16 detail layers.");
    for (const auto& l:layers)
        if (uint32_t(l.material)>uint32_t(TerrainDetailMaterial::Rock) || !Positive(l.tileMeters) || !Nonnegative(l.heightStrength) ||
            !Unit(l.colorStrength) || !Positive(l.patchMeters) || !Unit(l.coverage) ||
            !std::isfinite(l.minHeight) || !std::isfinite(l.maxHeight) || l.minHeight>=l.maxHeight ||
            !Nonnegative(l.slopeMin) || !Positive(l.slopeMax) || l.slopeMin>=l.slopeMax || !Color(l.colorA) || !Color(l.colorB))
            throw std::invalid_argument("Invalid terrain detail layer settings.");
    m_details=std::move(layers); ++m_revision;
}

DirectX::XMFLOAT2 VS64::TerrainGenerator::getHeightBounds() const
{
    float detail=0;
    for (const auto& layer:m_details) detail+=layer.heightStrength;
    if(m_shaders==TerrainShaderSet::ArchipelagoV2)
    {
        // Peak multiplier <= 1 + .59*.52 + .21*.5. The three table
        // levels, waterfall shelf, hill belt and lowland can also overlap.
        return {m_depth.seaLevel-m_depth.seaFloorDepth-12-detail,
                m_depth.seaLevel+1.42f*m_depth.islandHeight+960+detail};
    }
    return {m_depth.seaLevel-m_depth.seaFloorDepth-m_depth.islandHeight*m_depth.erosionStrength-m_depth.lakeDepth*1.5f-detail-m_depth.detailHeight,
        m_depth.seaLevel+m_depth.islandHeight*(2.5f+m_depth.hills+m_depth.fantasyStrength)+detail+m_depth.detailHeight};
}
