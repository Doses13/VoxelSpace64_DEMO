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
using Microsoft::WRL::ComPtr;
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

int main(int argc, char **argv)
{
    try
    {
        const auto mode = VS64::TerrainRenderMode::CooperativeColumns;
        auto module = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = module;
        wc.lpszClassName = L"VS64ColumnCheck";
        RegisterClassW(&wc);
        RECT rect{0, 0, 320, 240};
        AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
        HWND hwnd = CreateWindowW(wc.lpszClassName, L"Column checks", WS_OVERLAPPEDWINDOW, 0, 0, rect.right - rect.left,
                                  rect.bottom - rect.top, nullptr, nullptr, module, nullptr);
        VS64::Renderer renderer;
        require(renderer.Initialize(hwnd), "renderer init");
        renderer.SetVSync(false);
        auto &g = renderer.graphicsContext;
        ComPtr<ID3D12InfoQueue> info;
        g.m_device.As(&info);
        require(info != nullptr, "debug layer required");
        info->ClearStoredMessages();
        VS64::Scene scene;
        VS64::Camera camera;
        camera.farPlane = 200;
        camera.transform.SetWorldPosition(15, 3, -4);
        camera.transform.rotation.x = .35f;
        auto &terrain = scene.Create<VS64::VoxelTerrain>();
        terrain.setSize(32, 32);
        terrain.m_heightmap.assign(1024, 0);
        terrain.m_colormap.assign(1024, 0xff00ff00);
        terrain.setRenderMode(mode);
        terrain.setSplatSize(16);
        terrain.setColumnSize(1);
        bool rejectedZero = false;
        try { terrain.setColumnSize(0); }
        catch (const std::invalid_argument &) { rejectedZero = true; }
        require(rejectedZero && terrain.getColumnSize() == 1, "zero column size must be rejected");
        terrain.setMaxRenderDistance(100);
        auto shot = [&]() {
            renderer.Render(scene, camera);
            return capture(g);
        };
        size_t center = (120 * 320 + 160) * 4;
        auto image = shot();
        if (argc > 2)
        {
            require(mode == VS64::TerrainRenderMode::CooperativeColumns, "Shader override requires cooperative mode");
            // The first completed frame initializes the roots and finishes all
            // uses of the pipeline being replaced by this diagnostic shader.
            renderer.columnCooperativePipeline = std::make_unique<ezD3D12::ComputePipeline>(
                g, *renderer.columnRootSignature, std::filesystem::path(argv[2]));
            if (argc > 3)
            {
                ezD3D12::PipelineDesc desc;
                desc.vertexShader = L"TerrainColumnResolveVS.cso";
                desc.pixelShader = std::filesystem::path(argv[3]);
                desc.reverseDepth = true;
                renderer.columnResolvePipeline =
                    std::make_unique<ezD3D12::Pipeline>(g, *renderer.columnResolveRootSignature, desc);
            }
            image = shot();
        }
        require(image[center + 1] == 255 && image[center] == 0, "flat column surface missing");
        const auto slot = (g.m_frameIndex + g.FramesInFlight - 1) % g.FramesInFlight;
        const UINT fullWidth = renderer.frames[slot].columns[0].width;
        const UINT fullHeight = renderer.frames[slot].columns[0].height;
        auto *sourceHeight = renderer.terrainResources[0].base[0].heightTexture.get();
        for (UINT8 pixels : {8, 16})
        {
            terrain.setColumnSize(pixels);
            require(terrain.getSplatSize() == 16 && terrain.getColumnSize() == pixels,
                    "terrain sizes are not independent");
            image = shot();
            const auto current = (g.m_frameIndex + g.FramesInFlight - 1) % g.FramesInFlight;
            const auto &target = renderer.frames[current].columns[0];
            require(target.width == (fullWidth + pixels - 1) / pixels, "column width ignored column size");
            require(target.height == fullHeight, "column width changed vertical resolution");
            require(image[center + 1] == 255 && image[center] == 0, "wide column surface missing");
            require(renderer.terrainResources[0].base[0].heightTexture.get() == sourceHeight,
                    "column width reuploaded source textures");
        }
        terrain.setColumnSize(1);
        auto &mesh = scene.Create<VS64::MeshObject>();
        mesh.mesh = std::make_shared<VS64::Mesh>();
        mesh.mesh->vertices = {{{-1, -1, 0}, {1, 0, 0}}, {{0, 1, 0}, {1, 0, 0}}, {{1, -1, 0}, {1, 0, 0}}};
        auto placeMesh = [&](float distance) {
            const auto rot = DirectX::XMMatrixRotationRollPitchYaw(.35f, 0, 0);
            mesh.transform.rotation.x = .35f;
            mesh.transform.chunk=camera.transform.chunk;
            DirectX::XMStoreFloat3(&mesh.transform.position,
                                   DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&camera.transform.position),
                                                        DirectX::XMVectorScale(rot.r[2], distance)));
        };
        placeMesh(5);
        image = shot();
        require(image[center] == 255 && image[center + 1] == 0, "mesh in front of columns hidden");
        placeMesh(15);
        image = shot();
        require(image[center + 1] == 255 && image[center] == 0, "mesh behind columns visible");
        // An inclined heightfield exercises segment depth reconstruction; a
        // flat green surface alone cannot catch incorrect gradient propagation.
        for (UINT z = 0; z < 32; ++z)
            for (UINT x = 0; x < 32; ++x)
                terrain.m_heightmap[z * 32 + x] = UINT8(z * 2);
        ++terrain.m_mapsRevision;
        terrain.setLOD0Radius(1000);
        camera.transform.SetWorldPosition(15, 20, 5);
        shot();
        const auto &plane = renderer.terrainResources[0].base[0].bounds.levels[0].ranges;
        const float slope = plane[16 * 32 + 15].x - plane[15 * 32 + 15].x;
        const float intercept = plane[15 * 32 + 15].x - 15 * slope;
        const float hit = (intercept + slope * 5 - 20) / (-std::sin(.35f) - slope * std::cos(.35f));
        for (UINT8 pixels : {1, 8, 16})
        {
            terrain.setColumnSize(pixels);
            placeMesh(hit - .25f);
            image = shot();
            require(image[center] == 255 && image[center + 1] == 0, "mesh in front of sloped columns hidden");
            placeMesh(hit + .25f);
            image = shot();
            require(image[center + 1] == 255 && image[center] == 0, "mesh behind sloped columns visible");
        }
        terrain.setColumnSize(1);
        terrain.m_heightmap.assign(1024, 0);
        ++terrain.m_mapsRevision;
        terrain.setLOD0Radius(4);
        mesh.active = false;
        camera.transform.SetWorldPosition(15, 3, 15);
        camera.transform.rotation = {DirectX::XM_PIDIV2, .3f, .4f};
        image = shot();
        size_t green = 0;
        for (size_t i = 0; i < image.size(); i += 4)
            green += image[i] == 0 && image[i + 1] == 255 && image[i + 2] == 0;
        std::cout << "downward green=" << green << "\n";
        require(green == 320 * 240, "pitch/roll column reprojection left holes");
        camera.transform.rotation = {-DirectX::XM_PIDIV2, .3f, .4f};
        image = shot();
        green = 0;
        for (size_t i = 0; i < image.size(); i += 4)
            green += image[i + 1] == 255;
        require(green == 0, "looking up rendered ground");
        camera.transform.SetWorldPosition(15, 3, -4);
        camera.transform.rotation = {.35f, .2f, .6f};
        image = shot();
        require(image[center + 1] == 255, "rolled column view missing");
        terrain.transform.scale.x = -1;
        terrain.transform.position.x = 31;
        image = shot();
        require(image[center + 1] == 255, "transformed column terrain missing");
        terrain.transform.scale = {-2, 1.5f, .5f};
        terrain.transform.position.x = 62;
        camera.transform.SetWorldPosition(30, 4.5f, -2);
        camera.transform.rotation = {.5f, 0, 0};
        image = shot();
        require(image[center + 1] == 255, "nonuniform column terrain missing");
        terrain.transform.scale = {1, 1, 1};
        terrain.transform.SetWorldPosition(0, 0, 0);
        terrain.setTiling(true);
        camera.transform.SetWorldPosition(-65, 3, -65);
        camera.transform.rotation = {DirectX::XM_PIDIV2, .3f, .4f};
        image = shot();
        for (size_t i = 0; i < image.size(); i += 4)
            require(image[i] == 0 && image[i + 1] == 255, "wrapped columns left holes");
        terrain.setMaxRenderDistance(2);
        image = shot();
        require(image[center + 1] != 255, "column distance cap ignored");
        terrain.setLODOrigin({-65, 0, -65});
        image = shot();
        require(image[center + 1] == 255, "separate LOD origin distance cap ignored");
        terrain.useCameraLODOrigin();
        terrain.setMaxRenderDistance(100);
        terrain.setRenderMode(VS64::TerrainRenderMode::Splats);
        shot();
        auto *resident = renderer.terrainResources[0].base[0].heightTexture.get();
        terrain.setRenderMode(mode);
        image = shot();
        require(image[center + 1] == 255, "mode switch failed");
        require(renderer.terrainResources[0].base[0].heightTexture.get() == resident,
                "mode switch reuploaded source textures");
        scene.GetObjects().clear();
        auto &real = scene.Create<VS64::VoxelTerrain>();
        require(real.loadMap("dfg3", "sandbox/assets/maps/df2"), "dfg3 load");
        real.setRenderMode(mode);
        real.setTiling(true);
        real.setMaxRenderDistance(2000);
        camera.transform.SetWorldPosition(512, 160, -120);
        camera.transform.rotation = {.25f, 0, 0};
        camera.farPlane = 2000;
        image = shot();
        size_t terrainPixels = 0;
        for (size_t i = 0; i < image.size(); i += 4)
            terrainPixels += image[i] != image[0] || image[i + 1] != image[1] || image[i + 2] != image[2];
        require(terrainPixels > 5000, "real terrain missing");
        for (int repeat = 0; repeat < 4; ++repeat)
            require(shot() == image, "static column frames changed across reused frame slots");
        std::cout << "real terrain pixels=" << terrainPixels << "\n";
        for (UINT64 i = 0; i < info->GetNumStoredMessagesAllowedByRetrievalFilter(); ++i)
        {
            SIZE_T bytes = 0;
            info->GetMessage(i, nullptr, &bytes);
            std::vector<char> storage(bytes);
            auto *m = reinterpret_cast<D3D12_MESSAGE *>(storage.data());
            info->GetMessage(i, m, &bytes);
            require(m->Severity > D3D12_MESSAGE_SEVERITY_ERROR, m->pDescription);
        }
        std::cout << "PASS: column coverage, mesh depth, pitch/roll, transforms, tiling, distance cap, mode switch, "
                     "real detail maps, zero D3D12 errors\n";
        DestroyWindow(hwnd);
        return 0;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
