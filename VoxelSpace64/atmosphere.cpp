#include "pch.h"
#include "renderer.h"
#include "voxelTerrain.h"
#include "scene.h"
#include <algorithm>
#include <cmath>

namespace VS64
{
    using namespace ezD3D12;
    using namespace DirectX;
    namespace
    {
        constexpr UINT side=256, rows=side+2, layers=40; // Clouds.hlsli
        struct SkyConstants
        {
            XMFLOAT4X4 clipFromDelta, deltaFromClip, shadow;
            XMFLOAT3 eye;
            float time;
            XMFLOAT2 offset, viewport;
            float sea, shadowEnabled, lodRadius;
            UINT count;
            XMFLOAT3 lodOrigin;
            float distanceLimit;
            XMFLOAT4 levels[15];
            XMFLOAT3 sun;
            float radius;
            XMFLOAT3 light;
            UINT lighting;
            float cloudBase;
            float padding[3];
        };
        static_assert(sizeof(SkyConstants)==544);
    }

    Renderer::AtmosphereResources::AtmosphereResources(GraphicsContext& g)
    {
        using enum ShaderStage;
        using enum BufferAccess;
        // Retain density so that relighting never rebuilds the cloud shapes.
        cloudRoot=std::make_unique<RootSignature>(g,
            std::initializer_list<ConstantBufferBinding>{},std::initializer_list<TextureBinding>{},
            std::initializer_list<SamplerBinding>{},std::initializer_list<StorageBufferBinding>{{0,All,ReadWrite}});
        lightRoot=std::make_unique<RootSignature>(g,
            std::initializer_list<ConstantBufferBinding>{{0,All}},std::initializer_list<TextureBinding>{},
            std::initializer_list<SamplerBinding>{},std::initializer_list<StorageBufferBinding>{{0,All,ReadOnly},{0,All,ReadWrite}});
        cloud=std::make_unique<ComputePipeline>(g,*cloudRoot,L"CloudDensityCS.cso");
        light=std::make_unique<ComputePipeline>(g,*lightRoot,L"CloudLightCS.cso");
        density=std::make_unique<GPUBuffer>(g,side*rows*layers*4);
        litClouds=std::make_unique<GPUBuffer>(g,side*rows*(layers+1)*4);
        clouds=std::make_unique<Texture2D>(g,side,rows*(layers+1),TextureFormat::RGBA8_UNorm);
        cloud->Bind(g);
        g.BindStorageBuffer(0,*density,ReadWrite);
        g.Dispatch(side/8,(rows+7)/8,layers);
        compositeRoot=std::make_unique<RootSignature>(g,
            std::initializer_list<ConstantBufferBinding>{{0,Pixel}},
            std::initializer_list<TextureBinding>{{0,Pixel},{1,Pixel},{2,Pixel},{3,Pixel},{4,Pixel,15},{19,Pixel,15},{34,Pixel,15},{49,Pixel}},
            std::initializer_list<SamplerBinding>{{0,Pixel,SamplerFilter::Linear,SamplerAddress::Wrap},
                {1,Pixel,SamplerFilter::Linear}});
        PipelineDesc desc;
        desc.vertexShader=L"TerrainColumnResolveVS.cso";
        desc.pixelShader=L"AtmospherePS.cso";
        desc.disableDepth=true;
        composite=std::make_unique<Pipeline>(g,*compositeRoot,desc);
    }

    void Renderer::RenderAtmosphere(FrameResources& frame,const Camera& camera)
    {
        auto& g=graphicsContext;
        const auto& t=*displaySource;
        auto it=std::find_if(generatedResources.begin(),generatedResources.end(),
            [&](const GeneratedResources& r){return r.source.lock()==t.m_lifetime;});
        if(it==generatedResources.end() || it->levels.empty()) return;
        const auto space=GetTerrainSpace(t,camera);
        auto world=XMLoadFloat4x4(&space.world);
        world.r[3]=XMVectorSet(0,0,0,1);
        auto vp=world*XMLoadFloat4x4(&viewProjection);
        XMVECTOR det;
        auto inv=XMMatrixInverse(&det,vp);
        if(!std::isfinite(XMVectorGetX(det)) || XMVectorGetX(det)==0) return;

        if(!atmosphere) atmosphere=std::make_unique<AtmosphereResources>(g);
        auto& a=*atmosphere;
        if (!a.color || a.color->GetWidth()!=g.GetWidth() || a.color->GetHeight()!=g.GetHeight())
        {
            a.color=std::make_unique<Texture2D>(g,g.GetWidth(),g.GetHeight(),TextureFormat::RGBA8_UNorm);
            a.depth=std::make_unique<Texture2D>(g,g.GetWidth(),g.GetHeight(),TextureFormat::R32_Float);
        }
        SkyConstants c{};
        c.sun=t.getSunDirection();
        c.radius=t.m_radius;
        c.lighting=t.m_atmosphere;
        c.light=lightDirection;
        XMStoreFloat4x4(&c.clipFromDelta,vp);
        XMStoreFloat4x4(&c.deltaFromClip,inv);
        c.eye=space.localCamera;
        c.time=t.m_weatherTime;
        c.offset={float(space.offsetX),float(space.offsetZ)};
        c.viewport={float(g.GetWidth()),float(g.GetHeight())};
        c.sea=t.m_generator->getDepthGenerator().seaLevel;
        c.cloudBase=t.m_generator->getShaderSet()==TerrainShaderSet::ArchipelagoV2 ? 3550.f : 2700.f;
        c.lodRadius=t.m_lod0Radius;
        c.lodOrigin=space.localOrigin;
        c.distanceLimit=t.m_maxRenderDistance>0 ? t.m_maxRenderDistance : camera.farPlane;
        c.count=UINT(it->levels.size());
        const auto& population=t.m_generator->getShaderSet()==TerrainShaderSet::ArchipelagoV2 ? v2Flora : flora;
        if (t.m_flora && population && population->shadow && population->shadowSource.lock()==t.m_generator)
        {
            c.shadowEnabled=1;
            c.shadow=population->shadowMatrix;
        }
        std::array<const Texture2D*,15> heights,clearances,stages;
        stages.fill(generatedZero.get());
        clearances.fill(generatedZero.get());
        heights.fill(generatedZero.get());
        const double unit=t.m_generator->getLOD0SampleSpacing();
        for(UINT i=0;i<c.count;++i)
        {
            const auto& tile=it->levels[i];
            heights[i]=tile.height.get();
            stages[i]=tile.water.get();
            if(tile.region.layered) clearances[i]=tile.length.get();
            c.levels[i]={float(tile.region.originX*unit-space.offsetX-tile.sampleSpacing),
                float(tile.region.originZ*unit-space.offsetZ-tile.sampleSpacing),
                tile.sampleSpacing,float(tile.height->GetWidth())};
        }
        auto& cb=frame.atmosphereConstants;
        if(!cb) cb=std::make_unique<Buffer>(g,1024,Buffer::ConstantAlignment);
        cb->SetData(&c,sizeof(c));
        if (c.lighting && a.lightingKey!=lightingKey)
        {
            cb->SetData(&c.light,sizeof(c.light),768);
            a.light->Bind(g);
            g.BindConstantBuffer(0,*cb,768);
            g.BindStorageBuffer(1,*a.density,BufferAccess::ReadOnly);
            g.BindStorageBuffer(2,*a.litClouds,BufferAccess::ReadWrite);
            g.Dispatch(side/8,(rows+7)/8,layers+1);
            g.CopyBufferToTexture(*a.clouds,*a.litClouds,side*4);
            a.lightingKey=lightingKey;
        }
        g.CopyFrame(*a.color,*a.depth);
        a.composite->Bind(g);
        g.BindConstantBuffer(0,*cb);
        g.BindTexture(1,*a.color);
        g.BindTexture(2,*a.depth);
        g.BindTexture(3,c.lighting ? *a.clouds : *generatedColor);
        g.BindTexture(4,c.shadowEnabled ? *population->shadow : *generatedZero);
        g.BindTextures(5,heights);
        g.BindTextures(6,clearances);
        g.BindTextures(7,stages);
        const auto& mistTile=it->levels[std::min(5u,c.count-1)];
        g.BindTexture(8,mistTile.region.canopy ? *mistTile.color : *generatedColor);
        g.Draw(3);
    }
}
