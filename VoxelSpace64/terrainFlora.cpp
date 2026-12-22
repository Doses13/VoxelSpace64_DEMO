#include "pch.h"
#include "renderer.h"
#include "voxelTerrain.h"
#include "floraImpostors.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace VS64
{
    using namespace ezD3D12;
    namespace
    {
        // Larger grids extend reach without changing site spacing or seed.
        constexpr UINT Grid=512;
        // Cliff sites must survive through the 1,400–1,750 m crown blend.
        constexpr UINT CliffGrid=680;
        constexpr UINT FormDraws=FloraModels::FirstCard+FloraModels::CardCount;
        // Order follows the 12 scatter layers and source mesh IDs in FloraCS.
        constexpr UINT sides[]={Grid,384,Grid,320,192,CliffGrid,192,128,320,320,Grid,192};
        constexpr UINT owners[]={0,0,1,2,2,2,3,3,4,4,5,6,6,6,0,0,2,2,5,7,8,8,8,9,9,10,10,11,6,6,6,6,6,3};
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
            float weatherTime,eyeY;
            float projectionScale,detailScale;
            UINT flags;
            float cullScale;
            std::array<DirectX::XMUINT4,12> layers;
            std::array<UINT,56> drawBases;
            DirectX::XMFLOAT4 contact[11],motion,geography;
        };
        static_assert(sizeof(FloraConstants)==1024);
    }

    Renderer::FloraResources::FloraResources(GraphicsContext& g,bool v2)
    {
        using enum ShaderStage;
        using enum BufferAccess;
        scatterRoot=std::make_unique<RootSignature>(g,
            std::initializer_list<ConstantBufferBinding>{{0,All}},
            std::initializer_list<TextureBinding>{{0,All,15},{16,All,15}},
            std::initializer_list<SamplerBinding>{{0,All,SamplerFilter::Linear}},
            std::initializer_list<StorageBufferBinding>{{0,All,ReadWrite},{1,All,ReadWrite},{2,All,ReadWrite},{3,All,ReadWrite}});
        scatter=std::make_unique<ComputePipeline>(g,*scatterRoot,v2 ? L"ArchipelagoV2FloraCS.cso" : L"FloraCS.cso");
        drawRoot=std::make_unique<RootSignature>(g,
            std::initializer_list<ConstantBufferBinding>{{0,Vertex}},
            std::initializer_list<TextureBinding>{{0,Pixel},{2,Pixel}},
            std::initializer_list<SamplerBinding>{{0,Pixel,SamplerFilter::Point}},
            std::initializer_list<StorageBufferBinding>{{1,Vertex,ReadOnly},{3,Vertex,ReadOnly},{4,Vertex,ReadOnly}});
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
        std::array<uint32_t,FloraModels::FileWidth*FloraModels::Side> photos;
        if(!file.read(reinterpret_cast<char*>(photos.data()),sizeof(photos)) || file.peek()!=EOF)
            throw std::runtime_error("Expected foliage.rgba beside the executable. Rebuild VoxelSpace64.");
        std::array<uint32_t,FloraModels::Width*FloraModels::Side> pixels;
        FloraModels::ExpandAtlas(photos.data(),pixels.data());
        atlas=std::make_unique<Texture2D>(g,FloraModels::Width,FloraModels::Side,TextureFormat::RGBA8_UNorm);
        g.UploadTexture(*atlas,pixels.data(),sizeof(pixels));

        FloraModels::Builder mesh;
        using namespace FloraModels;
        const UINT forms=v2 ? 3 : 1;
        constexpr UINT draws=FormDraws;
        static_assert(draws==52 && 3*SheetWidth<=16384 && SheetHeight<=16384); // See Flora.hlsli.
        static_assert(FloraModels::SwissCheese==21 && FloraModels::Count==22);
        models.resize(forms*draws);
        stems.resize(models.size());
        Sheet sheet(SheetWidth*SheetHeight*forms);
        static_assert(std::size(owners)==FirstCard);
        UINT sites=0,refs=0;
        for(UINT i=0;i<layers.size();i++)
        {
            layers[i]={sides[i],sites,0,0};
            sites+=sides[i]*sides[i];
        }
        for(UINT draw=0;draw<models.size();++draw)
        {
            UINT i=draw%draws;
            mesh.form=draw/draws;
            // One plant record per candidate. Only a small (index, fade)
            // pair is repeated per draw during a transition.
            UINT source=i<FirstCard?i:CardSources[i-FirstCard];
            auto& layer=layers[owners[source]];
            // Pass each layer's first (source, card) pair to scatter.
            // FloraCS handles the extra Monstera and blue flower slots.
            if(i>=FirstCard && !layer.w)
            {
                layer.z=source;
                layer.w=i;
            }
            UINT side=layer.x;
            if(!mesh.form)
            {
                drawBases[i]=refs;
                // Each group of three world cells along a row uses every
                // form once. Include both partial groups at the boundaries.
                refs+=side*(v2 && i!=19 ? (side+2)/3+1 : side);
            }
            auto& args=models[draw];
            args.StartVertexLocation=UINT(mesh.vertices.size());
            mesh.model=i;
            switch(i)
            {
                case 0: case 1: mesh.Palm(i==1); break;
                case 2: mesh.Shrub(v2); break;
                case 3: case 4: mesh.Canopy(i==3,false,v2); break;
                case 5: mesh.Rosette(FloraModels::Fern,4.6f); break;
                case 6: mesh.Rosette(FloraModels::Fern,0); break;
                case 7: mesh.Rosette(FloraModels::Shield,0); break;
                case 8: case 9: mesh.Tuft(i==9); break;
                case 10: case 18: mesh.Thicket(i==18); break;
                case 11: mesh.Stones(0); break;
                case 28: case 29: mesh.Stones(i-27); break;
                case 30: mesh.SmallFern(); break;
                case 31: case 32: mesh.ShoreDebris(i==32); break;
                case 12: case 13: mesh.Groundcover(i==13); break;
                case 14: case 15: mesh.Palm(i==15,true); break;
                case 16: case 17: mesh.Canopy(i==16,true); break;
                case 19: mesh.Spray(); break;
                case 20: mesh.Banana(); break;
                case 21: mesh.Pineapple(); break;
                case 22: mesh.Mango(); break;
                case 23: case 24: mesh.JungleFern(i==24); break;
                case 25: case 26: mesh.Flowers(i==25); break;
                case 27: mesh.Creeper(); break;
                case 33: mesh.Monstera(); break;
                default:
                    const auto& original=models[mesh.form*draws+source];
                    BakeCard(mesh,i-FirstCard,original.StartVertexLocation,
                             original.VertexCountPerInstance,pixels.data(),sheet);
                    break;
            }
            for(auto& segment:mesh.stems)
                stems[draw].push_back({segment.a,segment.b,segment.radius});
            mesh.stems.clear();
            args.VertexCountPerInstance=UINT(mesh.vertices.size())-args.StartVertexLocation;
            for(size_t k=args.StartVertexLocation;k<mesh.vertices.size();++k)
                mesh.vertices[k].data.x=float(draw);
        }
        drawBases.back()=refs; // Per-form draw reference stride
        const size_t bytes=mesh.vertices.size()*sizeof(FloraModels::Vertex);
        vertices=std::make_unique<Buffer>(g,bytes);
        vertices->SetData(mesh.vertices.data(),bytes);
        size_t rigBytes=mesh.rigs.size()*sizeof(LeafRig);
        rigs=std::make_unique<GPUBuffer>(g,rigBytes);
        g.UploadBuffer(*rigs,mesh.rigs.data(),rigBytes);
        impostors=std::make_unique<Texture2D>(g,SheetWidth*forms,SheetHeight,TextureFormat::RGBA8_UNorm);
        g.UploadTexture(*impostors,sheet.data(),sheet.size()*sizeof(uint32_t));
        instances=std::make_unique<GPUBuffer>(g,sites*40);
        references=std::make_unique<GPUBuffer>(g,refs*forms*8);
        static_assert(sizeof(Contact)==36);
        nearby=std::make_unique<GPUBuffer>(g,sizeof(Contacts));
        readback=std::make_unique<ReadbackBuffer>(g,sizeof(Contacts));
        arguments=std::make_unique<GPUBuffer>(g,models.size()*sizeof(models[0]));
    }

    void Renderer::RenderFlora(FrameResources& frame,const Camera& camera)
    {
        constexpr size_t alignment=Buffer::ConstantAlignment;
        constexpr size_t stride=(sizeof(FloraConstants)+alignment-1)/alignment*alignment;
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
            c.weatherTime=terrain->m_weatherTime;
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
            const bool v2=generator.getShaderSet()==TerrainShaderSet::ArchipelagoV2;
            auto& population=v2 ? v2Flora : flora;
            const auto& land=generator.getDepthGenerator();
            c.geography={land.islandSpacing,land.minIslandRadius,land.maxIslandRadius,land.landCoverage};
            if(!population) population=std::make_unique<FloraResources>(g,v2);
            auto& f=*population;
            c.layers=f.layers;
            c.drawBases=f.drawBases;
            c.eyeY=space.localCamera.y;
            auto snap=[](double v) { return float(std::floor(v/16+.5)*16); };
            DirectX::XMFLOAT3 center{snap(space.absoluteOriginX),snap(c.origin.y),snap(space.absoluteOriginZ)};
            const bool bake=terrain==weatherSource && (f.shadowSource.lock()!=terrain->m_generator ||
                f.shadowRevision!=generator.getRevision() || f.shadowCenter.x!=center.x ||
                f.shadowCenter.y!=center.y || f.shadowCenter.z!=center.z ||
                f.shadowRadius!=c.lodRadius || f.shadowLimit!=c.limit || f.lightingKey!=lightingKey);
            c.flags=(terrain->m_floraReference?1u:0u) | (bake?2u:0u);
            c.detailScale=std::clamp(terrain->m_floraDetailScale,.25f,4.f);
            // Relative to 1080p at 45 degrees vertical FOV.
            c.projectionScale=(g.GetHeight()/1080.f)*std::tan(DirectX::XM_PI/8)/std::tan(camera.fov*.5f);
            const auto& m=c.wvp;
            c.cullScale=std::sqrt(m._11*m._11+m._21*m._21+m._31*m._31+
                                  m._12*m._12+m._22*m._22+m._32*m._32+
                                  m._14*m._14+m._24*m._24+m._34*m._34);
            auto& player=terrain->m_walker;
            const auto eye=camera.transform.GetWorldPosition();
            if(f.pending && f.readback->IsReady())
            {
                FloraResources::Contacts sites{};
                if(f.contactSource.lock()==terrain->m_lifetime && f.contactRevision==generator.getRevision() &&
                   f.readback->TryRead(std::as_writable_bytes(std::span(&sites,1))))
                {
                    player.origin=f.contactOrigin;
                    player.stems.clear();
                    player.shrubs.clear();
                    for(UINT j=0;j<std::min(sites.count,512u);++j)
                    {
                        const auto& s=sites.items[j];
                        if(s.model>=f.stems.size()) continue;
                        const auto species=s.model%FormDraws;
                        auto point=[&](DirectX::XMFLOAT3 p){
                            using namespace DirectX;
                            const auto r=s.rotation;
                            float x=r.x*p.x-r.y*p.z,z=r.y*p.x+r.x*p.z;
                            if(species==4)
                            {
                                float t=std::clamp((p.y-.4f)/6.f,0.f,1.f);
                                x+=t*t*1.29f*(s.tint-.5f);
                                z+=t*t*1.56f*(s.shade-1);
                            }
                            XMFLOAT3 result;
                            XMStoreFloat3(&result,XMVector3TransformNormal(XMLoadFloat3(&s.root)+
                                XMVectorSet(x,p.y,z,0)*s.scale,f.contactWorld));
                            return result;
                        };
                        if(species==2 || species==10 || species==21)
                        {
                            auto p=point({0,0,0});
                            float radius=species==10?1.6f:species==2?.68f:.46f;
                            player.shrubs.push_back({p.x,p.y,p.z,radius*s.scale});
                        }
                        for(auto& stem:f.stems[s.model])
                            player.stems.push_back({point(stem.a),point(stem.b),stem.radius*s.scale*std::abs(terrain->transform.scale.x)});
                    }
                }
                f.pending=false;
            }
            if(player.active)
            {
                using namespace DirectX;
                const auto inv=XMMatrixInverse(nullptr,world);
                for(unsigned j=0;j<=player.count;++j)
                {
                    auto d=(j?player.trail[j-1]:player.feet).Difference(eye);
                    auto p=XMVector3TransformNormal(XMVectorSet(float(d.x),float(d.y),float(d.z),0),inv);
                    XMStoreFloat4(&c.contact[j],p+XMLoadFloat3(&space.localCamera));
                    c.contact[j].w=player.height;
                }
                c.motion={float(player.count),player.elapsed,0,0};
                // A two-metre refresh leaves ten metres of overlap for
                // queued frames. No recurring transfers while stationary.
                auto shift=eye.Difference(player.origin);
                if(!f.pending && (f.contactSource.lock()!=terrain->m_lifetime ||
                    f.contactRevision!=generator.getRevision() || std::hypot(shift.x,shift.z)>2))
                {
                    c.flags|=4;
                    UINT zero=0;
                    g.UploadBuffer(*f.nearby,&zero,sizeof(zero));
                    f.contactOrigin=eye;
                    f.contactSource=terrain->m_lifetime;
                    f.contactRevision=generator.getRevision();
                    f.contactWorld=world;
                    f.pending=true;
                }
            }
            auto& cb=frame.floraConstants;
            if(!cb || cb->GetCapacity()<(terrainDraws.size()+1)*stride)
                cb=std::make_unique<Buffer>(g,(terrainDraws.size()+1)*stride,Buffer::ConstantAlignment);
            cb->SetData(&c,sizeof(c),offset);

            // The direct queue orders these shared UAVs across draws and frames.
            // Reset only the indirect commands, then compact entirely on the GPU.
            g.UploadBuffer(*f.arguments,f.models.data(),f.models.size()*sizeof(f.models[0]));
            f.scatter->Bind(g);
            g.BindConstantBuffer(0,*cb,offset);
            g.BindTextures(1,heights);
            g.BindTextures(2,water);
            g.BindStorageBuffer(3,*f.instances,BufferAccess::ReadWrite);
            g.BindStorageBuffer(4,*f.arguments,BufferAccess::ReadWrite);
            g.BindStorageBuffer(5,*f.references,BufferAccess::ReadWrite);
            g.BindStorageBuffer(6,*f.nearby,BufferAccess::ReadWrite);
            constexpr UINT groups=std::max(Grid,CliffGrid)/8;
            g.Dispatch(groups,groups,12);
            if(c.flags&4) g.CopyBufferToReadback(*f.readback,*f.nearby,sizeof(FloraResources::Contacts));

            auto draw=[&](const Pipeline& pipeline) {
                pipeline.Bind(g);
                g.BindConstantBuffer(0,*cb,offset);
                g.BindTexture(1,*f.atlas);
                g.BindTexture(2,*f.impostors);
                g.BindStorageBuffer(3,*f.instances,BufferAccess::ReadOnly);
                g.BindStorageBuffer(4,*f.references,BufferAccess::ReadOnly);
                g.BindStorageBuffer(5,*f.rigs,BufferAccess::ReadOnly);
                const auto size=sizeof(FloraModels::Vertex);
                g.BindVertexBuffer(*f.vertices,size,f.vertices->GetSize()/size);
                for(UINT i=0;i<f.models.size();++i)
                {
                    if((i%FormDraws==19 || i%FormDraws>=FloraModels::FirstCard) && &pipeline==f.shadowDraw.get()) continue;
                    g.DrawIndirect(*f.arguments,i*sizeof(D3D12_DRAW_ARGUMENTS));
                }
            };
            draw(*f.draw);
            offset+=stride;
            if (terrain!=weatherSource) continue;

            // A stable 144 m light-space tile. Rebase the projection every frame,
            // but only rasterize on cell crossings, light or plant changes.
            const float x=float(center.x-space.offsetX),y=center.y,z=float(center.z-space.offsetZ);
            // Orthographic light space stays well conditioned at the horizon.
            using namespace DirectX;
            const auto view=XMMatrixLookToLH(XMVectorSet(x,y,z,1),
                XMVectorNegate(XMLoadFloat3(&c.light)),XMVectorSet(0,1,0,0));
            XMStoreFloat4x4(&f.shadowMatrix,view*XMMatrixOrthographicLH(144,144,256,-256));
            if (!bake) continue;
            if (!f.shadow) f.shadow=std::make_unique<Texture2D>(g,2048,2048,TextureFormat::Depth32);
            c.contact[0].w=0; // Temporary bending never enters the cached shadow.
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
