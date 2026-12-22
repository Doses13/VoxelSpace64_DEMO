#include "pch.h"
#include "renderer.h"
#include "scene.h"
#include "voxelTerrain.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <bit>

namespace
{
constexpr double Pi = 3.14159265358979323846;
struct ColumnConstants
{
    DirectX::XMFLOAT4X4 world, wvp, inverseWVP;
    DirectX::XMFLOAT3 camera;
    float scale;
    DirectX::XMFLOAT3 origin;
    float lod0;
    DirectX::XMUINT2 viewport, size;
    DirectX::XMFLOAT4 angles;
    float radius, start, limit, detailScale;
    DirectX::XMUINT2 mapSize;
    UINT baseCount, detailCount;
    UINT boundsCount, hasDetail, tiled, atlasColumns;
    float minHeight, maxHeight, detailPeak, angularScale;
    float worldScale, lodOffset;
    UINT segmentHeight, segments;
    UINT boundOffsets[16];
    UINT generated; float seaLevel; UINT generatedPadding[2];
    DirectX::XMFLOAT4 generatedLevels[15];
};
static_assert(sizeof(ColumnConstants) == 656);
double Dot(const DirectX::XMFLOAT3 &a, const DirectX::XMFLOAT3 &b)
{
    return double(a.x) * b.x + double(a.y) * b.y + double(a.z) * b.z;
}
// Bounds of the actual camera rectangle in terrain-aligned azimuth/elevation.
// Edge extrema and the vertical pole handle steep pitch and roll without
// treating world columns as vertical lines in the final camera image.
DirectX::XMFLOAT4 AngularBounds(const DirectX::XMFLOAT3 &f, const DirectX::XMFLOAT3 &r, const DirectX::XMFLOAT3 &u,
                                double tx, double ty, double density)
{
    auto direction = [&](double x, double y) {
        return DirectX::XMFLOAT3{float(f.x + x * r.x + y * u.x), float(f.y + x * r.y + y * u.y),
                                 float(f.z + x * r.z + y * u.z)};
    };
    double low = Pi / 2, high = -Pi / 2;
    auto elevation = [&](const DirectX::XMFLOAT3 &p) {
        const double a = std::atan2(double(p.y), std::hypot(double(p.x), double(p.z)));
        low = std::min(low, a);
        high = std::max(high, a);
    };
    std::vector<double> angles;
    for (double x : {-tx, tx})
        for (double y : {-ty, ty})
        {
            const auto p = direction(x, y);
            elevation(p);
            angles.push_back(std::atan2(double(p.z), double(p.x)));
        }
    auto edge = [&](DirectX::XMFLOAT3 a, DirectX::XMFLOAT3 b, double extent) {
        const double ab = Dot(a, b), denominator = b.y * ab - a.y * Dot(b, b);
        if (std::abs(denominator) > 1.e-14)
        {
            const double t = (a.y * ab - b.y * Dot(a, a)) / denominator;
            if (t >= -extent && t <= extent)
                elevation({float(a.x + t * b.x), float(a.y + t * b.y), float(a.z + t * b.z)});
        }
    };
    edge(direction(-tx, 0), u, ty);
    edge(direction(tx, 0), u, ty);
    edge(direction(0, -ty), r, tx);
    edge(direction(0, ty), r, tx);
    const double determinant = double(r.x) * u.z - double(r.z) * u.x;
    bool pole = false;
    if (std::abs(determinant) > 1.e-14)
    {
        const double x = (-double(f.x) * u.z + double(f.z) * u.x) / determinant;
        const double y = (-double(r.x) * f.z + double(r.z) * f.x) / determinant;
        if (std::abs(x) <= tx && std::abs(y) <= ty)
        {
            elevation(direction(x, y));
            pole = true;
        }
    }
    std::sort(angles.begin(), angles.end());
    double gap = 0;
    size_t first = 0;
    for (size_t i = 0; i < angles.size(); ++i)
    {
        const double next = i + 1 < angles.size() ? angles[i + 1] : angles[0] + 2 * Pi;
        if (next - angles[i] > gap)
        {
            gap = next - angles[i];
            first = (i + 1) % angles.size();
        }
    }
    const double margin = 2 / density;
    const bool full = pole || gap <= Pi || 2 * Pi - gap + 2 * margin >= 2 * Pi;
    return {float(full ? -Pi : angles[first] - margin), float(full ? 2 * Pi : 2 * Pi - gap + 2 * margin),
            float(std::max(-Pi / 2, low - margin)), float(std::min(Pi / 2, high + margin))};
}
} // namespace

void VS64::Renderer::InitializeTerrainColumns()
{
    if (columnCooperativePipeline)
        return;
    using namespace ezD3D12;
    columnRootSignature = std::make_unique<RootSignature>(
        graphicsContext, std::initializer_list<ConstantBufferBinding>{{0, ShaderStage::All}},
        std::initializer_list<TextureBinding>{{0, ShaderStage::All, 15},
                                              {16, ShaderStage::All, 15},
                                              {32, ShaderStage::All, 7},
                                              {40, ShaderStage::All, 7},
                                              {48, ShaderStage::All},
                                              {49, ShaderStage::All},
                                              {56, ShaderStage::All, 15},
                                              {72, ShaderStage::All, 15}},
        std::initializer_list<SamplerBinding>{{0, ShaderStage::All, SamplerFilter::Linear},
                                              {1, ShaderStage::All, SamplerFilter::Point},
                                              {2, ShaderStage::All, SamplerFilter::Linear, SamplerAddress::Wrap},
                                              {3, ShaderStage::All, SamplerFilter::Point, SamplerAddress::Wrap}},
        std::initializer_list<StorageBufferBinding>{{50, ShaderStage::All},
                                                    {0, ShaderStage::All, BufferAccess::ReadWrite},
                                                    {1, ShaderStage::All, BufferAccess::ReadWrite}});
    columnResolveRootSignature = std::make_unique<RootSignature>(
        graphicsContext, std::initializer_list<ConstantBufferBinding>{{0, ShaderStage::Pixel}},
        std::initializer_list<TextureBinding>{}, std::initializer_list<SamplerBinding>{},
        std::initializer_list<StorageBufferBinding>{{0, ShaderStage::Pixel}, {1, ShaderStage::Pixel}});
    PipelineDesc resolve;
    resolve.vertexShader = L"TerrainColumnResolveVS.cso";
    resolve.pixelShader = L"TerrainColumnResolve.cso";
    resolve.reverseDepth = true;
    columnResolvePipeline = std::make_unique<Pipeline>(graphicsContext, *columnResolveRootSignature, resolve);
    columnCooperativePipeline =
        std::make_unique<ComputePipeline>(graphicsContext, *columnRootSignature, L"TerrainColumnCooperativeCS.cso");
}

void VS64::Renderer::RenderTerrainColumns(FrameResources &frame, const Camera &camera)
{
    size_t targetIndex = 0;
    for (const auto *terrain : terrainDraws)
    {
        if (terrain->m_renderMode != TerrainRenderMode::CooperativeColumns)
            continue;
        InitializeTerrainColumns();
        const bool generated=bool(terrain->m_generator);
        GeneratedResources* generatedSource=nullptr;
        TerrainResources unused;
        TerrainResources* source=&unused;
        if (generated)
        {
            auto found=std::find_if(generatedResources.begin(),generatedResources.end(),[&](const GeneratedResources& r) {
                return r.source.lock()==terrain->m_lifetime;
            });
            if (found==generatedResources.end() || found->levels.empty()) continue;
            generatedSource=&*found;
        }
        else
        {
            auto found=std::find_if(terrainResources.begin(),terrainResources.end(),[&](const TerrainResources& r) {
                return r.source.lock()==terrain->m_lifetime;
            });
            if (found==terrainResources.end()) { terrainResources.emplace_back(); found=std::prev(terrainResources.end()); found->source=terrain->m_lifetime; }
            source=&*found; UploadTerrain(*source,*terrain);
        }
        auto& resource=*source;
        const auto space=GetTerrainSpace(*terrain,camera);
        const auto world = DirectX::XMLoadFloat4x4(&space.world);
        DirectX::XMVECTOR determinant;
        const auto inverse = DirectX::XMMatrixInverse(&determinant, world);
        if (!std::isfinite(DirectX::XMVectorGetX(determinant)) || DirectX::XMVectorGetX(determinant) == 0)
            continue;
        const auto s = terrain->transform.scale;
        const float minScale = std::min({std::abs(s.x), std::abs(s.y), std::abs(s.z)});
        const float maxScale = std::max({std::abs(s.x), std::abs(s.y), std::abs(s.z)});
        ColumnConstants c{};
        DirectX::XMStoreFloat4x4(&c.world, world);
        const auto wvp = world * DirectX::XMLoadFloat4x4(&viewProjection);
        DirectX::XMStoreFloat4x4(&c.wvp, wvp);
        DirectX::XMStoreFloat4x4(&c.inverseWVP, DirectX::XMMatrixInverse(nullptr, wvp));
        c.camera=space.localCamera;
        c.scale = generated ? 1.f : terrain->m_scale;
        c.origin=space.origin;
        if(!generated)
        {
            const double x=space.offsetX/terrain->m_scale,z=space.offsetZ/terrain->m_scale;
            c.generatedPadding[0]=std::bit_cast<UINT>(float(x-std::floor(x/terrain->m_width)*terrain->m_width));
            c.generatedPadding[1]=std::bit_cast<UINT>(float(z-std::floor(z/terrain->m_height)*terrain->m_height));
        }
        c.lod0 = terrain->m_lod0Radius;
        c.viewport = {graphicsContext.GetWidth(), graphicsContext.GetHeight()};
        DirectX::XMFLOAT4X4 projection;
        DirectX::XMStoreFloat4x4(&projection, camera.GetProjectionMatrix(float(c.viewport.x) / c.viewport.y));
        const double tx = 1 / std::abs(projection._11), ty = 1 / std::abs(projection._22);
        const double focal =
            .5 * std::max(c.viewport.x * std::abs(projection._11), c.viewport.y * std::abs(projection._22));
        const double density = focal * (1 + tx * tx + ty * ty) * maxScale / minScale;
        const auto rotation = DirectX::XMMatrixRotationRollPitchYaw(
            camera.transform.rotation.x, camera.transform.rotation.y, camera.transform.rotation.z);
        DirectX::XMFLOAT3 forward, right, up;
        DirectX::XMStoreFloat3(&right, DirectX::XMVector3TransformNormal(rotation.r[0], inverse));
        DirectX::XMStoreFloat3(&up, DirectX::XMVector3TransformNormal(rotation.r[1], inverse));
        DirectX::XMStoreFloat3(&forward, DirectX::XMVector3TransformNormal(rotation.r[2], inverse));
        c.angles = AngularBounds(forward, right, up, tx, ty, density);
        // Column width is independent of splat size. Vertical resolution and
        // fine radial sampling remain unchanged.
        const double width = std::max(1.0, std::ceil(c.angles.y * density / terrain->m_columnSize));
        const double height = std::max(1.0, std::ceil((c.angles.w - c.angles.z) * density));
        if (!std::isfinite(width * height) || width * height > 64.0 * 1024 * 1024)
            throw std::runtime_error("Column view exceeds the prototype's 64-million-pixel storage limit.");
        c.size = {UINT(width), UINT(height)};
        c.segmentHeight = c.size.y;
        c.segments = (c.size.y + c.segmentHeight - 1) / c.segmentHeight;
        const float originOffset = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(
            DirectX::XMLoadFloat3(&c.origin), DirectX::XMVectorZero())));
        const float worldViewRadius = camera.farPlane * float(std::sqrt(1 + tx * tx + ty * ty));
        c.limit = terrain->m_maxRenderDistance;
        c.radius = std::min(worldViewRadius, c.limit > 0 ? c.limit + originOffset : worldViewRadius) / minScale;
        c.start = std::max(1.e-5f, 1.e-4f * c.scale);
        c.detailScale = terrain->m_height_scale / 128.f;
        c.mapSize = generated ? DirectX::XMUINT2{1,1} : DirectX::XMUINT2{terrain->m_width, terrain->m_height};
        c.baseCount = generated ? UINT(generatedSource->levels.size()) : UINT(resource.base.size());
        c.detailCount = generated ? 1 : UINT(resource.detail.size());
        c.boundsCount = generated ? 0 : UINT(resource.base[0].bounds.levels.size());
        c.hasDetail = resource.hasDetail;
        c.tiled = generated || terrain->m_tiling;
        c.atlasColumns = generated ? 1 : resource.detail[0].columns;
        c.minHeight = generated ? generatedSource->minHeight : resource.minHeight;
        c.maxHeight = generated ? generatedSource->maxHeight : resource.maxHeight;
        c.detailPeak = resource.detailPeak;
        c.angularScale = float(density);
        c.worldScale = maxScale;
        c.lodOffset = originOffset + maxScale * std::max(std::abs(c.minHeight - c.camera.y),
                                                         std::abs(c.maxHeight - c.camera.y));
        UINT offset = 0;
        for (UINT i = 0; i < c.boundsCount; ++i)
        {
            c.boundOffsets[i] = offset;
            offset += UINT(resource.base[0].bounds.levels[i].ranges.size());
        }
        if (!generated && !resource.columnBounds)
        {
            std::vector<float> maxima;
            maxima.reserve(offset);
            for (const auto &level : resource.base[0].bounds.levels)
                for (auto range : level.ranges)
                    maxima.push_back(range.y);
            resource.columnBounds = std::make_unique<ezD3D12::GPUBuffer>(graphicsContext, maxima.size() * 4);
            graphicsContext.UploadBuffer(*resource.columnBounds, maxima.data(), maxima.size() * 4);
        }
        if (targetIndex == frame.columns.size())
            frame.columns.emplace_back();
        auto &target = frame.columns[targetIndex++];
        target.width = c.size.x;
        target.height = c.size.y;
        target.segments = c.segments;
        auto storage = [&](std::unique_ptr<ezD3D12::GPUBuffer> &buffer, size_t bytes) {
            if (!buffer || buffer->GetCapacity() < bytes)
                buffer = std::make_unique<ezD3D12::GPUBuffer>(
                    graphicsContext, std::max(bytes, buffer ? buffer->GetCapacity() * 2 : size_t(0)));
        };
        storage(target.pixels, size_t(c.size.x) * c.size.y * 16);
        storage(target.states, size_t(c.size.x) * c.segments * 16);
        if (!target.constants)
            target.constants = std::make_unique<ezD3D12::Buffer>(graphicsContext, 768, 256);
        std::array<const ezD3D12::Texture2D *, 15> heights, colors, water, clearance;
        std::array<const ezD3D12::Texture2D *, 7> details, detailColors;
        c.generated=generated ? (terrain->m_seaSurface?3u:1u) : 0;
        // One bit per angular row in the cooperative group's occupancy mask.
        if (generated && generatedSource->levels.front().region.layered && c.size.y<=32768)
            c.generated|=32;
        if (generated && generatedSource->levels.front().region.canopy)
        {
            c.generated|=64;
            bool tall=terrain->m_generator->getShaderSet()==TerrainShaderSet::ArchipelagoV2;
            if(tall) c.generated|=128;
            c.maxHeight+=tall?80.f:32.f;
        }
        if (generated && terrain->m_radius>0)
        {
            c.generated|=16;
            c.generatedPadding[1]=std::bit_cast<UINT>(terrain->m_radius);
        }
        c.seaLevel=generated ? terrain->m_generator->getDepthGenerator().seaLevel : 0;
        if (terrain==weatherSource && terrain->m_seaSurface)
        {
            c.generated|=8;
            c.generatedPadding[0]=std::bit_cast<UINT>(terrain->m_weatherTime);
        }
        for (size_t i = 0; i < 15; ++i)
        {
            if (generated)
            {
                const auto& tile=generatedSource->levels[std::min(i,generatedSource->levels.size()-1)];
                heights[i]=tile.height.get(); colors[i]=tile.color.get(); water[i]=tile.water.get(); clearance[i]=tile.length.get();
                const double spacing0=terrain->m_generator->getLOD0SampleSpacing();
                c.generatedLevels[i]={float(tile.region.originX*spacing0-tile.sampleSpacing-space.offsetX),
                    float(tile.region.originZ*spacing0-tile.sampleSpacing-space.offsetZ),tile.sampleSpacing,float(tile.height->GetWidth())};
            }
            else
            {
                heights[i] = resource.base[std::min(i, resource.base.size() - 1)].heightTexture.get();
                colors[i] = resource.base[std::min(i, resource.base.size() - 1)].colorTexture.get();
                clearance[i] = water[i] = heights[i]; // Unused for loaded maps; still bind a valid texture.
            }
        }
        for (size_t i = 0; i < 7; ++i)
        {
            details[i] = generated ? generatedZero.get() : resource.detail[std::min(i, resource.detail.size() - 1)].height.get();
            detailColors[i] = generated ? generatedColor.get() : resource.detail[std::min(i, resource.detail.size() - 1)].color.get();
        }
        target.constants->SetData(&c, sizeof(c));
        columnCooperativePipeline->Bind(graphicsContext);
        graphicsContext.BindConstantBuffer(0, *target.constants);
        graphicsContext.BindTextures(1, heights);
        graphicsContext.BindTextures(2, colors);
        graphicsContext.BindTextures(3, details);
        graphicsContext.BindTextures(4, detailColors);
        graphicsContext.BindTexture(5, generated ? *generatedSelection : *resource.selection);
        graphicsContext.BindTexture(6, generated ? *heights[0] : *resource.rawHeight);
        graphicsContext.BindTextures(7, water);
        graphicsContext.BindTextures(8, clearance);
        graphicsContext.BindStorageBuffer(9, generated ? *generatedBounds : *resource.columnBounds, ezD3D12::BufferAccess::ReadOnly);
        graphicsContext.BindStorageBuffer(10, *target.pixels, ezD3D12::BufferAccess::ReadWrite);
        graphicsContext.BindStorageBuffer(11, *target.states, ezD3D12::BufferAccess::ReadWrite);
        graphicsContext.Dispatch(c.size.x);
        columnResolvePipeline->Bind(graphicsContext);
        graphicsContext.BindConstantBuffer(0, *target.constants);
        graphicsContext.BindStorageBuffer(1, *target.pixels, ezD3D12::BufferAccess::ReadOnly);
        graphicsContext.BindStorageBuffer(2, *target.states, ezD3D12::BufferAccess::ReadOnly);
        graphicsContext.Draw(3);
        ++frame.terrainDrawCount;
    }
}
