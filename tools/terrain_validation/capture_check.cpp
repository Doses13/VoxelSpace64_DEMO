// Run from the repository root: capture_check output_directory [baseline_directory]. Captures are 640x480 RGBA8.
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

void save(const char *path, const std::vector<unsigned char> &pixels)
{
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char *>(pixels.data()), pixels.size());
}
int main(int argc, char **argv)
{
    try
    {
        require(argc > 1, "output directory required");
        std::filesystem::create_directories(argv[1]);
        ComPtr<ID3D12Debug> debug;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug))))
            debug->EnableDebugLayer();
        auto module = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = module;
        wc.lpszClassName = L"VS64CullingCheck";
        RegisterClassW(&wc);
        RECT rect{0, 0, 640, 480};
        AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
        HWND hwnd = CreateWindowW(wc.lpszClassName, L"Terrain validation", WS_OVERLAPPEDWINDOW, 0, 0,
                                  rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, module, nullptr);
        VS64::Renderer r;
        require(r.Initialize(hwnd), "init");
        r.SetVSync(false);
        auto &g = r.graphicsContext;
        VS64::Scene scene;
        VS64::Camera camera;
        camera.farPlane = 2000;
        auto &t = scene.Create<VS64::VoxelTerrain>();
        t.setRenderMode(VS64::TerrainRenderMode::Splats);
        t.setSize(1024, 1024);
        const std::string p = "sandbox/assets/maps/df2/dfd2/";
        require(t.setHeightmapFromPNG(p + "height.png") && t.setColormapFromPNG(p + "color.png") &&
                    t.setDetailSelectionFromPNG(p + "detail_selection.png") &&
                    t.setDetailHeightmapFromPNG(p + "detail_height_atlas.png") &&
                    t.setDetailColormapFromPNG(p + "detail_color_atlas.png") &&
                    t.setDetailAlphamapFromPNG(p + "detail_alpha_atlas.png"),
                "maps");
        unsigned index = 0;
        auto shot = [&]() {
            r.Render(scene, camera);
            auto px = capture(g);
            std::string path = std::string(argv[1]) + "/" + std::to_string(index++) + ".rgba";
            if (argc > 2)
            {
                std::ifstream f(std::string(argv[2]) + "/" + std::to_string(index - 1) + ".rgba", std::ios::binary);
                std::vector<unsigned char> old(px.size());
                f.read((char *)old.data(), old.size());
                require(f.good(), "baseline capture missing");
                size_t changed = 0;
                for (size_t j = 0; j < px.size(); j += 4)
                    changed += memcmp(old.data() + j, px.data() + j, 4) != 0;
                std::cout << index - 1 << ": " << changed << " changed pixels\n";
                save(path.c_str(), px);
                require(changed == 0, "culling changed image");
            }
            else
                save(path.c_str(), px);
        };
        auto ground = [&](int x, int z) {
            auto src = [&](int a, int b) { return UINT(t.m_heightmap[size_t(b & 1023) * 1024 + (a & 1023)]); };
            UINT w = 9 * src(x, z) + 3 * (src(x - 1, z) + src(x + 1, z) + src(x, z - 1) + src(x, z + 1)) +
                     2 * (src(x - 1, z - 1) + src(x + 1, z - 1) + src(x - 1, z + 1) + src(x + 1, z + 1));
            return ((w * 2259u) >> 8) * (t.m_height_scale / 256.f);
        };
        for (int size : {8, 16})
        {
            t.setSplatSize(size);
            for (int pose = 0; pose < 10; ++pose)
            {
                t.useCameraLODOrigin();
                t.transform.position = {0, 0, 0};
                t.transform.rotation = {0, 0, 0};
                t.transform.scale = {1, 1, 1};
                camera.transform.rotation = {.25f, 0, 0};
                camera.transform.position = {512, 160, -120};
                camera.nearPlane = .1f;
                if (pose >= 1)
                    camera.transform.position = {512.2f, ground(512, 512) + (pose == 2 ? .3f : 1.8f), 512.2f};
                if (pose == 3)
                    camera.transform.rotation.y = 1.3f;
                if (pose == 4)
                    camera.transform.rotation = {-.85f, 2.1f, .4f};
                if (pose == 5)
                    camera.transform.rotation = {1.3f, -1.f, 0};
                if (pose == 6)
                    t.setLODOrigin({510, ground(512, 512) + .1f, 514});
                if (pose == 7)
                {
                    t.transform.position = {-90, 5, 40};
                    t.transform.rotation = {.1f, .4f, .05f};
                    t.transform.scale = {.7f, 1.3f, 1.1f};
                }
                if (pose == 8)
                {
                    camera.transform.position = {.1f, ground(0, 0) + .3f, .1f};
                    camera.transform.rotation.y = -.5f;
                }
                if (pose == 9)
                {
                    camera.transform.position = {1022.9f, ground(1023, 1023) + .3f, 1022.9f};
                    camera.transform.rotation.y = 2.f;
                }
                shot();
            }
        }
        scene.GetObjects().clear();
        auto &flat = scene.Create<VS64::VoxelTerrain>();
        flat.setRenderMode(VS64::TerrainRenderMode::Splats);
        flat.setSize(32, 24);
        flat.m_heightmap.assign(32 * 24, 0);
        flat.m_colormap.resize(32 * 24);
        for (UINT z = 0; z < 24; ++z)
            for (UINT x = 0; x < 32; ++x)
                flat.m_colormap[z * 32 + x] = 0xff000000 | (x * 7) | ((z * 9) << 8);
        camera.transform.position = {15, 2, -1};
        for (auto rotation :
             {DirectX::XMFLOAT3{.3f, 0, 0}, DirectX::XMFLOAT3{.3f, 1.1f, .2f}, DirectX::XMFLOAT3{1.5f, 0, 0}})
        {
            camera.transform.rotation = rotation;
            shot();
        }
        scene.GetObjects().clear();
        auto &odd = scene.Create<VS64::VoxelTerrain>();
        odd.setRenderMode(VS64::TerrainRenderMode::Splats);
        odd.setSize(29, 17);
        odd.setScale(.5f);
        odd.m_heightmap.resize(29 * 17);
        odd.m_colormap.resize(29 * 17);
        for (UINT z = 0; z < 17; ++z)
            for (UINT x = 0; x < 29; ++x)
            {
                odd.m_heightmap[z * 29 + x] = UINT8((x * x + z * 7 + x * z) % 64);
                odd.m_colormap[z * 29 + x] = 0xff000000 | (x * 8) | ((z * 15) << 8);
            }
        for (int pose = 0; pose < 24; ++pose)
        {
            odd.useCameraLODOrigin();
            odd.transform.position = {float(pose % 3) * 100, 5, float(pose % 4) * -60};
            odd.transform.rotation = {float(pose % 4) * .1f, float(pose) * .31f, float(pose % 3) * -.1f};
            odd.transform.scale = {pose % 3 == 0 ? -.8f : .8f, 1.1f, 1.4f};
            odd.setLOD0Radius(pose % 3 == 0 ? 64.f : pose % 3 == 1 ? .25f : 4.f);
            odd.setLODOverlap(pose % 2 ? 1.f : 0.f);
            odd.setSplatSize(pose % 2 ? 8 : 16);
            camera.nearPlane = .03f;
            camera.fov = pose % 2 ? 1.2f : .7f;
            camera.farPlane = 200;
            auto world = odd.transform.GetMatrix();
            DirectX::XMStoreFloat3(
                &camera.transform.position,
                DirectX::XMVector3TransformCoord(DirectX::XMVectorSet(7, pose % 2 ? 20.f : 5.f, 3, 1), world));
            camera.transform.rotation = {.2f + float(pose % 3) * .5f, float(pose) * .31f, .15f};
            if (pose % 4 == 0)
                odd.setLODOrigin(
                    {camera.transform.position.x + 2, camera.transform.position.y - 3, camera.transform.position.z});
            shot();
        }
        // Wrapping must remain conservative beyond both map edges, including
        // large splats, capped radii, and a separate origin under transforms.
        odd.setTiling(true);
        for (int pose = 0; pose < 20; ++pose)
        {
            odd.useCameraLODOrigin();
            odd.transform.position = {-30, 0, 40};
            odd.transform.rotation = {.05f, .3f, .02f};
            odd.transform.scale = {pose % 2 ? -.8f : .8f, 1.1f, 1.4f};
            odd.setLOD0Radius(pose % 2 ? .25f : 4.f);
            odd.setLODOverlap(1);
            odd.setSplatSize(pose % 3 == 0 ? 64 : pose % 3 == 1 ? 32 : 16);
            odd.setMaxRenderDistance(pose % 2 ? 12.f : 100.f);
            const auto world = odd.transform.GetMatrix();
            DirectX::XMStoreFloat3(
                &camera.transform.position,
                DirectX::XMVector3TransformCoord(
                    DirectX::XMVectorSet(float(pose - 10) * 14, 16, float(pose - 8) * 10, 1), world));
            camera.transform.rotation = {.35f, float(pose) * .31f, .1f};
            camera.fov = .9f;
            camera.nearPlane = .1f;
            camera.farPlane = 200;
            if (pose % 4 == 0)
                odd.setLODOrigin(
                    {camera.transform.position.x + 2, camera.transform.position.y - 3, camera.transform.position.z});
            shot();
        }
        ComPtr<ID3D12InfoQueue> info;
        if (SUCCEEDED(g.m_device.As(&info)))
            for (UINT64 i = 0; i < info->GetNumStoredMessagesAllowedByRetrievalFilter(); ++i)
            {
                SIZE_T bytes = 0;
                info->GetMessage(i, nullptr, &bytes);
                std::vector<char> storage(bytes);
                auto *m = reinterpret_cast<D3D12_MESSAGE *>(storage.data());
                info->GetMessage(i, m, &bytes);
                require(m->Severity > D3D12_MESSAGE_SEVERITY_ERROR, m->pDescription);
            }
        DestroyWindow(hwnd);
        std::cout << "PASS " << index << " captures\n";
        return 0;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
