#include "pch.h"
#include "renderer.h"
#include "scene.h"
#include "voxelTerrain.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

void VS64::Renderer::PrepareGeneratedTerrain(const Camera& camera)
{
    std::erase_if(generatedResources, [&](const GeneratedResources& r) {
        const auto source = r.source.lock();
        return !source || std::none_of(terrainDraws.begin(),terrainDraws.end(),[&](const VoxelTerrain* t) {
            return t->m_generator && t->m_lifetime == source;
        });
    });
    generatedResources.reserve(generatedResources.size()+terrainDraws.size());
    for (const auto* terrain : terrainDraws)
    {
        if (!terrain->m_generator) continue;
        const auto space=GetTerrainSpace(*terrain,camera);
        const auto world = DirectX::XMLoadFloat4x4(&space.world);
        DirectX::XMVECTOR determinant;
        const auto inverse = DirectX::XMMatrixInverse(&determinant,world);
        const float det = DirectX::XMVectorGetX(determinant);
        if (!std::isfinite(det) || det == 0) continue;
        const auto s = terrain->transform.scale;
        const float minScale = std::min({std::abs(s.x),std::abs(s.y),std::abs(s.z)});
        const auto origin=space.origin;
        const auto localOrigin=space.localOrigin;
        if (!std::isfinite(localOrigin.x) || !std::isfinite(localOrigin.z)) continue;
        DirectX::XMFLOAT4X4 projection;
        DirectX::XMStoreFloat4x4(&projection,camera.GetProjectionMatrix(float(graphicsContext.GetWidth())/graphicsContext.GetHeight()));
        const double tx=1/std::abs(projection._11), ty=1/std::abs(projection._22);
        const double offset=DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(
            DirectX::XMLoadFloat3(&origin),DirectX::XMVectorZero())));
        const double radius=std::min(terrain->m_maxRenderDistance>0?double(terrain->m_maxRenderDistance):INFINITY,
            camera.farPlane*std::sqrt(1+tx*tx+ty*ty)+offset);
        if (!std::isfinite(radius) || radius<=0) throw std::invalid_argument("Generated terrain needs a finite view radius.");
        const UINT count=UINT(std::max(0.0,std::ceil(std::log2(std::max(radius/double(terrain->m_lod0Radius),1.0)))))+1;
        if (count>15) throw std::out_of_range("Generated terrain currently supports 15 resident LODs; increase LOD 0 radius or reduce render distance.");
        const auto& generator=*terrain->m_generator;
        const double spacing0=generator.getLOD0SampleSpacing();
        const double half=std::ceil(terrain->m_lod0Radius/(minScale*spacing0))+68;
        const double samples=std::ceil((2*half)/16)*16;
        if (!std::isfinite(samples) || samples>4094) throw std::out_of_range("Generated LOD coverage exceeds 4094 samples per region; reduce LOD 0 radius or sample density.");
        const UINT side=UINT(samples);
        if (!generationPipeline)
            generationPipeline=std::make_unique<TerrainGenerationPipeline>(graphicsContext);
        if (!generatedZero)
        {
            auto zero=[&](ezD3D12::TextureFormat format,const void* bytes,size_t size) {
                auto texture=std::make_unique<ezD3D12::Texture2D>(graphicsContext,1,1,format);
                graphicsContext.UploadTexture(*texture,bytes,size); return texture;
            };
            const uint32_t black=0;
            generatedZero=zero(ezD3D12::TextureFormat::R32_Float,&black,4);
            generatedColor=zero(ezD3D12::TextureFormat::RGBA8_UNorm,&black,4);
            generatedSelection=zero(ezD3D12::TextureFormat::R8_UInt,&black,1);
            generatedBounds=std::make_unique<ezD3D12::GPUBuffer>(graphicsContext,4);
            graphicsContext.UploadBuffer(*generatedBounds,&black,4);
        }
        auto found=std::find_if(generatedResources.begin(),generatedResources.end(),[&](const GeneratedResources& r) {
            return r.source.lock()==terrain->m_lifetime;
        });
        if (found==generatedResources.end()) { generatedResources.emplace_back(); found=std::prev(generatedResources.end()); found->source=terrain->m_lifetime; }
        auto& resources=*found;
        const bool changed=resources.generator.lock()!=terrain->m_generator || resources.revision!=generator.getRevision();
        const auto bounds=generator.getHeightBounds();
        resources.minHeight=bounds.x; resources.maxHeight=bounds.y;
        if (terrain->m_seaSurface)
        {
            resources.minHeight=std::max(resources.minHeight,generator.getDepthGenerator().seaLevel);
            resources.maxHeight=std::max(resources.maxHeight,generator.getDepthGenerator().seaLevel);
            if (terrain==weatherSource) { resources.minHeight-=.2f; resources.maxHeight+=.2f; }
        }
        if(terrain->m_radius>0)
        {
            const double reach=(radius+offset)/minScale, planet=terrain->m_radius;
            resources.minHeight-=float(reach*reach/(planet+std::sqrt(std::max(0.,planet*planet-reach*reach))));
        }
        if (!std::isfinite(resources.minHeight) || !std::isfinite(resources.maxHeight))
            throw std::invalid_argument("Generated height bounds must be finite.");
        resources.levels.resize(count);
        for (UINT lod=0;lod<count;++lod)
        {
            const int64_t step=int64_t(1)<<lod;
            const double spacing=std::ldexp(spacing0,lod);
            // Leave >=64 samples of slack around each sphere. A cached level
            // moves only after crossing a 64-sample boundary, not every frame.
            auto first=[&](double value) {
                const double sample=(std::floor(value/spacing/64)*64-side/2)*step;
                if (!std::isfinite(sample) || sample<INT32_MIN+step || sample>INT32_MAX-int64_t(side)*step)
                    throw std::out_of_range("Generated terrain exceeds signed world-sample coordinates.");
                return int32_t(sample);
            };
            TerrainGenerationRegion region{first(space.absoluteOriginX),first(space.absoluteOriginZ),side,side,lod};
            const auto& relief=generator.getDepthGenerator();
            region.layered=(relief.coastalShelves || relief.pillarKarst) &&
                terrain->m_renderMode==TerrainRenderMode::CooperativeColumns && terrain->m_seaSurface;
            region.canopy=terrain->m_flora && generator.getColorGenerator().tropicalBiomes &&
                terrain->m_renderMode==TerrainRenderMode::CooperativeColumns && !region.layered;
            auto& tile=resources.levels[lod];
            if (changed || !tile.height || tile.region.layered!=region.layered ||
                tile.region.canopy!=region.canopy || tile.region.originX!=region.originX || tile.region.originZ!=region.originZ ||
                tile.region.width!=side || tile.sampleSpacing!=float(spacing))
                generationPipeline->Update(generator,tile,region,changed);
        }
        resources.generator=terrain->m_generator;
        resources.revision=generator.getRevision();
    }
}
