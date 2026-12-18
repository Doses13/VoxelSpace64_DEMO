// Build with Debug x64 libraries and matching shaders. Creates a hidden validation window.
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
#include <limits>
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

void checkDebug(ID3D12InfoQueue *info)
{
    for (UINT64 i = 0; i < info->GetNumStoredMessagesAllowedByRetrievalFilter(); ++i)
    {
        SIZE_T bytes = 0;
        info->GetMessage(i, nullptr, &bytes);
        std::vector<char> msg(bytes);
        auto *m = (D3D12_MESSAGE *)msg.data();
        info->GetMessage(i, m, &bytes);
        if (m->Severity <= D3D12_MESSAGE_SEVERITY_ERROR)
            throw std::runtime_error(m->pDescription);
    }
}
struct Constants
{
    DirectX::XMFLOAT4X4 wvp, world;
    DirectX::XMFLOAT3 origin;
    float inner;
    DirectX::XMFLOAT2 viewport;
    float splat, outer;
    DirectX::XMFLOAT2 gridOrigin;
    float step, scale;
    DirectX::XMUINT2 mapSize, gridSize, baseSize;
    float baseStep;
    UINT tileSize, columns, detail;
    float hscale;
    UINT tiled;
    UINT blockWidth = 0, packedColumns = 0, fullWidth = 0, blockPadding = 0;
    DirectX::XMFLOAT2 sourceOrigin{};
    float sourceSpacing = 0;
    UINT generated = 0;
};
static_assert(sizeof(Constants)==256);

std::vector<float> readTexture(ezD3D12::GraphicsContext &g, ezD3D12::Texture2D &source)
{
    auto *texture = source.m_resource.Get();
    auto desc = texture->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    UINT64 bytes;
    g.m_device->GetCopyableFootprints(&desc, 0, 1, 0, &fp, nullptr, nullptr, &bytes);
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = bytes;
    rd.Height = rd.DepthOrArraySize = rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> rb;
    require(SUCCEEDED(g.m_device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
                                                          D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&rb))),
            "texture readback");
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    g.m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc));
    g.m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cmd));
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {texture, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                    D3D12_RESOURCE_STATE_COPY_SOURCE};
    cmd->ResourceBarrier(1, &b);
    D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
    src.pResource = texture;
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.pResource = rb.Get();
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint = fp;
    cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
    cmd->ResourceBarrier(1, &b);
    cmd->Close();
    ID3D12CommandList *lists[] = {cmd.Get()};
    g.m_commandQueue->ExecuteCommandLists(1, lists);
    auto fence = ++g.m_fenceValue;
    g.m_commandQueue->Signal(g.m_fence.Get(), fence);
    g.m_fence->SetEventOnCompletion(fence, g.m_fenceEvent);
    require(WaitForSingleObject(g.m_fenceEvent, 30000) == WAIT_OBJECT_0, "texture wait");
    void *p;
    rb->Map(0, nullptr, &p);
    std::vector<float> out(size_t(source.GetWidth()) * source.GetHeight());
    for (UINT row = 0; row < source.GetHeight(); ++row)
        memcpy(out.data() + size_t(row) * source.GetWidth(),
               (char *)p + fp.Offset + size_t(row) * fp.Footprint.RowPitch, source.GetWidth() * 4);
    rb->Unmap(0, nullptr);
    return out;
}
int main()
{
    try
    {
        {
            VS64::VoxelTerrain options;
            require(!options.getTiling() && options.getMaxRenderDistance() == 0, "terrain option defaults");
            options.setTiling(true);
            require(options.getTiling(), "tiling setter/getter");
            options.setMaxRenderDistance(123);
            require(options.getMaxRenderDistance() == 123, "distance setter/getter");
            options.setMaxRenderDistance(0);
            for (float invalid :
                 {-1.f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
            {
                bool rejected = false;
                try
                {
                    options.setMaxRenderDistance(invalid);
                }
                catch (const std::invalid_argument &)
                {
                    rejected = true;
                }
                require(rejected, "invalid distance accepted");
            }
        }
        auto module = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = module;
        wc.lpszClassName = L"VS64LengthCheck";
        RegisterClassW(&wc);
        RECT rect{0, 0, 320, 240};
        AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
        HWND hwnd = CreateWindowW(wc.lpszClassName, L"Resident terrain checks", WS_OVERLAPPEDWINDOW, 0, 0,
                                  rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, module, nullptr);
        VS64::Renderer r;
        require(r.Initialize(hwnd), "init");
        r.SetVSync(false);
        auto &g = r.graphicsContext;
        DXGI_SWAP_CHAIN_DESC1 desc{};
        require(SUCCEEDED(g.m_swapChain->GetDesc1(&desc)), "swap chain desc");
        require(!g.m_tearingSupported || (desc.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING),
                "missing tearing creation flag");
        r.SetVSync(true);
        {
            VS64::Scene empty;
            VS64::Camera c;
            r.Render(empty, c);
            capture(g);
        }
        r.SetVSync(false);
        ComPtr<ID3D12InfoQueue> info;
        g.m_device.As(&info);
        require(info != nullptr, "debug layer");
        info->ClearStoredMessages();
        VS64::Scene scene;
        VS64::Camera camera;
        camera.farPlane = 2000;
        auto init = [](VS64::VoxelTerrain &t, UINT c, float z) {
            t.setSize(1, 1);
            t.m_heightmap = {0};
            t.m_colormap = {c};
            t.transform.position.z = z;
        };
        auto &closeTerrain = scene.Create<VS64::VoxelTerrain>();
        closeTerrain.setRenderMode(VS64::TerrainRenderMode::Splats);
        init(closeTerrain, 0xff0000ff, 10);
        auto &distantTerrain = scene.Create<VS64::VoxelTerrain>();
        distantTerrain.setRenderMode(VS64::TerrainRenderMode::Splats);
        init(distantTerrain, 0xffff0000, 20);
        r.Render(scene, camera);
        auto pixels = capture(g);
        size_t center = (120 * 320 + 160) * 4;
        require(pixels[center] == 255 && pixels[center + 2] == 0, "nearSurface terrain depth");
        int red = 0;
        for (size_t i = 0; i < pixels.size(); i += 4)
            red += pixels[i] == 255 && pixels[i + 1] == 0 && pixels[i + 2] == 0;
        // A source-limited splat may grow beyond its 8px target to cover its
        // half-texel footprint; the isolated shader tests below check fixed size.
        require(red >= 64 && red < 320, "flat source-limited splat coverage");
        auto &mesh = scene.Create<VS64::MeshObject>();
        mesh.mesh = std::make_shared<VS64::Mesh>();
        mesh.mesh->vertices = {{{-2, -2, 0}, {0, 1, 0}}, {{0, 2, 0}, {0, 1, 0}}, {{2, -2, 0}, {0, 1, 0}}};
        mesh.transform.position.z = 15;
        r.Render(scene, camera);
        pixels = capture(g);
        require(pixels[center] == 255, "mesh behind terrain");
        mesh.transform.position.z = 5;
        r.Render(scene, camera);
        pixels = capture(g);
        require(pixels[center + 1] == 255, "mesh in front");
        scene.GetObjects().clear();
        r.Render(scene, camera);
        capture(g);
        require(r.terrainResources.empty(), "expired terrain retained");
        std::cout << "PASS: direct flat splat coverage, terrain/mesh depth, lifetime cleanup\n";

        auto &t = scene.Create<VS64::VoxelTerrain>();
        t.setRenderMode(VS64::TerrainRenderMode::Splats);
        t.setSize(8, 8);
        t.m_heightmap.assign(64, 0);
        t.m_colormap.assign(64, 0xff00ff00);
        t.m_detailSelection.resize(64);
        for (int z = 0; z < 8; ++z)
            for (int x = 0; x < 8; ++x)
                t.m_detailSelection[z * 8 + x] = x % 2;
        t.m_detailWidth = 128;
        t.m_detailHeight = 64;
        t.m_detailHeightmap.assign(128 * 64, 100);
        t.m_detailHeightmap[32 * 128 + 32] = 250;
        t.m_detailHeightmap[32 * 128 + 96] = 150;
        t.m_detailColormap.assign(128 * 64, 0xffff0000);
        t.m_detailAlpha.assign(128 * 64, 0);
        camera.transform.SetWorldPosition(3, 1, -1);
        camera.transform.rotation.x = .15f;
        r.Render(scene, camera);
        capture(g);
        auto &resources = r.terrainResources[0];
        require(resources.detail.size() == 7, "missing detail LODs");
        auto raw = readTexture(g, *resources.rawLength);
        for (float f : raw)
            require(f == 0, "flat raw surface received tile compensation slope");
        auto edge = readTexture(g, *resources.detail[0].edgeLength);
        for (float f : edge)
            require(f == 0, "equal tile borders received artificial seam stretch");
        auto lengths = readTexture(g, *resources.detail[0].length);
        UINT atlasWidth = resources.detail[0].length->GetWidth();
        require(lengths[33 * atlasWidth + 33] == 19200, "tile slope peak not precomputed correctly");
        auto coarse = readTexture(g, *resources.base[0].lengthTexture);
        for (float f : coarse)
            require(std::abs(f - 100.f / 256) < .00001f, "coarse length did not include compensated height field");
        for (int z = 0; z < 64; ++z)
            t.m_detailHeightmap[z * 128 + 64] = 0;
        ++t.m_detailRevision;
        r.Render(scene, camera);
        capture(g);
        edge = readTexture(g, *r.terrainResources[0].detail[0].edgeLength);
        for (float f : edge)
            require(f == 12800, "selected neighboring tile edge slope not precomputed");
        std::cout << "PASS: flat lengths, tile peak slopes, compensated coarse lengths, matching and mismatched "
                     "selected borders\n";
        // Isolate one terrain splat under an orthographic projection. Changing only
        // its footprint reach must move the bottom while keeping the top fixed.
        auto drawOne = [&](float step) {
            auto &a = r.terrainResources[0];
            require(g.BeginFrame({.05f, .05f, .1f, 1}), "begin isolated draw");
            Constants c{};
            float h = 137.5f / 256;
            auto world = DirectX::XMMatrixTranslation(-.5f, -h, 10);
            DirectX::XMStoreFloat4x4(&c.world, world);
            DirectX::XMStoreFloat4x4(&c.wvp, world * DirectX::XMMatrixOrthographicLH(8, 6, 100, .1f));
            c.outer = 1000;
            c.viewport = {320, 240};
            c.splat = 8;
            c.gridOrigin = {.5f, .5f};
            c.step = step;
            c.scale = 1;
            c.mapSize = c.baseSize = {8, 8};
            c.gridSize = {1, 1};
            c.baseStep = 1;
            c.tileSize = 64;
            c.columns = 2;
            c.detail = 1;
            c.hscale = 1.f / 256;
            ezD3D12::Buffer cb(g, 256, 256);
            cb.SetData(&c, sizeof(c));
            r.terrainPipeline->Bind(g);
            g.BindConstantBuffer(0, cb);
            ezD3D12::Texture2D *textures[] = {a.base[0].heightTexture.get(),
                                              a.base[0].colorTexture.get(),
                                              a.selection.get(),
                                              a.detail[0].height.get(),
                                              a.detail[0].color.get(),
                                              a.base[0].heightTexture.get(),
                                              a.rawHeight.get(),
                                              a.rawLength.get(),
                                              a.detail[0].length.get(),
                                              a.detail[0].edgeLength.get()};
            for (UINT i = 0; i < 10; ++i)
                g.BindTexture(i + 1, *textures[i]);
            g.Draw(4, 1);
            require(g.EndFrame(), "end isolated draw");
            return capture(g);
        };
        auto square = drawOne(0), stretched = drawOne(1.f / 64);
        auto bounds = [](const std::vector<unsigned char> &px) {
            int top = 240, bottom = -1, width = 0;
            for (int z = 0; z < 240; ++z)
                for (int x = 0; x < 320; ++x)
                {
                    size_t i = (z * 320 + x) * 4;
                    if (px[i] == 0 && px[i + 1] == 255 && px[i + 2] == 0)
                    {
                        top = std::min(top, z);
                        bottom = std::max(bottom, z);
                        if (z == 120)
                            ++width;
                    }
                }
            return std::array<int, 3>{top, bottom, width};
        };
        auto b0 = bounds(square), b1 = bounds(stretched);
        require(b0[0] == 116 && b0[1] == 123 && b0[2] == 8, "square control did not produce 8x8");
        require(b1[0] == b0[0] && b1[1] >= 170 && b1[1] <= 171 && b1[2] == 8, "stretch did not cover a full sample step only downward");
        std::cout << "PASS: top fixed at row " << b1[0] << ", bottom extended " << b0[1] << " -> " << b1[1]
                  << ", width remains 8 pixels\n";
        camera.transform.rotation = {.15f, 0, 0};
        r.Render(scene, camera);
        capture(g);
        auto *source = r.terrainResources[0].detail[0].length->m_resource.Get();
        for (int f = 0; f < 8; ++f)
        {
            camera.transform.position.x += .1f;
            r.Render(scene, camera);
            require(source == r.terrainResources[0].detail[0].length->m_resource.Get(),
                    "movement rebuilt length texture");
        }
        capture(g);
        checkDebug(info.Get());
        std::cout << "PASS: moving camera reuses length textures, zero D3D12 errors\n"; // Reverse depth must
                                                                                        // distinguish surfaces one
                                                                                        // millimeter apart at 1km.
        scene.GetObjects().clear();
        camera.transform.SetWorldPosition(0, 0, 0);
        camera.transform.rotation = {0, 0, 0};
        camera.nearPlane = .1f;
        camera.farPlane = 2000;
        auto &farSurface = scene.Create<VS64::VoxelTerrain>();
        farSurface.setRenderMode(VS64::TerrainRenderMode::Splats);
        init(farSurface, 0xffff0000, 1000.001f);
        auto &nearSurface = scene.Create<VS64::VoxelTerrain>();
        nearSurface.setRenderMode(VS64::TerrainRenderMode::Splats);
        init(nearSurface, 0xff0000ff, 1000.f);
        r.Render(scene, camera);
        pixels = capture(g);
        require(pixels[center] == 255 && pixels[center + 2] == 0, "reverse-Z lost 1mm separation at 1km");
        nearSurface.active = false;
        farSurface.setMaxRenderDistance(500);
        r.Render(scene, camera);
        pixels = capture(g);
        require(pixels[center + 2] != 255, "render distance cap ignored");
        farSurface.setLODOrigin({0, 0, 999});
        farSurface.setMaxRenderDistance(5);
        r.Render(scene, camera);
        pixels = capture(g);
        require(pixels[center + 2] == 255, "distance cap did not follow separate LOD origin");
        std::cout << "PASS: reverse-Z 1mm depth separation at 1km, render-distance cap, separate origin\n";
        scene.GetObjects().clear();
        auto &tiled = scene.Create<VS64::VoxelTerrain>();
        tiled.setRenderMode(VS64::TerrainRenderMode::Splats);
        tiled.setSize(8, 8);
        tiled.setHeightScale(.02f);
        tiled.m_heightmap.resize(64);
        tiled.m_colormap.resize(64);
        for (UINT z = 0; z < 8; ++z)
            for (UINT x = 0; x < 8; ++x)
            {
                tiled.m_heightmap[z * 8 + x] = UINT8((x * 5 + z * 7) % 32);
                tiled.m_colormap[z * 8 + x] = 0xff000000 | (10 + x * 25) | ((20 + z * 25) << 8);
            }
        tiled.m_detailSelection.resize(64);
        for (UINT i = 0; i < 64; ++i)
            tiled.m_detailSelection[i] = (i + i / 8) % 2;
        tiled.m_detailWidth = 128;
        tiled.m_detailHeight = 64;
        tiled.m_detailHeightmap.resize(128 * 64);
        tiled.m_detailColormap.resize(128 * 64);
        for (UINT z = 0; z < 64; ++z)
            for (UINT x = 0; x < 128; ++x)
            {
                tiled.m_detailHeightmap[z * 128 + x] = UINT8((x * 3 + z * 5) % 256);
                tiled.m_detailColormap[z * 128 + x] = 0xff000000 | (x * 2) | ((z * 4) << 8);
            }
        tiled.setTiling(true);
        tiled.setMaxRenderDistance(20);
        camera.transform.SetWorldPosition(2, 2, -1);
        camera.transform.rotation.x = .2f;
        r.Render(scene, camera);
        capture(g);
        auto drawAt = [&](DirectX::XMFLOAT2 coord, UINT level) {
            auto &a = r.terrainResources[0];
            require(g.BeginFrame({.05f, .05f, .1f, 1}), "begin tiled draw");
            Constants c{};
            auto world = DirectX::XMMatrixTranslation(-coord.x, -.1f, 10 - coord.y);
            DirectX::XMStoreFloat4x4(&c.world, world);
            DirectX::XMStoreFloat4x4(&c.wvp, world * DirectX::XMMatrixOrthographicLH(8, 6, 100, .1f));
            c.outer = 1000;
            c.viewport = {320, 240};
            c.splat = 8;
            c.gridOrigin = coord;
            c.scale = 1;
            c.mapSize = {8, 8};
            c.baseSize = {a.base[level].width, a.base[level].height};
            c.gridSize = {1, 1};
            c.baseStep = std::ldexp(1.f, level);
            c.tileSize = 64;
            c.columns = 2;
            c.detail = level == 0;
            c.hscale = .02f / 128;
            c.tiled = 1;
            ezD3D12::Buffer cb(g, 256, 256);
            cb.SetData(&c, sizeof(c));
            r.terrainPipeline->Bind(g);
            g.BindConstantBuffer(0, cb);
            ezD3D12::Texture2D *tex[] = {a.base[level].heightTexture.get(),
                                         a.base[level].colorTexture.get(),
                                         a.selection.get(),
                                         a.detail[0].height.get(),
                                         a.detail[0].color.get(),
                                         a.base[0].heightTexture.get(),
                                         a.rawHeight.get(),
                                         a.base[level].lengthTexture.get(),
                                         a.detail[0].length.get(),
                                         a.detail[0].edgeLength.get()};
            for (UINT i = 0; i < 10; ++i)
                g.BindTexture(i + 1, *tex[i]);
            g.Draw(4, 1);
            require(g.EndFrame(), "end tiled draw");
            return capture(g);
        };
        for (UINT level : {0u, 1u, 2u, 3u})
            for (auto coord :
                 {DirectX::XMFLOAT2{-.125f, -.125f}, DirectX::XMFLOAT2{.5f, .5f}, DirectX::XMFLOAT2{7.875f, 7.875f}})
            {
                auto expected = drawAt(coord, level);
                for (int period : {-3, 1, 5})
                    require(expected == drawAt({coord.x + period * 8, coord.y - period * 8}, level),
                            "periodic height/color samples differ");
            }
        std::cout << "PASS: periodic base/detail height/color sampling across signed seams and all base levels\n";
        checkDebug(info.Get());
        DestroyWindow(hwnd);
        return 0;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
