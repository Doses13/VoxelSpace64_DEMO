#include "pch.h"
#include "terrainGeneration.h"
#include <cmath>
#include <limits>
#include <stdexcept>
#include <algorithm>

namespace
{
    // Match TerrainGenerationConstants.hlsli, including each 16-byte register.
    struct GenerationConstants
    {
        uint32_t width, height;
        int32_t originX, originZ;
        uint32_t step, seed, rowPitch, padding = 0;
        float spacing, seaLevel, islandSpacing, minRadius;
        float maxRadius, islandHeight, seaFloorDepth, shorePower;
        float coastDistortion, hills, detailHeight, detailWavelength;
        float beachHeight, snowHeight, rockSlope, variation;
        DirectX::XMFLOAT4 seabed, sand, grass, rock, snow;
        float landCoverage, chainLength, chainBend, domainWarp;
        float ridgeStrength, erosionStrength, cliffStrength, terraceStrength;
        float volcanoChance, craterDepth, pathStrength, fantasyStrength;
        float heightVariation, islandElongation, erosionScale, macroVariation;
        float shoreBlend, vegetationScale, lushness, reliefShading;
        DirectX::XMFLOAT4 dirt, shallow, cliff;
        uint32_t detailCount, detailMip=0, detailOffset=0, detailPadding=0;
        float beachWidth, beachSlope, coveStrength, coastVariation;
        float lakeChance, lakeMinIslandRadius, lakeMinRadius, lakeMaxRadius;
        float lakeDepth, lakeElevationMin, lakeElevationMax, heightSizePower;
    };
    static_assert(sizeof(GenerationConstants) == 368);

    GenerationConstants MakeConstants(const VS64::TerrainGenerator& generator)
    {
        GenerationConstants c{};
        const auto& d=generator.getDepthGenerator();
        const auto& color=generator.getColorGenerator();
        if (color.tropicalBiomes) c.padding |= 4; // Generation flags, bits 0–1 reserved for base feedback.
        if (d.archipelagoRelief) c.padding |= 8;
        if (d.coastalShelves) c.padding |= 32;
        if (d.pillarKarst) c.padding |= 64;
        c.seed=generator.getSeed(); c.spacing=generator.getLOD0SampleSpacing();
        c.seaLevel = d.seaLevel; c.islandSpacing = d.islandSpacing; c.minRadius = d.minIslandRadius;
        c.maxRadius = d.maxIslandRadius; c.islandHeight = d.islandHeight;
        c.seaFloorDepth = d.seaFloorDepth; c.shorePower = d.shorePower;
        c.coastDistortion = d.coastDistortion; c.hills = d.hills;
        c.detailHeight = d.detailHeight; c.detailWavelength = d.detailWavelength;
        c.beachHeight = color.beachHeight; c.snowHeight = color.snowHeight;
        c.rockSlope = color.rockSlope; c.variation = color.variation;
        c.seabed = color.seabed; c.sand = color.sand; c.grass = color.grass; c.rock = color.rock; c.snow = color.snow;
        c.landCoverage=d.landCoverage; c.chainLength=d.chainLength; c.chainBend=d.chainBend; c.domainWarp=d.domainWarp;
        c.ridgeStrength=d.ridgeStrength; c.erosionStrength=d.erosionStrength; c.cliffStrength=d.cliffStrength; c.terraceStrength=d.terraceStrength;
        c.volcanoChance=d.volcanoChance; c.craterDepth=d.craterDepth; c.pathStrength=d.pathStrength; c.fantasyStrength=d.fantasyStrength;
        c.heightVariation=d.heightVariation; c.islandElongation=d.islandElongation; c.erosionScale=d.erosionScale; c.macroVariation=d.macroVariation;
        c.shoreBlend=color.shoreBlend; c.vegetationScale=color.vegetationScale; c.lushness=color.lushness; c.reliefShading=color.reliefShading;
        c.dirt=color.dirt; c.shallow=color.shallow; c.cliff=color.cliff;
        c.detailCount=uint32_t(generator.getDetailLayers().size());
        c.beachWidth=d.beachWidth; c.beachSlope=d.beachSlope;
        c.coveStrength=d.coveStrength; c.coastVariation=d.coastVariation;
        c.lakeChance=d.lakeChance; c.lakeMinIslandRadius=d.lakeMinIslandRadius;
        c.lakeMinRadius=d.lakeMinRadius; c.lakeMaxRadius=d.lakeMaxRadius;
        c.lakeDepth=d.lakeDepth; c.lakeElevationMin=d.lakeElevationMin;
        c.lakeElevationMax=d.lakeElevationMax; c.heightSizePower=d.heightSizePower;
        return c;
    }

    float ValidateRegion(const VS64::TerrainGenerator& generator,const VS64::TerrainGenerationRegion& region)
    {
        if (!region.width || !region.height || region.width>4094 || region.height>4094 || region.lod>30)
            throw std::invalid_argument("Generate a region of 1..4094 samples per side and LOD 0..30.");
        const int64_t step=int64_t(1)<<region.lod;
        auto axis=[&](int32_t origin,uint32_t size) {
            // One output border plus three working neighbors for the composed
            // height-detail and length stencils, including at copied cache edges.
            if(int64_t(origin)-4*step<INT32_MIN || int64_t(origin)+(int64_t(size)+3)*step>INT32_MAX)
                throw std::out_of_range("Generated region and stencil halo exceed signed sample coordinates.");
        };
        axis(region.originX,region.width); axis(region.originZ,region.height);
        const float spacing=std::ldexp(generator.getLOD0SampleSpacing(),region.lod);
        if(!std::isfinite(spacing)) throw std::overflow_error("Generated sample spacing is too large.");
        return spacing;
    }
}

VS64::TerrainGenerationPipeline::TerrainGenerationPipeline(ezD3D12::GraphicsContext& graphics)
    : m_graphics(graphics)
{
    using namespace ezD3D12;
    m_depthRoot = std::make_unique<RootSignature>(graphics,
        std::initializer_list<ConstantBufferBinding>{{0}},
        std::initializer_list<TextureBinding>{}, std::initializer_list<SamplerBinding>{},
        std::initializer_list<StorageBufferBinding>{{0, ShaderStage::All, BufferAccess::ReadWrite}, {1, ShaderStage::All, BufferAccess::ReadWrite},
            {2, ShaderStage::All, BufferAccess::ReadWrite}});
    m_colorRoot = std::make_unique<RootSignature>(graphics,
        std::initializer_list<ConstantBufferBinding>{{0}},
        std::initializer_list<TextureBinding>{}, std::initializer_list<SamplerBinding>{},
        std::initializer_list<StorageBufferBinding>{{0}, {1}, {2}, {3}, {4}, {0, ShaderStage::All, BufferAccess::ReadWrite}});
    m_tableRoot = std::make_unique<RootSignature>(graphics,
        std::initializer_list<ConstantBufferBinding>{{0}},
        std::initializer_list<TextureBinding>{},std::initializer_list<SamplerBinding>{},
        std::initializer_list<StorageBufferBinding>{{2},{0,ShaderStage::All,BufferAccess::ReadWrite}});
    m_lengthPipeline = std::make_unique<ComputePipeline>(graphics, *m_colorRoot, L"TerrainGenerateLengthCS.cso");
    m_heightDetailPipeline = std::make_unique<ComputePipeline>(graphics,*m_colorRoot,L"TerrainGenerateHeightDetailCS.cso");
    m_tablePipeline = std::make_unique<ComputePipeline>(graphics,*m_tableRoot,L"TerrainGenerateDetailTableCS.cso");
    m_colorDetailPipeline = std::make_unique<ComputePipeline>(graphics,*m_colorRoot,L"TerrainGenerateColorDetailCS.cso");
}

VS64::TerrainGenerationPipeline::Recipe& VS64::TerrainGenerationPipeline::recipe(const TerrainGenerator& generator)
{
    const bool v2=generator.getShaderSet()==TerrainShaderSet::ArchipelagoV2;
    auto& r=v2 ? m_v2 : m_classic;
    if(!r.depth)
        r.depth=std::make_unique<ezD3D12::ComputePipeline>(m_graphics,*m_depthRoot,
            v2 ? L"ArchipelagoV2DepthCS.cso" : L"TerrainGenerateDepthCS.cso");
    if(!r.color)
        r.color=std::make_unique<ezD3D12::ComputePipeline>(m_graphics,*m_colorRoot,
            v2 ? L"ArchipelagoV2ColorCS.cso" : L"TerrainGenerateColorCS.cso");
    return r;
}

VS64::GeneratedTerrainTile VS64::TerrainGenerationPipeline::Generate(
    const TerrainGenerator& generator, const TerrainGenerationRegion& region)
{
    const float spacing=ValidateRegion(generator,region);
    m_graphics.GetFrameIndex();
    GeneratedTerrainTile result{region,spacing};
    auto texture=[&](ezD3D12::TextureFormat format) {
        return std::make_unique<ezD3D12::Texture2D>(m_graphics,region.width+2,region.height+2,format);
    };
    const auto colorFormat=ezD3D12::TextureFormat::RGBA8_UNorm;
    const auto auxiliary=region.layered ? ezD3D12::TextureFormat::RG16_Float : ezD3D12::TextureFormat::R32_Float;
    result.height=texture(ezD3D12::TextureFormat::R32_Float);
    result.color=texture(colorFormat);
    result.length=texture(auxiliary);
    result.water=texture(ezD3D12::TextureFormat::R32_Float);
    result.alternateHeight=texture(ezD3D12::TextureFormat::R32_Float);
    result.alternateColor=texture(colorFormat);
    result.alternateLength=texture(auxiliary);
    result.alternateWater=texture(ezD3D12::TextureFormat::R32_Float);
    GenerateArea(generator,region,result,0,0,region.width+2,region.height+2);
    result.generatorSource=generator.m_lifetime; result.generatorRevision=generator.getRevision();
    return result;
}

void VS64::TerrainGenerationPipeline::Update(const TerrainGenerator& generator,GeneratedTerrainTile& tile,
    const TerrainGenerationRegion& region,bool discardContents)
{
    const float spacing=ValidateRegion(generator,region);
    m_graphics.GetFrameIndex();
    if(!tile.height || tile.region.width!=region.width || tile.region.height!=region.height ||
        tile.region.lod!=region.lod || tile.sampleSpacing!=spacing || !tile.alternateHeight ||
        tile.region.layered!=region.layered)
    {
        tile=Generate(generator,region); return;
    }
    const int64_t step=int64_t(1)<<region.lod;
    const int64_t dx=int64_t(region.originX)-tile.region.originX,dz=int64_t(region.originZ)-tile.region.originZ;
    const int64_t sx=dx/step,sz=dz/step;
    const uint32_t width=region.width+2,height=region.height+2;
    if(discardContents || tile.region.canopy!=region.canopy || tile.generatorSource.lock()!=generator.m_lifetime || tile.generatorRevision!=generator.getRevision() ||
        dx%step || dz%step || std::abs(sx)>=width || std::abs(sz)>=height)
        GenerateArea(generator,region,tile,0,0,width,height);
    else if(dx || dz)
    {
        const uint32_t x=uint32_t(std::max(int64_t(0),-sx)),z=uint32_t(std::max(int64_t(0),-sz));
        const uint32_t w=width-uint32_t(std::abs(sx)),h=height-uint32_t(std::abs(sz));
        m_graphics.CopyTextureRegion(*tile.alternateHeight,*tile.height,x,z,uint32_t(x+sx),uint32_t(z+sz),w,h);
        m_graphics.CopyTextureRegion(*tile.alternateColor,*tile.color,x,z,uint32_t(x+sx),uint32_t(z+sz),w,h);
        m_graphics.CopyTextureRegion(*tile.alternateLength,*tile.length,x,z,uint32_t(x+sx),uint32_t(z+sz),w,h);
        m_graphics.CopyTextureRegion(*tile.alternateWater,*tile.water,x,z,uint32_t(x+sx),uint32_t(z+sz),w,h);
        tile.height.swap(tile.alternateHeight); tile.color.swap(tile.alternateColor); tile.length.swap(tile.alternateLength);
        tile.water.swap(tile.alternateWater);
        // Non-overlapping strips cover exactly the newly exposed area. Each
        // dispatch evaluates a halo, but only copies its valid central samples.
        if(z) GenerateArea(generator,region,tile,0,0,width,z);
        if(z+h<height) GenerateArea(generator,region,tile,0,z+h,width,height-z-h);
        if(x) GenerateArea(generator,region,tile,0,z,x,h);
        if(x+w<width) GenerateArea(generator,region,tile,x+w,z,width-x-w,h);
    }
    tile.region=region;
    tile.generatorSource=generator.m_lifetime; tile.generatorRevision=generator.getRevision();
}

std::pair<ezD3D12::Buffer*,size_t> VS64::TerrainGenerationPipeline::Snapshot(const void* data,size_t bytes)
{
    auto& frame=m_constants[m_graphics.GetFrameIndex()];
    const auto sequence=m_graphics.GetFrameSequence();
    if(frame.sequence!=sequence) {frame.sequence=sequence;frame.used=0;}
    constexpr size_t pageBytes=65536,stride=512;
    const size_t page=frame.used/(pageBytes/stride),offset=(frame.used%(pageBytes/stride))*stride;
    if(page==frame.pages.size()) frame.pages.push_back(std::make_unique<ezD3D12::Buffer>(m_graphics,pageBytes,256));
    auto* buffer=frame.pages[page].get(); buffer->SetData(data,bytes,offset); ++frame.used;
    return {buffer,offset};
}

void VS64::TerrainGenerationPipeline::GenerateBaseMapRows(const TerrainGenerator& generator,ChunkCoordinate chunk,
    uint32_t firstRow,uint32_t rowCount,ezD3D12::ReadbackBuffer* readback)
{
    constexpr auto side=BaseHeightMap::Stride;
    constexpr size_t bytes=BaseHeightMap::SampleCount*sizeof(float);
    if(!rowCount || firstRow>=side || rowCount>side-firstRow || (readback && firstRow+rowCount!=side))
        throw std::invalid_argument("Invalid base map strip.");
    if(chunk.x<INT32_MIN/1024LL || chunk.z<INT32_MIN/1024LL ||
        chunk.x>(INT32_MAX-1024LL)/1024 || chunk.z>(INT32_MAX-1024LL)/1024)
        throw std::out_of_range("Base map exceeds the generator's signed meter coordinate range.");
    if(readback && readback->GetCapacity()<bytes) throw std::invalid_argument("Base map readback is too small.");
    auto c=MakeConstants(generator);
    c.width=side;c.height=rowCount;c.originX=int32_t(chunk.x*1024);c.originZ=int32_t(chunk.z*1024+firstRow);
    c.step=1;c.spacing=1;c.rowPitch=side*4;c.padding|=3;c.detailOffset=firstRow*c.rowPitch;
    if(!m_feedbackHeights)
    {
        m_feedbackHeights=std::make_unique<ezD3D12::GPUBuffer>(m_graphics,bytes);
        m_feedbackWater=std::make_unique<ezD3D12::GPUBuffer>(m_graphics,bytes);
        m_unusedClearance=std::make_unique<ezD3D12::GPUBuffer>(m_graphics,4);
    }
    auto [constants,offset]=Snapshot(&c,sizeof(c));
    recipe(generator).depth->Bind(m_graphics);m_graphics.BindConstantBuffer(0,*constants,offset);
    m_graphics.BindStorageBuffer(1,*m_feedbackHeights,ezD3D12::BufferAccess::ReadWrite);
    m_graphics.BindStorageBuffer(2,*m_feedbackWater,ezD3D12::BufferAccess::ReadWrite);
    m_graphics.BindStorageBuffer(3,*m_unusedClearance,ezD3D12::BufferAccess::ReadWrite);
    m_graphics.Dispatch((side+7)/8,(rowCount+7)/8);
    m_generatedSamples+=uint64_t(side)*rowCount; ++m_generationJobs;
    if(readback) m_graphics.CopyBufferToReadback(*readback,*m_feedbackHeights,bytes);
}

void VS64::TerrainGenerationPipeline::GenerateArea(const TerrainGenerator& generator,const TerrainGenerationRegion& region,
    GeneratedTerrainTile& result,uint32_t x,uint32_t z,uint32_t width,uint32_t height)
{
    constexpr uint32_t halo=3;
    const uint32_t step=1u<<region.lod;
    auto c=MakeConstants(generator);
    if(region.layered) c.padding|=16;
    else if(region.canopy) c.padding|=128;
    c.width = width+halo*2; c.height = height+halo*2;
    c.originX = int32_t(int64_t(region.originX)+(int64_t(x)-halo-1)*step);
    c.originZ = int32_t(int64_t(region.originZ)+(int64_t(z)-halo-1)*step);
    c.step = step; c.seed = generator.getSeed();
    c.rowPitch = (c.width * 4 + 255) & ~255u;
    c.spacing = generator.getLOD0SampleSpacing();


    using namespace ezD3D12;
    std::erase_if(m_detailCaches,[](const DetailCache& cache){return cache.source.expired();});
    auto found=std::find_if(m_detailCaches.begin(),m_detailCaches.end(),[&](const DetailCache& cache){return cache.source.lock()==generator.m_lifetime;});
    if(found==m_detailCaches.end()) { m_detailCaches.emplace_back(); found=std::prev(m_detailCaches.end()); found->source=generator.m_lifetime; }
    auto& cache=*found;
    if(cache.revision!=generator.getRevision())
    {
        const size_t count=std::max(size_t(1),generator.getDetailLayers().size());
        cache.parameters=std::make_unique<GPUBuffer>(m_graphics,count*sizeof(TerrainDetailLayer));
        cache.table=std::make_unique<GPUBuffer>(m_graphics,count*5461*16);
        TerrainDetailLayer empty;
        m_graphics.UploadBuffer(*cache.parameters,c.detailCount?generator.getDetailLayers().data():&empty,count*sizeof(TerrainDetailLayer));
        for(uint32_t mip=0;mip<7 && c.detailCount;++mip)
        {
            auto tableConstants=c; tableConstants.detailMip=mip;
            auto [snapshot,offset]=Snapshot(&tableConstants,sizeof(tableConstants));
            m_tablePipeline->Bind(m_graphics);
            m_graphics.BindConstantBuffer(0,*snapshot,offset);
            m_graphics.BindStorageBuffer(1,*cache.parameters,BufferAccess::ReadOnly);
            m_graphics.BindStorageBuffer(2,*cache.table,BufferAccess::ReadWrite);
            const uint32_t side=64u>>mip;
            m_graphics.Dispatch((side*side*c.detailCount+63)/64);
        }
        cache.revision=generator.getRevision();
    }
    const size_t bytes=size_t(c.rowPitch)*c.height;
    if(!m_heights || m_heights->GetCapacity()<bytes)
    {
        m_heights=std::make_unique<GPUBuffer>(m_graphics,bytes);
        m_baseHeights=std::make_unique<GPUBuffer>(m_graphics,bytes);
        m_colors=std::make_unique<GPUBuffer>(m_graphics,bytes);
        m_water=std::make_unique<GPUBuffer>(m_graphics,bytes);
    }
    auto& heights=*m_heights; auto& baseHeights=*m_baseHeights; auto& colors=*m_colors;
    auto [constants,constantOffset]=Snapshot(&c,sizeof(c));
    m_generatedSamples+=uint64_t(c.width)*c.height; ++m_generationJobs;

    auto& shaders=recipe(generator);
    shaders.depth->Bind(m_graphics);
    m_graphics.BindConstantBuffer(0,*constants,constantOffset);
    m_graphics.BindStorageBuffer(1, baseHeights, BufferAccess::ReadWrite);
    m_graphics.BindStorageBuffer(2,*m_water,BufferAccess::ReadWrite);
    m_graphics.BindStorageBuffer(3,colors,BufferAccess::ReadWrite);
    m_graphics.Dispatch((c.width + 7) / 8, (c.height + 7) / 8);

    m_heightDetailPipeline->Bind(m_graphics);
    m_graphics.BindConstantBuffer(0,*constants,constantOffset);
    m_graphics.BindStorageBuffer(1,baseHeights,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(2,*cache.table,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(3,*cache.parameters,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(4,*cache.parameters,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(5,*m_water,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(6,heights,BufferAccess::ReadWrite);
    m_graphics.Dispatch((c.width+7)/8,(c.height+7)/8);

    m_graphics.CopyBufferToTextureRegion(*result.height,heights,c.rowPitch,x,z,width,height,halo,halo);
    m_graphics.CopyBufferToTextureRegion(*result.water,*m_water,c.rowPitch,x,z,width,height,halo,halo);
    // A column tile uses the splat-length slot for the roof clearance
    // emitted by the depth pass. The two paths never need both at once.
    if (!region.layered)
    {
        // Lengths must see the grass blades. Material classification below uses
        // the unstamped ground, so a grass spike is not mistaken for a rock cliff.
        m_lengthPipeline->Bind(m_graphics);
        m_graphics.BindConstantBuffer(0,*constants,constantOffset);
        m_graphics.BindStorageBuffer(1, heights, BufferAccess::ReadOnly);
        m_graphics.BindStorageBuffer(2,*cache.table,BufferAccess::ReadOnly);
        m_graphics.BindStorageBuffer(3,*cache.parameters,BufferAccess::ReadOnly);
        m_graphics.BindStorageBuffer(4,*cache.parameters,BufferAccess::ReadOnly);
        m_graphics.BindStorageBuffer(5,*m_water,BufferAccess::ReadOnly);
        m_graphics.BindStorageBuffer(6, colors, BufferAccess::ReadWrite);
        m_graphics.Dispatch((c.width + 7) / 8, (c.height + 7) / 8);
    }
    m_graphics.CopyBufferToTextureRegion(*result.length,colors,c.rowPitch,x,z,width,height,halo,halo);

    // Reuse the two completed output buffers; keep the ground heights intact
    // until both color passes finish. No additional allocation or CPU readback.
    shaders.color->Bind(m_graphics);
    m_graphics.BindConstantBuffer(0,*constants,constantOffset);
    m_graphics.BindStorageBuffer(1,baseHeights,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(2,*cache.table,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(3,*cache.parameters,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(4,colors,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(5,*m_water,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(6,heights,BufferAccess::ReadWrite);
    m_graphics.Dispatch((c.width+7)/8,(c.height+7)/8);
    m_colorDetailPipeline->Bind(m_graphics);
    m_graphics.BindConstantBuffer(0,*constants,constantOffset);
    m_graphics.BindStorageBuffer(1,baseHeights,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(2,*cache.table,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(3,*cache.parameters,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(4,heights,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(5,*m_water,BufferAccess::ReadOnly);
    m_graphics.BindStorageBuffer(6,colors,BufferAccess::ReadWrite);
    m_graphics.Dispatch((c.width+7)/8,(c.height+7)/8);
    m_graphics.CopyBufferToTextureRegion(*result.color,colors,c.rowPitch,x,z,width,height,halo,halo);
}
