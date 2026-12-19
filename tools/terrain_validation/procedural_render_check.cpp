// Run from the repository root, using a Debug build for D3D12 validation.
#define NOMINMAX
#include <DirectXMath.h>
#include <Windows.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <map>
#include <memory>
#include <unordered_set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>
#include <wrl/client.h>
#define private public
#include "VoxelSpace64/renderer.h"
#include "VoxelSpace64/scene.h"
#include "VoxelSpace64/voxelTerrain.h"
#undef private
#include "sandbox/archipelago.h"
#include "sandbox/windowMode.h"
using Microsoft::WRL::ComPtr;
struct SplatConstants
{
    DirectX::XMFLOAT4X4 wvp,world;
    DirectX::XMFLOAT3 origin; float inner;
    DirectX::XMFLOAT2 viewport; float splat,outer;
    DirectX::XMFLOAT2 gridOrigin; float step,horizontalScale;
    DirectX::XMUINT2 mapSize,gridSize,baseMapSize; float baseStep; UINT tileSize;
    UINT columns,detailEnabled; float detailHeightScale; UINT tiled;
    UINT blockWidth,packedColumns,fullWidth,blockPadding;
    DirectX::XMFLOAT2 sourceOrigin; float sourceSpacing; UINT flags;
};
static_assert(sizeof(SplatConstants)==256);
void require(bool yes, const char *message)
{
    if (!yes)
        throw std::runtime_error(message);
}
std::vector<unsigned char> capture(ezD3D12::GraphicsContext &g)
{
    auto *texture = g.m_renderTargets[g.m_backBufferIndex].Get();
    auto desc = texture->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    UINT64 bytes;
    g.m_device->GetCopyableFootprints(&desc, 0, 1, 0, &fp, nullptr, nullptr, &bytes);
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    heap.CreationNodeMask = heap.VisibleNodeMask = 1;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = bytes;
    rd.Height = rd.DepthOrArraySize = rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> result;
    require(SUCCEEDED(g.m_device->CreateCommittedResource(
                &heap, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&result))),
            "readback create");
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    require(SUCCEEDED(g.m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))),
            "allocator");
    require(SUCCEEDED(g.m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
                                                    IID_PPV_ARGS(&cmd))),
            "command list");
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {texture, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, D3D12_RESOURCE_STATE_PRESENT,
                    D3D12_RESOURCE_STATE_COPY_SOURCE};
    cmd->ResourceBarrier(1, &b);
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = texture;
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = result.Get();
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint = fp;
    cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
    cmd->ResourceBarrier(1, &b);
    require(SUCCEEDED(cmd->Close()), "close");
    ID3D12CommandList *lists[] = {cmd.Get()};
    g.m_commandQueue->ExecuteCommandLists(1, lists);
    auto v = ++g.m_fenceValue;
    require(SUCCEEDED(g.m_commandQueue->Signal(g.m_fence.Get(), v)) &&
                SUCCEEDED(g.m_fence->SetEventOnCompletion(v, g.m_fenceEvent)) &&
                WaitForSingleObject(g.m_fenceEvent, 30000) == WAIT_OBJECT_0,
            "GPU wait");
    void *mapped;
    require(SUCCEEDED(result->Map(0, nullptr, &mapped)), "readback map");
    std::vector<unsigned char> pixels(size_t(g.m_width) * g.m_height * 4);
    for (UINT row = 0; row < g.m_height; ++row)
        memcpy(pixels.data() + size_t(row) * g.m_width * 4,
               (char *)mapped + fp.Offset + size_t(row) * fp.Footprint.RowPitch, size_t(g.m_width) * 4);
    result->Unmap(0, nullptr);
    return pixels;
}

int main(int argc,char** argv)
{
    try
    {
        auto module=GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.lpfnWndProc=DefWindowProcW; wc.hInstance=module; wc.lpszClassName=L"VS64ProceduralRenderCheck";
        RegisterClassW(&wc);
        const UINT width=argc>8?std::stoul(argv[8]):640,height=argc>9?std::stoul(argv[9]):480;
        RECT rect{0,0,LONG(width),LONG(height)}; AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
        HWND hwnd=CreateWindowW(wc.lpszClassName,L"Procedural render check",WS_OVERLAPPEDWINDOW,
            0,0,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,module,nullptr);
        ComPtr<ID3D12Debug> debug;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) debug->EnableDebugLayer();
        VS64::Renderer renderer;
        require(renderer.Initialize(hwnd),"renderer init");
        renderer.SetVSync(false);
        auto& g=renderer.graphicsContext;
        ComPtr<ID3D12InfoQueue> info; g.m_device.As(&info);
        require(info!=nullptr,"D3D12 debug layer required");
        info->ClearStoredMessages();
        VS64::Scene scene;
        auto& terrain=scene.Create<VS64::VoxelTerrain>();
        terrain.setSize(8,8);
        terrain.m_heightmap.assign(64,0);
        terrain.m_colormap.assign(64,0xff0000ff); // Red fallback map.
        const float renderDistance=argc>2?std::stof(argv[2]):1500.f;
        terrain.setTiling(true); terrain.setMaxRenderDistance(renderDistance);
        terrain.setSplatSize(16); terrain.setColumnSize(8);
        auto generator=std::make_shared<VS64::TerrainGenerator>(12345);
        terrain.setGenerator(generator);
        terrain.setSeaSurface(true);
        VS64::Camera camera;
        camera.transform.SetWorldPosition(2950,100,650); camera.transform.rotation={.08f,1.21f,0};
        if(argc>=8)
        {
            camera.transform.SetWorldPosition(std::stof(argv[3]),std::stof(argv[4]),std::stof(argv[5]));
            camera.transform.rotation={std::stof(argv[6]),std::stof(argv[7]),0};
        }
        const float startingYaw=camera.transform.rotation.y;
        camera.farPlane=std::max(2000.f,renderDistance);
        auto shot=[&]() { renderer.Render(scene,camera); return capture(g); };
        auto checkChunkTranslation=[&](VS64::Scene& target) {
            renderer.Render(target,camera); const auto before=capture(g);
            const auto originalChunk=camera.getCurrentChunk();
            constexpr int64_t shift=1000000000000000LL;
            auto translate=[&](int64_t amount) {
                camera.transform.chunk.x+=amount; camera.transform.chunk.z-=amount;
                for(auto& object:target.GetObjects())
                {
                    object->transform.chunk.x+=amount; object->transform.chunk.z-=amount;
                    if(auto* t=dynamic_cast<VS64::VoxelTerrain*>(object.get());t && t->m_hasLODOrigin)
                    {t->m_lodOriginChunk.x+=amount; t->m_lodOriginChunk.z-=amount;}
                }
            };
            translate(shift); renderer.Render(target,camera);
            require(capture(g)==before,"chunk translation changed terrain/mesh rendering");
            require(camera.getCurrentChunk().x==originalChunk.x+shift,"object chunk query lost a large address");
            translate(-shift);
        };
        auto counts=[](const std::vector<unsigned char>& image,int r,int green,int blue) {
            size_t n=0;
            for (size_t i=0;i<image.size();i+=4)
                n+=image[i]==r && image[i+1]==green && image[i+2]==blue;
            return n;
        };
        require(terrain.getRenderMode()==VS64::TerrainRenderMode::CooperativeColumns,"unexpected terrain defaults");
        shot();
        require(!renderer.terrainPipeline && renderer.frames[(g.m_frameIndex+1)%2].terrainDrawCount==1,
            "column startup initialized splats");
        terrain.setRenderMode(VS64::TerrainRenderMode::Splats);
        auto splats=shot();
        require(!renderer.generatedResources.empty(),"generator was not selected");
        require(renderer.terrainResources.empty(),"loaded maps were uploaded despite generator priority");
        require(counts(splats,255,0,0)==0,"fallback map rendered instead of generator");
        require(renderer.frames[(g.m_frameIndex+1)%2].terrainDrawCount>0,"no generated splat draws");
        require(shot()==splats,"static generated splats changed between frames");
        auto* fine=renderer.generatedResources[0].levels[0].height.get();
        auto* coarse=renderer.generatedResources[0].levels.back().height.get();
        camera.transform.rotation.y+=.1f; shot();
        require(renderer.generatedResources[0].levels[0].height.get()==fine,"rotation regenerated terrain");
        camera.transform.rotation.y=startingYaw;
        terrain.setRenderMode(VS64::TerrainRenderMode::CooperativeColumns);
        auto columns=shot();
        require(renderer.generatedResources[0].levels[0].height.get()==fine,"mode switch regenerated terrain");
        require(shot()==columns,"static generated columns changed between frames");
        checkChunkTranslation(scene);
        terrain.setRenderMode(VS64::TerrainRenderMode::Splats); checkChunkTranslation(scene);
        terrain.setRenderMode(VS64::TerrainRenderMode::CooperativeColumns);
        terrain.setSeaSurface(false);
        require(shot()!=columns,"sea surface toggle did not change the rendered surface");
        require(renderer.generatedResources[0].levels[0].height.get()==fine,"sea toggle regenerated raw height textures");
        terrain.setSeaSurface(true);
        require(shot()==columns,"restoring sea surface changed cached terrain");
        camera.transform.position.x+=.1f; shot();
        require(renderer.generatedResources[0].levels[0].height.get()==fine,"sub-boundary motion regenerated terrain");
        camera.transform.position.x+=4; shot();
        require(renderer.generatedResources[0].levels[0].height.get()!=fine,"movement did not recenter fine terrain");
        require(renderer.generatedResources[0].levels.back().height.get()==coarse,"small movement regenerated coarse terrain");
        generator->setSeed(98765);
        auto newSeed=shot();
        require(renderer.generatedResources[0].revision==generator->getRevision(),"live seed change did not invalidate cached terrain");
        auto palette=generator->getColorGenerator();
        palette.seabed=palette.sand=palette.grass=palette.rock=palette.snow=palette.dirt=palette.shallow=palette.cliff={0,1,1,1}; palette.variation=0;
        palette.reliefShading=0; generator->setDetailLayers({});
        generator->setColorGenerator(palette);
        require(counts(shot(),0,255,255)>5000,"generated columns missing terrain/palette update");
        terrain.setRenderMode(VS64::TerrainRenderMode::Splats);
        require(counts(shot(),0,255,255)>5000,"generated splats missing terrain/palette update");
        // Generated-only terrain works without CPU images, including signed
        // coordinates, a separate LOD origin, and nonuniform negative scaling.
        VS64::Scene generatedOnly;
        auto& only=generatedOnly.Create<VS64::VoxelTerrain>();
        only.setGenerator(generator); only.setMaxRenderDistance(500); only.setLOD0Radius(4);
        only.transform.scale={-1,1,.75f}; only.setLODOrigin({-30,20,-40});
        camera.transform.SetWorldPosition(-30,20,-40); camera.transform.rotation.x=.45f;
        for (auto mode:{VS64::TerrainRenderMode::Splats,VS64::TerrainRenderMode::CooperativeColumns})
        {
            only.setRenderMode(mode); renderer.Render(generatedOnly,camera);
            require(counts(capture(g),0,255,255)>5000,"generated-only transformed terrain failed");
        }
        // Make an almost-flat generated surface and check shared mesh depth on
        // each path, in front of and behind the terrain at the center ray.
        auto flat=generator->getDepthGenerator();
        flat.seaLevel=5; flat.seaFloorDepth=30;
        flat.islandHeight=flat.hills=flat.detailHeight=0;
        generator->setDepthGenerator(flat);
        only.transform.scale={1,1,1}; only.useCameraLODOrigin(); only.setSeaSurface(true);
        camera.transform.SetWorldPosition(15,8,-4); camera.transform.rotation={.35f,0,0};
        auto& mesh=generatedOnly.Create<VS64::MeshObject>();
        mesh.mesh=std::make_shared<VS64::Mesh>();
        mesh.mesh->vertices={{{-1,-1,0},{1,0,0}},{{0,1,0},{1,0,0}},{{1,-1,0},{1,0,0}}};
        const size_t center=(size_t(height/2)*width+width/2)*4;
        for (auto mode:{VS64::TerrainRenderMode::Splats,VS64::TerrainRenderMode::CooperativeColumns})
        {
            only.setRenderMode(mode);
            for (float distance:{4.f,12.f})
            {
                const auto rotation=DirectX::XMMatrixRotationRollPitchYaw(.35f,0,0);
                mesh.transform.rotation.x=.35f;
                mesh.transform.chunk=camera.transform.chunk;
                DirectX::XMStoreFloat3(&mesh.transform.position,DirectX::XMVectorAdd(
                    DirectX::XMLoadFloat3(&camera.transform.position),DirectX::XMVectorScale(rotation.r[2],distance)));
                renderer.Render(generatedOnly,camera); auto image=capture(g);
                checkChunkTranslation(generatedOnly);
                require(distance==4 ? image[center]==255 && image[center+1]==0
                    : image[center]==0 && image[center+1]==255 && image[center+2]==255,
                    "generated terrain/mesh depth ordering failed");
            }
        }
        auto checkSplatDensity=[&](bool generated) {
            const auto& frame=renderer.frames[(g.m_frameIndex+1)%2];
            const auto& buffer=generated?frame.generatedConstants:frame.terrainConstants;
            require(buffer!=nullptr && frame.terrainDrawCount>0,"no splat density fixture draws");
            bool limited=false;
            for(UINT i=0;i<frame.terrainDrawCount;++i)
            {
                SplatConstants c;
                std::memcpy(&c,static_cast<const char*>(buffer->m_mappedData)+i*256,sizeof(c));
                float source=generated?c.sourceSpacing:c.detailEnabled && c.tileSize>1?1.f/c.tileSize:
                    c.tiled?std::max(float(c.mapSize.x)/c.baseMapSize.x,float(c.mapSize.y)/c.baseMapSize.y):c.baseStep;
                require(c.step+1.e-8f>=source*.5f,"more than four splats per source texel");
                require(bool(c.flags&1)==generated,"source-limit flag changed source selection");
                limited|=(c.flags&4)!=0;
            }
            require(limited,"fixture did not exercise source-limited sampling");
        };
        // Looking straight down from 30 cm forces sub-texel requests. Growing
        // the capped footprints must still cover the ground without pinholes.
        mesh.transform.SetWorldPosition(0,-1000,0);
        only.setRenderMode(VS64::TerrainRenderMode::Splats); only.setSplatSize(16);
        camera.transform.SetWorldPosition(15,5.3f,-4); camera.transform.rotation={DirectX::XM_PIDIV2,0,0};
        renderer.Render(generatedOnly,camera);
        checkSplatDensity(true);
        require(counts(capture(g),0,255,255)>size_t(width)*height*.98,"capped generated splats left holes");
        for(auto mode:{VS64::TerrainRenderMode::Splats,VS64::TerrainRenderMode::CooperativeColumns})
        {
            only.setRenderMode(mode);
            camera.transform.SetWorldPosition(1023.99,5.3,-.01);
            for(int side=0;side<2;++side)
            {
                if(side) {camera.transform.position.x+=.02f; camera.transform.position.z+=.02f;}
                renderer.Render(generatedOnly,camera);
                require(counts(capture(g),0,255,255)>size_t(width)*height*.98,"terrain coverage failed across a chunk edge");
                require(camera.getCurrentChunk()==(side?VS64::ChunkCoordinate{1,0}:VS64::ChunkCoordinate{0,-1}),"camera chunk crossing was not automatic");
            }
        }
        terrain.setGenerator(nullptr);
        terrain.setRenderMode(VS64::TerrainRenderMode::Splats);
        camera.transform.SetWorldPosition(2,.3f,2);
        require(counts(shot(),255,0,0)>size_t(width)*height*.98,"capped loaded splats left holes");
        checkSplatDensity(false);
        // A selected detail tile must use its own texel density, not the much
        // coarser base map's density limit.
        terrain.m_detailSelection.assign(64,0); terrain.m_detailHeightmap.assign(4096,0);
        terrain.m_detailColormap.assign(4096,0xff00ff00);
        terrain.m_detailWidth=terrain.m_detailHeight=64; ++terrain.m_detailRevision;
        camera.transform.position.y=.12f; camera.nearPlane=.01f; terrain.setSplatSize(1);
        require(counts(shot(),0,255,0)>size_t(width)*height*.98,"capped detail splats left holes");
        checkSplatDensity(false);
        terrain.m_detailSelection.clear(); terrain.m_detailHeightmap.clear(); terrain.m_detailColormap.clear();
        terrain.m_detailWidth=terrain.m_detailHeight=0; ++terrain.m_detailRevision;
        terrain.setSplatSize(16); camera.nearPlane=.1f;
        camera.transform.SetWorldPosition(512,160,-120); camera.transform.rotation={.25f,0,0};
        for (auto mode:{VS64::TerrainRenderMode::Splats,VS64::TerrainRenderMode::CooperativeColumns})
        {
            terrain.setRenderMode(mode);
            require(counts(shot(),255,0,0)>5000,"clearing generator did not restore loaded map");
            checkChunkTranslation(scene);
        }
        require(terrain.m_heightmap.size()==64 && terrain.m_colormap.size()==64,"generator overwrote loaded CPU maps");
        require(renderer.generatedResources.empty(),"inactive generator cache retained");
        if (argc>1)
        {
            std::filesystem::path folder(argv[1]); std::filesystem::create_directories(folder);
            std::ofstream(folder/"splats.rgba",std::ios::binary).write(reinterpret_cast<const char*>(splats.data()),splats.size());
            std::ofstream(folder/"columns.rgba",std::ios::binary).write(reinterpret_cast<const char*>(columns.data()),columns.size());
        }
        // Actual large-island preset, including elevated lake surfaces, through
        // both renderers. The legacy fixtures above keep their compact settings.
        VS64::Scene largeScene; auto& largeTerrain=largeScene.Create<VS64::VoxelTerrain>();
        auto largeGenerator=std::make_shared<VS64::TerrainGenerator>(12345);
        auto largeDepth=largeGenerator->getDepthGenerator();
        largeDepth.landCoverage=.1f; largeDepth.islandSpacing=65536; largeDepth.chainLength=48000;
        largeDepth.minIslandRadius=120; largeDepth.maxIslandRadius=10000; largeDepth.islandHeight=2400;
        largeDepth.heightSizePower=.75f; largeDepth.erosionScale=900;
        largeGenerator->setDepthGenerator(largeDepth);
        auto largeColor=largeGenerator->getColorGenerator(); largeColor.snowHeight=3000;
        largeGenerator->setColorGenerator(largeColor);
        largeTerrain.setGenerator(largeGenerator); largeTerrain.setSeaSurface(true);
        largeTerrain.setLOD0Radius(4); largeTerrain.setMaxRenderDistance(20000);
        largeTerrain.setSplatSize(16); largeTerrain.setColumnSize(8);
        camera.farPlane=20000; camera.nearPlane=.1f;
        for(auto mode:{VS64::TerrainRenderMode::Splats,VS64::TerrainRenderMode::CooperativeColumns})
        {
            largeTerrain.setRenderMode(mode);
            const std::string name=mode==VS64::TerrainRenderMode::Splats?"large-splats":"large-columns";
            for(int view=0;view<2;++view)
            {
                if(view) camera.transform.SetWorldPosition(-42432,320,20400); else camera.transform.SetWorldPosition(-48000,1400,16000);
                camera.transform.rotation=view?DirectX::XMFLOAT3{.12f,0,0}:DirectX::XMFLOAT3{.16f,.86f,0};
                largeTerrain.setSeaSurface(true); renderer.Render(largeScene,camera); auto wet=capture(g);
                require(counts(wet,255,0,0)==0,"loaded fallback leaked into large scene");
                renderer.Render(largeScene,camera); require(capture(g)==wet,"large terrain/water not movement stable");
                if(view)
                {
                    largeTerrain.setSeaSurface(false); renderer.Render(largeScene,camera);
                    require(capture(g)!=wet,"elevated lake did not use its local water level");
                }
                if(argc>1) std::ofstream(std::filesystem::path(argv[1])/(name+(view?"-lake.rgba":".rgba")),std::ios::binary)
                    .write(reinterpret_cast<const char*>(wet.data()),wet.size());
            }
        }
        // One shore bookmark, two render paths, no manual set dressing.
        ConfigureArchipelago(largeTerrain);
        largeTerrain.setLOD0Radius(8);
        largeTerrain.setMaxRenderDistance(100000);
        camera.farPlane=100000;
        ViewPalmStrand(camera);
        for(auto mode:{VS64::TerrainRenderMode::Splats,VS64::TerrainRenderMode::CooperativeColumns})
        {
            largeTerrain.setRenderMode(mode);
            largeTerrain.setFlora(false);
            renderer.Render(largeScene,camera);
            const auto bare=capture(g);
            largeTerrain.setFlora(true);
            renderer.Render(largeScene,camera);
            const auto planted=capture(g);
            require(renderer.flora && renderer.flora->shadow && renderer.flora->shadowUpdates,"missing plant shadow map");
            const auto bakes=renderer.flora->shadowUpdates;
            size_t changed=0,blooms=0;
            for(size_t p=0;p<bare.size();p+=4)
            {
                if(!std::memcmp(&planted[p],&bare[p],3)) continue;
                ++changed;
                if(planted[p]>200 && planted[p+1]<150 && planted[p+2]<75) ++blooms;
            }
            require(changed>size_t(width)*height/10 && blooms>20,"missing palm strand or orange blooms");
            largeTerrain.setWindTime(1.7f);
            renderer.Render(largeScene,camera);
            require(capture(g)!=planted,"wind did not move the planted view");
            largeTerrain.setWindTime(0);
            renderer.Render(largeScene,camera);
            require(capture(g)==planted,"wind did not reproduce the same phase");
            largeTerrain.setWeatherTime(9.f);
            renderer.Render(largeScene,camera);
            require(capture(g)!=planted,"weather did not advance at fixed wind time");
            largeTerrain.setWeatherTime(0);
            renderer.Render(largeScene,camera);
            require(capture(g)==planted,"weather did not reproduce the same phase");
            require(renderer.flora->shadowUpdates==bakes,"stationary weather or wind rebaked the shadows");
            checkChunkTranslation(largeScene);
            if(argc>1)
            {
                auto name=mode==VS64::TerrainRenderMode::Splats?"flora-splats.rgba":"flora-columns.rgba";
                std::ofstream(std::filesystem::path(argv[1])/name,std::ios::binary)
                    .write(reinterpret_cast<const char*>(planted.data()),planted.size());
            }
        }
        // A view across the water. Verify actual wave motion below the horizon
        // and check shadow invalidation independently of the plant animation.
        camera.transform.SetWorldPosition(-48183,2,14676);
        camera.transform.rotation={-.025f,.74f,0};
        const auto bakes=renderer.flora->shadowUpdates;
        for(auto mode:{VS64::TerrainRenderMode::Splats,VS64::TerrainRenderMode::CooperativeColumns})
        {
            largeTerrain.setRenderMode(mode);
            renderer.Render(largeScene,camera);
            auto calm=capture(g);
            largeTerrain.setWeatherTime(1.4f);
            renderer.Render(largeScene,camera);
            auto moving=capture(g);
            size_t changed=0;
            for(size_t p=size_t(height*3/4)*width*4;p<moving.size();p+=4)
                changed+=std::memcmp(&moving[p],&calm[p],3)!=0;
            require(changed>size_t(width)*height/40,"water remained still");
            largeTerrain.setWeatherTime(0);
            largeTerrain.setAtmosphere(false);
            renderer.Render(largeScene,camera);
            require(capture(g)!=calm,"atmosphere toggle had no effect");
            largeTerrain.setAtmosphere(true);
            renderer.Render(largeScene,camera);
            require(capture(g)==calm,"atmosphere toggle changed replay");
        }
        require(renderer.flora->shadowUpdates==bakes+1,"shadow cache did not follow the camera cell");
        auto study=[&](){renderer.Render(largeScene,camera); return capture(g);};
        largeTerrain.setTimeOfDay(-.5f);
        require(largeTerrain.getTimeOfDay()==23.5f,"clock did not wrap backwards");
        for(auto mode:{VS64::TerrainRenderMode::Splats,VS64::TerrainRenderMode::CooperativeColumns})
        {
            largeTerrain.setRenderMode(mode);
            ViewSunset(camera);
            largeTerrain.setTimeOfDay(12);
            const auto noon=study();
            const auto count=renderer.flora->shadowUpdates;
            const auto revision=largeTerrain.getGenerator()->getRevision();
            largeTerrain.setTimeOfDay(17.78f);
            auto evening=study();
            require(evening!=noon && renderer.flora->shadowUpdates==count+1,"sun did not relight shadows");
            require(renderer.flora->lightingKey==renderer.atmosphere->lightingKey,"cloud and plant light out of sync");
            require(study()==evening && renderer.flora->shadowUpdates==count+1,"paused sun changed the scene");
            largeTerrain.setTimeOfDay(24);
            auto night=study();
            require(night!=evening && night!=noon,"no night phase");
            largeTerrain.setTimeOfDay(36);
            require(study()==noon && revision==largeTerrain.getGenerator()->getRevision(),"solar replay changed terrain");
            camera.transform.SetWorldPosition(-52050,1140,13000);
            camera.transform.rotation={.173f,.77f,0};
            const auto sphere=study();
            largeTerrain.setPlanetRadius(0);
            require(study()!=sphere,"curvature had no effect on projection");
            largeTerrain.setPlanetRadius(VS64::VoxelTerrain::EarthRadius);
            require(study()==sphere,"curvature changed streamed maps");
        }
        ViewSunset(camera);
        largeTerrain.setTimeOfDay(17.78f);
        const auto reference332=study();
        require(reference332==study(),"ordered dither drifted at rest");
        for(const auto& tile:renderer.generatedResources.front().levels)
            require(tile.color->GetFormat()==ezD3D12::TextureFormat::RGBA8_UNorm &&
                tile.alternateColor->GetFormat()==ezD3D12::TextureFormat::RGBA8_UNorm,
                "streaming terrain lost RGB888 precision");
        std::unordered_set<uint32_t> colors;
        for(size_t k=0;k<reference332.size();k+=4)
        {
            const auto* pixel=&reference332[k];
            require(pixel[3]==255,"temporary material code leaked into final output");
            for(UINT c=0;c<3;c++)
            {
                UINT s=c==2?3:7,level=(pixel[c]*s+127)/255;
                require(pixel[c]==(level*255+s/2)/s,"incorrect RGB bit allocation");
            }
            colors.insert(pixel[0]|(pixel[1]<<8)|(pixel[2]<<16));
        }
        require(colors.size()>4 && colors.size()<=256,"unexpected 8-bit color count");
        const auto& lookout=IslandViews[1]; // Plunge pool
        camera.transform.SetWorldPosition(lookout.x,lookout.y,lookout.z);
        camera.transform.rotation={lookout.pitch,lookout.yaw,0};
        largeTerrain.setTimeOfDay(9.f);
        const auto waterfall=study();
        require(waterfall==study(),"waterfall view drifted at rest");
        auto waterfallBakes=renderer.flora->shadowUpdates;
        largeTerrain.setWeatherTime(.43f);
        require(waterfall!=study(),"waterfall did not animate");
        largeTerrain.setWeatherTime(0);
        require(waterfall==study() && renderer.flora->shadowUpdates==waterfallBakes,
            "waterfall replay or cached shadow mismatch");
        checkChunkTranslation(largeScene);
        camera.transform.SetWorldPosition(lookout.x+51,lookout.y+115,lookout.z-70);
        require(waterfall!=study(),"waterfall flyover did not move");
        camera.transform.SetWorldPosition(lookout.x,lookout.y,lookout.z);
        require(waterfall==study(),"waterfall coverage changed after streaming");
        // Look back at the forest beyond the old 438 m cutoff. F9 changes
        // representation without moving the sites or rebaking the local sun.
        camera.transform.SetWorldPosition(-42130,360,27375);
        camera.transform.rotation={.21f,2.36f,0};
        const auto distant=study();
        const auto forestBakes=renderer.flora->shadowUpdates;
        largeTerrain.setFloraReference(true);
        const auto sourceTrees=study();
        require(distant!=sourceTrees,"full-distance reference did not bypass baked views");
        largeTerrain.setFloraDetailScale(.5f);
        require(study()==sourceTrees,"LOD scale changed the full mesh reference");
        largeTerrain.setFloraReference(false);
        largeTerrain.setFloraDetailScale(1.f);
        require(study()==distant && renderer.flora->shadowUpdates==forestBakes,
                "switching foliage representation changed the site or shadow cache");
        checkChunkTranslation(largeScene);
        // A walking contact bends nearby foliage and asynchronously
        // returns stems from the original plant sites, even behind us.
        camera.transform.SetWorldPosition(-49182,84.18,16276.5);
        camera.transform.rotation={-.03f,1.58f,0};
        const auto untouched=study();
        auto& walker=largeTerrain.m_walker;
        walker.feet=camera.transform.GetWorldPosition();
        walker.feet.local.y-=1.72f;
        walker.height=1.72f;
        walker.active=true;
        bool moved=false;
        for(int j=0;j<12;++j)
        {
            walker.feet.local.x+=.35f;
            if(study()!=untouched) moved=true;
        }
        require(!walker.stems.empty(),"no nearby GPU trunk records");
        require(moved,"player contact did not bend leaves");
        walker.active=false;
        require(study()==untouched,"foliage remained displaced in flight");
        // Look into a morning shaft through the mango grove. The centre
        // should retain the leaves behind the mist even under direct sun.
        largeTerrain.setTimeOfDay(8.34f);
        camera.transform.SetWorldPosition(-49176,85,16279);
        camera.transform.rotation={-.2f,.76f,0};
        const auto shafts=study();
        size_t white=0;
        for(UINT y=height/3;y<2*height/3;++y)
        for(UINT x=width/4;x<3*width/4;++x)
        {
            const auto* p=&shafts[4*(size_t(y)*width+x)];
            white+=p[0]>220 && p[1]>220 && p[2]>220;
        }
        require(white<size_t(width)*height/120,"light shafts washed out the mango grove");
        // The same two-colour clearing at about 290 m (baked views) and
        // 650 m (terrain coverage alone). The crop excludes sky and sea.
        largeTerrain.setTimeOfDay(15.5f);
        auto checkFlowers=[&](const auto& image,UINT divisor)
        {
            size_t pink=0,blue=0;
            for(UINT y=3*height/8;y<5*height/8;++y)
            for(UINT x=3*width/8;x<5*width/8;++x)
            {
                const auto* p=&image[4*(size_t(y)*width+x)];
                pink+=p[0]>p[1]+50 && p[2]>p[1]+20;
                blue+=p[2]>p[1]+40 && p[2]>p[0]+50;
            }
            const size_t minimum=size_t(width)*height/16/divisor;
            require(pink>minimum && blue>minimum,"lost flower colony or petal pigment at distance");
        };
        const auto& glade=IslandViews[3];
        camera.transform.SetWorldPosition(glade.x,glade.y,glade.z);
        camera.transform.rotation={glade.pitch,glade.yaw,0};
        const auto flowers=study();
        checkFlowers(flowers,200);
        largeTerrain.setFloraReference(true);
        checkFlowers(study(),200);
        largeTerrain.setFloraReference(false);
        camera.transform.SetWorldPosition(-48291,322,16331);
        checkFlowers(study(),5000);
        camera.transform.SetWorldPosition(glade.x,glade.y,glade.z);
        require(study()==flowers,"flowering hillside moved after streaming");
        // Back away from the same mountain through the old 1.35 km cutoff,
        // the crown blend, and beyond the last live thicket. Average over
        // the centre of the cliff so RGB332 dithering cancels out.
        largeTerrain.setTimeOfDay(9.5f);
        camera.transform.rotation={.03f,0,0};
        for(int z : {19000,18700,18400,18100,17800})
        {
            camera.transform.SetWorldPosition(-44350,800,z);
            const auto cliff=study();
            int64_t green=0, samples=0;
            for(UINT y=3*height/8;y<5*height/8;++y)
            for(UINT x=3*width/8;x<5*width/8;++x)
            {
                const auto* p=&cliff[4*(size_t(y)*width+x)];
                green+=2*p[1]-p[0]-p[2];
                ++samples;
            }
            require(green>20*samples,"cliff cover disappeared during pullback");
        }
        ViewSunset(camera);
        largeTerrain.setTimeOfDay(17.78f);
        // Run the sandbox's actual F11 transition on this hidden window.
        Fullscreen window;
        MONITORINFO monitor{sizeof(MONITORINFO)};
        GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&monitor);
        window.Toggle(hwnd);
        renderer.Render(largeScene,camera);
        require(window.active && g.GetWidth()==UINT(monitor.rcMonitor.right-monitor.rcMonitor.left) &&
                g.GetHeight()==UINT(monitor.rcMonitor.bottom-monitor.rcMonitor.top),"borderless target size");
        window.Toggle(hwnd);
        require(study()==reference332 && !window.active && g.GetWidth()==width && g.GetHeight()==height,"window restore failed");
        for (UINT64 i=0;i<info->GetNumStoredMessages();++i)
        {
            SIZE_T size=0; info->GetMessage(i,nullptr,&size);
            std::vector<char> data(size); auto* message=reinterpret_cast<D3D12_MESSAGE*>(data.data());
            info->GetMessage(i,message,&size);
            if (message->Severity<=D3D12_MESSAGE_SEVERITY_ERROR)
            { std::cerr<<message->pDescription<<'\n'; throw std::runtime_error("D3D12 validation error"); }
        }
        std::cout<<"PASS: splats/columns, chunk crossings and translations, transforms, mesh depth, flora, contact bending, stem readback, flower colonies, distant foliage reference and replay, shadows, wind, waves, solar replay, curvature, RGB888 terrain, RGB332 dithering, fullscreen restore, zero GPU errors\n";
        DestroyWindow(hwnd); return 0;
    }
    catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}

