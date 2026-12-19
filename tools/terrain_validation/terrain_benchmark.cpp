#include <optional>
#include <span>
// Run from the repository root: terrain_benchmark [map] [width] [height] [output directory] [cooperative|tuning|appearance].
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

void waitGPU(ezD3D12::GraphicsContext &g)
{
    auto v = ++g.m_fenceValue;
    require(SUCCEEDED(g.m_commandQueue->Signal(g.m_fence.Get(), v)) &&
                SUCCEEDED(g.m_fence->SetEventOnCompletion(v, g.m_fenceEvent)) &&
                WaitForSingleObject(g.m_fenceEvent, 30000) == WAIT_OBJECT_0,
            "GPU wait");
}
std::vector<UINT> states(ezD3D12::GraphicsContext &g, ezD3D12::GPUBuffer &source, UINT width)
{
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = size_t(width) * 16;
    desc.Height = desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> out;
    require(SUCCEEDED(g.m_device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &desc,
                                                          D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&out))),
            "state readback");
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    g.m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator));
    g.m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&cmd));
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {source.m_resource.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, source.m_state,
                    D3D12_RESOURCE_STATE_COPY_SOURCE};
    cmd->ResourceBarrier(1, &b);
    cmd->CopyBufferRegion(out.Get(), 0, source.m_resource.Get(), 0, desc.Width);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
    cmd->ResourceBarrier(1, &b);
    cmd->Close();
    ID3D12CommandList *lists[] = {cmd.Get()};
    g.m_commandQueue->ExecuteCommandLists(1, lists);
    waitGPU(g);
    void *data;
    out->Map(0, nullptr, &data);
    std::vector<UINT> values(size_t(width) * 4);
    memcpy(values.data(), data, desc.Width);
    out->Unmap(0, nullptr);
    return values;
}
int main(int argc, char **argv)
{
    try
    {
        const std::string mapName = argc > 1 ? argv[1] : "dfg3";
        const UINT width = argc > 2 ? std::stoul(argv[2]) : 1280, height = argc > 3 ? std::stoul(argv[3]) : 720;
        const std::filesystem::path folder = argc > 4 ? argv[4] : "outputs/terrain_validation/column_results";
        require(argc <= 5 || std::string(argv[5]) != "segments", "The non-cooperative segment renderer has been removed");
        const bool cooperativeComparison = argc > 5 && std::string(argv[5]) == "cooperative";
        const bool appearanceComparison = argc > 5 && std::string(argv[5]) == "appearance";
        const bool tuningComparison = argc > 5 && (std::string(argv[5]) == "tuning" || appearanceComparison);
        const bool comparison = cooperativeComparison || tuningComparison;
        const std::filesystem::path shaderFolder = argc > 6 ? argv[6] : "";
        std::filesystem::create_directories(folder);
        auto module = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = module;
        wc.lpszClassName = L"VS64ColumnBenchmark";
        RegisterClassW(&wc);
        RECT rect{0, 0, LONG(width), LONG(height)};
        AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
        HWND hwnd = CreateWindowW(wc.lpszClassName, L"Terrain benchmark", WS_OVERLAPPEDWINDOW, 0, 0,
                                  rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, module, nullptr);
        VS64::Renderer renderer;
        renderer.graphicsContext.EnableGPUTiming(true);
        require(renderer.Initialize(hwnd), "renderer init");
        renderer.SetVSync(false);
        auto &g = renderer.graphicsContext;
        DXGI_ADAPTER_DESC1 adapter{};
        g.m_adapter->GetDesc1(&adapter);
        std::wcout << adapter.Description << "\n";
        VS64::Scene scene;
        VS64::Camera camera;
        camera.farPlane = 20000;
        camera.transform.position = {512, 160, -120};
        camera.transform.rotation.x = .25f;
        auto &terrain = scene.Create<VS64::VoxelTerrain>();
        require(terrain.loadMap(mapName, "sandbox/assets/maps/df2"), "map load");
        terrain.setTiling(true);
        terrain.setMaxRenderDistance(20000);
        renderer.Render(scene, camera);
        waitGPU(g);
        const auto &leaf = renderer.terrainResources[0].base[0].bounds.levels[0];
        const UINT cx = leaf.width / 2, cz = leaf.height / 2;
        // Stay above the four compensated base corners, including their detail peaks.
        float ground = 0;
        for (UINT dz = 0; dz < 2; ++dz)
            for (UINT dx = 0; dx < 2; ++dx)
                ground = std::max(ground, leaf.ranges[size_t(std::min(cz + dz, leaf.height - 1)) * leaf.width +
                                                      std::min(cx + dx, leaf.width - 1)]
                                              .y);
        std::ofstream csv(folder / "timings.csv");
        csv << "map,width,height,view,mode,cpu_ms,gpu_ms,splat_candidates,columns,column_rows,storage_mb,samples,"
               "bounds_queries,exhausted_segments,camera_x,camera_y,camera_z,segment_height,round\n";
        struct Case
        {
            bool columns;
            UINT8 width;
            UINT rows;
            std::string name;
            bool cooperative = false;
            std::string shader;
        };
        std::vector<Case> cases;
        if (tuningComparison)
        {
            require(!shaderFolder.empty(), "Tuning mode requires the compiled variant directory");
            cases = {{true, 8, 128, "cooperative8", true, "baseline"}, {true, 8, 128, "optimized8", true}};
            if (!appearanceComparison)
                for (const char *name :
                     {"lod-bits", "fast-angles", "column-major", "step2", "step4", "combined1", "combined2",
                      "combined4", "combined8", "combined2-fill", "combined4-fill", "combined8-fill"})
                    cases.push_back({true, 8, 128, name, true, name});
            terrain.setRenderMode(VS64::TerrainRenderMode::CooperativeColumns);
            renderer.Render(scene, camera);
            waitGPU(g); // Initialize common roots before creating variants.
        }
        else
            cases = {{false, 16, 128, "splats16"}, {true, 8, 128, "cooperative8", true}};
        std::vector<std::unique_ptr<ezD3D12::ComputePipeline>> variantCS(cases.size());
        std::vector<std::unique_ptr<ezD3D12::Pipeline>> variantPS(cases.size());
        // Rotate/reverse order across three rounds to expose clock/order noise.
        for (int round = 0; round < (comparison ? 3 : 1); ++round)
            for (int pose = 0; pose < 4; ++pose)
                for (size_t order = 0; order < cases.size(); ++order)
                {
                    const size_t index = round == 1 ? cases.size() - 1 - order : (order + round) % cases.size();
                    const auto &test = cases[index];
                    if (!test.shader.empty())
                    {
                        if (!variantCS[index])
                        {
                            variantCS[index] = std::make_unique<ezD3D12::ComputePipeline>(
                                g, *renderer.columnRootSignature, shaderFolder / (test.shader + ".cs.cso"));
                            ezD3D12::PipelineDesc desc;
                            desc.vertexShader = L"TerrainColumnResolveVS.cso";
                            desc.pixelShader = shaderFolder / (test.shader + ".ps.cso");
                            desc.reverseDepth = true;
                            variantPS[index] =
                                std::make_unique<ezD3D12::Pipeline>(g, *renderer.columnResolveRootSignature, desc);
                        }
                        std::swap(renderer.columnCooperativePipeline, variantCS[index]);
                        std::swap(renderer.columnResolvePipeline, variantPS[index]);
                    }
                    const char *view = pose == 0   ? "overview"
                                       : pose == 1 ? "standing"
                                       : pose == 2 ? "moving"
                                                   : "downward";
                    const auto &name = test.name;
                    camera.transform.position =
                        pose ? DirectX::XMFLOAT3{cx + .25f, ground + (pose == 3 ? 15.f : 1.8f), cz + .25f}
                             : DirectX::XMFLOAT3{512, 160, -120};
                    camera.transform.rotation =
                        pose == 3 ? DirectX::XMFLOAT3{1.45f, .3f, .6f} : DirectX::XMFLOAT3{.25f, 0, 0};
                    terrain.setRenderMode(test.columns ? VS64::TerrainRenderMode::CooperativeColumns
                                                       : VS64::TerrainRenderMode::Splats);
                    if (test.columns)
                        terrain.setColumnSize(test.width);
                    else
                        terrain.setSplatSize(test.width);
                    std::vector<double> cpu, gpu;
                    for (int frame = 0; frame < 9; ++frame)
                    {
                        if (pose == 2)
                            camera.transform.position.x += .1f;
                        auto start = std::chrono::steady_clock::now();
                        renderer.Render(scene, camera);
                        auto stop = std::chrono::steady_clock::now();
                        waitGPU(g);
                        auto timing = g.GetLastGPUTimeMilliseconds();
                        require(timing.has_value(), "no GPU timing");
                        if (frame >= 2)
                        {
                            cpu.push_back(std::chrono::duration<double, std::milli>(stop - start).count());
                            gpu.push_back(*timing);
                        }
                    }
                    auto slot = (g.m_frameIndex + g.FramesInFlight - 1) % g.FramesInFlight;
                    uint64_t candidates = 0, samples = 0, queries = 0, exhausted = 0;
                    UINT columns = 0, rows = 0, segmentHeight = 0;
                    double storage = 0;
                    if (test.columns)
                    {
                        auto &target = renderer.frames[slot].columns[0];
                        columns = target.width;
                        rows = target.height;
                        segmentHeight = rows;
                        storage = target.pixels->GetCapacity() / 1048576.0;
                        auto values = states(g, *target.states, columns * target.segments);
                        for (UINT x = 0; x < columns * target.segments; ++x)
                        {
                            samples += values[x * 4 + 1];
                            queries += values[x * 4 + 2];
                            exhausted += values[x * 4 + 3] != 0;
                        }
                    }
                    else
                    {
                        struct C
                        {
                            DirectX::XMFLOAT4X4 a, b;
                            DirectX::XMFLOAT3 o;
                            float inner;
                            DirectX::XMFLOAT2 viewport;
                            float splat, outer;
                            DirectX::XMFLOAT2 origin;
                            float step, scale;
                            DirectX::XMUINT2 size, grid;
                        };
                        for (UINT i = 0; i < renderer.frames[slot].terrainDrawCount; ++i)
                        {
                            C c;
                            memcpy(&c, (char *)renderer.frames[slot].terrainConstants->m_mappedData + i * 256,
                                   sizeof(c));
                            candidates += uint64_t(c.grid.x) * c.grid.y;
                        }
                    }
                    std::sort(cpu.begin(), cpu.end());
                    std::sort(gpu.begin(), gpu.end());
                    const auto cpuMs = cpu[cpu.size() / 2], gpuMs = gpu[gpu.size() / 2];
                    std::cout << "round " << round << ' ' << view << ' ' << name << ": CPU=" << cpuMs
                              << "ms GPU=" << gpuMs << "ms samples=" << samples << " exhausted=" << exhausted
                              << std::endl;
                    csv << mapName << ',' << width << ',' << height << ',' << view << ',' << name << ',' << cpuMs << ','
                        << gpuMs << ',' << candidates << ',' << columns << ',' << rows << ',' << storage << ','
                        << samples << ',' << queries << ',' << exhausted << ',' << camera.transform.position.x << ','
                        << camera.transform.position.y << ',' << camera.transform.position.z << ',' << segmentHeight
                        << ',' << round << '\n';
                    csv.flush();
                    if (round == 0 && (comparison || (pose < 2 && name != "splats1")))
                    {
                        auto pixels = capture(g);
                        std::ofstream output(folder / (std::string(view) + "-" + name + ".rgba"), std::ios::binary);
                        output.write((char *)pixels.data(), pixels.size());
                    }
                    require(exhausted == 0, "column traversal exhausted iteration budget");
                    if (!test.shader.empty())
                    {
                        std::swap(renderer.columnCooperativePipeline, variantCS[index]);
                        std::swap(renderer.columnResolvePipeline, variantPS[index]);
                    }
                }
        DestroyWindow(hwnd);
        return 0;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
