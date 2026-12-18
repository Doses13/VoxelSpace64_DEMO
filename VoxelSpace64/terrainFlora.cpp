#include "pch.h"
#include "renderer.h"
#include "voxelTerrain.h"
#include "floraModels.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace VS64
{
    using namespace ezD3D12;
    namespace
    {
        constexpr UINT Grid=128; // Flora.hlsli, one candidate per cell per layer.
        struct FloraConstants
        {
            DirectX::XMFLOAT4X4 wvp;
            DirectX::XMFLOAT2 offset;
            float seaLevel;
            UINT seed;
            DirectX::XMFLOAT3 origin;
            float limit;
            UINT levelCount;
            float lodRadius;
            float windTime, lighting;
            DirectX::XMFLOAT4 levels[15];
            DirectX::XMFLOAT3 light;
            float planetRadius;
            DirectX::XMFLOAT2 cameraXZ;
            float padding[2];
        };
        static_assert(sizeof(FloraConstants)==384);
    }

    Renderer::FloraResources::FloraResources(GraphicsContext& g)
    {
        using enum ShaderStage;
        using enum BufferAccess;
        scatterRoot=std::make_unique<RootSignature>(g,
            std::initializer_list<ConstantBufferBinding>{{0,All}},
            std::initializer_list<TextureBinding>{{0,All,15},{16,All,15}},
            std::initializer_list<SamplerBinding>{},
            std::initializer_list<StorageBufferBinding>{{0,All,ReadWrite},{1,All,ReadWrite}});
        scatter=std::make_unique<ComputePipeline>(g,*scatterRoot,L"FloraCS.cso");
        drawRoot=std::make_unique<RootSignature>(g,
            std::initializer_list<ConstantBufferBinding>{{0,Vertex}},
            std::initializer_list<TextureBinding>{{0,Pixel}},
            std::initializer_list<SamplerBinding>{{0,Pixel,SamplerFilter::Point}},
            std::initializer_list<StorageBufferBinding>{{1,Vertex,ReadOnly}});
        PipelineDesc desc;
        desc.vertexShader=L"FloraVS.cso";
        desc.pixelShader=L"FloraPS.cso";
        desc.reverseDepth=true;
        desc.vertexLayout={{"POSITION",offsetof(FloraModels::Vertex,position),VertexFormat::Float3},
                           {"TEXCOORD",offsetof(FloraModels::Vertex,uv),VertexFormat::Float2},
                           {"COLOR",offsetof(FloraModels::Vertex,data),VertexFormat::Float3},
                           {"BEND",offsetof(FloraModels::Vertex,bend),VertexFormat::Float2}};
        draw=std::make_unique<Pipeline>(g,*drawRoot,desc);
        desc.depthOnly=true;
        desc.pixelShader=L"FloraShadowPS.cso";
        shadowDraw=std::make_unique<Pipeline>(g,*drawRoot,desc);
        wchar_t exe[32768];
        auto n=GetModuleFileNameW(nullptr,exe,32768);
        if(!n || n==32768) throw std::runtime_error("Cannot locate foliage atlas.");
        std::ifstream file(std::filesystem::path(exe).parent_path()/L"foliage.rgba",std::ios::binary);
        std::array<uint32_t,FloraModels::Width*FloraModels::Side> pixels;
        if(!file.read(reinterpret_cast<char*>(pixels.data()),sizeof(pixels)) || file.peek()!=EOF)
            throw std::runtime_error("Expected foliage.rgba beside the executable. Rebuild VoxelSpace64.");
        atlas=std::make_unique<Texture2D>(g,FloraModels::Width,FloraModels::Side,TextureFormat::RGBA8_UNorm);
        g.UploadTexture(*atlas,pixels.data(),sizeof(pixels));

        FloraModels::Builder mesh;
        for(UINT i=0;i<models.size();++i)
        {
            auto& args=models[i];
            args.StartVertexLocation=UINT(mesh.vertices.size());
            mesh.model=i;
            switch(i)
            {
                case 0: case 1: mesh.Palm(i==1); break;
                case 2: mesh.Shrub(); break;
                case 3: case 4: mesh.Canopy(i==3); break;
                case 5: mesh.Rosette(FloraModels::Fern,4.6f); break;
                case 6: mesh.Rosette(FloraModels::Fern,0); break;
                case 7: mesh.Rosette(FloraModels::Shield,0); break;
                case 8: case 9: mesh.Tuft(i==9); break;
            }
            args.VertexCountPerInstance=UINT(mesh.vertices.size())-args.StartVertexLocation;
        }
        const size_t bytes=mesh.vertices.size()*sizeof(FloraModels::Vertex);
        vertices=std::make_unique<Buffer>(g,bytes);
        vertices->SetData(mesh.vertices.data(),bytes);
        instances=std::make_unique<GPUBuffer>(g,models.size()*Grid*Grid*32);
        arguments=std::make_unique<GPUBuffer>(g,sizeof(models));
    }

    void Renderer::RenderFlora(FrameResources& frame,const Camera& camera)
    {
        constexpr size_t stride=2*Buffer::ConstantAlignment;
        auto& g=graphicsContext;
        size_t offset=0;
        for (const auto* terrain:terrainDraws)
        {
            if(!terrain->m_flora || !terrain->m_generator) continue;
            auto it=std::find_if(generatedResources.begin(),generatedResources.end(),
                [&](const GeneratedResources& r){return r.source.lock()==terrain->m_lifetime;});
            if(it==generatedResources.end() || it->levels.empty()) continue;
            const auto space=GetTerrainSpace(*terrain,camera);
            const auto world=DirectX::XMLoadFloat4x4(&space.world);
            const float det=DirectX::XMVectorGetX(DirectX::XMMatrixDeterminant(world));
            if(!std::isfinite(det) || det==0) continue;
            const auto& generator=*terrain->m_generator;
            FloraConstants c{};
            DirectX::XMStoreFloat4x4(&c.wvp,world*DirectX::XMLoadFloat4x4(&viewProjection));
            c.offset={float(space.offsetX),float(space.offsetZ)};
            c.seaLevel=generator.getDepthGenerator().seaLevel;
            c.seed=generator.getSeed();
            c.windTime=terrain->m_windTime;
            c.lighting=terrain==weatherSource ? 1.f : 0.f;
            c.light=terrain==weatherSource ? lightDirection : DirectX::XMFLOAT3{-.65f,.7f,-.33f};
            c.planetRadius=terrain->m_radius;
            c.cameraXZ={space.localCamera.x,space.localCamera.z};
            c.origin=space.localOrigin;
            c.limit=terrain->m_maxRenderDistance>0 ? terrain->m_maxRenderDistance : camera.farPlane;
            c.levelCount=UINT(it->levels.size());
            c.lodRadius=terrain->m_lod0Radius;
            std::array<const Texture2D*,15> heights,water;
            heights.fill(generatedZero.get());
            water.fill(generatedZero.get());
            const double unit=generator.getLOD0SampleSpacing();
            for(UINT i=0;i<c.levelCount;++i)
            {
                const auto& tile=it->levels[i];
                heights[i]=tile.height.get();
                water[i]=tile.water.get();
                c.levels[i]={float(tile.region.originX*unit-space.offsetX-tile.sampleSpacing),
                    float(tile.region.originZ*unit-space.offsetZ-tile.sampleSpacing),
                    tile.sampleSpacing,float(tile.height->GetWidth())};
            }
            if(!flora) flora=std::make_unique<FloraResources>(g);
            auto& f=*flora;
            auto& cb=frame.floraConstants;
            if(!cb || cb->GetCapacity()<(terrainDraws.size()+1)*stride)
                cb=std::make_unique<Buffer>(g,(terrainDraws.size()+1)*stride,Buffer::ConstantAlignment);
            cb->SetData(&c,sizeof(c),offset);

            // The direct queue orders these shared UAVs across draws and frames.
            // Reset only the indirect commands, then compact entirely on the GPU.
            g.UploadBuffer(*f.arguments,f.models.data(),sizeof(f.models));
            f.scatter->Bind(g);
            g.BindConstantBuffer(0,*cb,offset);
            g.BindTextures(1,heights);
            g.BindTextures(2,water);
            g.BindStorageBuffer(3,*f.instances,BufferAccess::ReadWrite);
            g.BindStorageBuffer(4,*f.arguments,BufferAccess::ReadWrite);
            g.Dispatch(Grid/8,Grid/8,5);

            auto draw=[&](const Pipeline& pipeline) {
                pipeline.Bind(g);
                g.BindConstantBuffer(0,*cb,offset);
                g.BindTexture(1,*f.atlas);
                g.BindStorageBuffer(2,*f.instances,BufferAccess::ReadOnly);
                const auto size=sizeof(FloraModels::Vertex);
                g.BindVertexBuffer(*f.vertices,size,f.vertices->GetSize()/size);
                for(UINT i=0;i<f.models.size();++i)
                    g.DrawIndirect(*f.arguments,i*sizeof(D3D12_DRAW_ARGUMENTS));
            };
            draw(*f.draw);
            offset+=stride;
            if (terrain!=weatherSource) continue;

            // A stable 144 m light-space tile. Rebase the projection every frame,
            // but only rasterize on cell crossings, light or plant changes.
            auto snap=[](double v) { return float(std::floor(v/16+.5)*16); };
            DirectX::XMFLOAT3 center{snap(space.absoluteOriginX),snap(c.origin.y),snap(space.absoluteOriginZ)};
            const float x=float(center.x-space.offsetX),y=center.y,z=float(center.z-space.offsetZ);
            // Orthographic light space stays well conditioned at the horizon.
            using namespace DirectX;
            const auto view=XMMatrixLookToLH(XMVectorSet(x,y,z,1),
                XMVectorNegate(XMLoadFloat3(&c.light)),XMVectorSet(0,1,0,0));
            XMStoreFloat4x4(&f.shadowMatrix,view*XMMatrixOrthographicLH(144,144,256,-256));
            if (f.shadowSource.lock()==terrain->m_generator && f.shadowRevision==generator.getRevision() &&
                f.shadowCenter.x==center.x && f.shadowCenter.y==center.y && f.shadowCenter.z==center.z &&
                f.shadowRadius==c.lodRadius && f.shadowLimit==c.limit && f.lightingKey==lightingKey) continue;
            if (!f.shadow) f.shadow=std::make_unique<Texture2D>(g,2048,2048,TextureFormat::Depth32);
            c.wvp=f.shadowMatrix;
            c.planetRadius=0; // Shadow lookup uses undisplaced local coordinates.
            c.windTime=0; // The cached silhouette always uses the same pose.
            cb->SetData(&c,sizeof(c),offset);
            g.BeginDepthPass(*f.shadow);
            draw(*f.shadowDraw);
            g.EndDepthPass(*f.shadow);
            offset+=stride;
            f.shadowSource=terrain->m_generator;
            f.shadowCenter=center;
            f.shadowRevision=generator.getRevision();
            f.shadowRadius=c.lodRadius;
            f.shadowLimit=c.limit;
            f.lightingKey=lightingKey;
            ++f.shadowUpdates;
        }
    }
}
