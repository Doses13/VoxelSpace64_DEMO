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
#include "sandbox/archipelago.h"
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

int main(int argc,char** argv)
{
 try {
  auto module=GetModuleHandleW(nullptr); WNDCLASSW wc{};
  wc.lpfnWndProc=DefWindowProcW; wc.hInstance=module; wc.lpszClassName=L"VS64ProceduralBenchmark"; RegisterClassW(&wc);
  RECT rect{0,0,1920,1080}; AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
  HWND hwnd=CreateWindowW(wc.lpszClassName,L"Procedural benchmark",WS_OVERLAPPEDWINDOW,0,0,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,module,nullptr);
  VS64::Renderer renderer; renderer.graphicsContext.EnableGPUTiming(true); require(renderer.Initialize(hwnd),"renderer init"); renderer.SetVSync(false);
  auto& g=renderer.graphicsContext;
  VS64::Scene scene; auto& terrain=scene.Create<VS64::VoxelTerrain>();
  auto generator=std::make_shared<VS64::TerrainGenerator>(12345);
  auto depth=generator->getDepthGenerator(); depth.landCoverage=.1f; generator->setDepthGenerator(depth);
  terrain.setGenerator(generator); terrain.setSeaSurface(true); terrain.setSplatSize(16); terrain.setColumnSize(8); terrain.setMaxRenderDistance(20000);
  VS64::Camera camera; camera.farPlane=20000;
  const std::filesystem::path folder=argc>1?argv[1]:"outputs/terrain_validation/procedural_timings"; std::filesystem::create_directories(folder);
  std::ofstream csv(folder/"frames.csv"); csv<<"mode,phase,frame,cpu_ms,gpu_ms,updates,generation_samples\n";
  auto percentile=[](std::vector<double> data,double p) {std::sort(data.begin(),data.end());return data[std::min(data.size()-1,size_t(std::ceil(data.size()*p)-1))];};
  const std::string test=argc>2?argv[2]:"";
  const bool foliage=test=="--foliage" || test=="--foliage-full";
  if(test=="--coast" || foliage)
  {
   ConfigureArchipelago(terrain);
   terrain.setLOD0Radius(8); terrain.setMaxRenderDistance(100000); camera.farPlane=100000;
   terrain.setTimeOfDay(15.5f);
   struct Shot {const char* name; double x,y,z; float pitch,yaw;};
   terrain.setFloraReference(test=="--foliage-full");
   const std::array<Shot,5> forest={{
       {"floor",-48124,84.69,19862,0.f,.78f},
       {"coast",-41884,168,26932,.132f,2.37f},
       {"offshore",-42130,360,27375,.21f,2.36f},
       {"canopy",-49182,215,16328,.31f,1.47f},
       {"cruise",-49400,137,16328,.24f,1.47f}}};
   const std::array<Shot,5> coast={{
       {"strand",-48028,4.83,14815,-.088f,-2.25f},
       {"reef",-52050,1140,13000,.173f,.77f},
       {"headland",-41760,9,26748,-.22f,2.36f},
       {"waterline",-36508,4,23418,-.27f,-.67f},
       {"cruise",-41760,8,26684,-.16f,1.86f}}};
   for(auto shot:foliage?forest:coast)
   {
    std::vector<double> cpu,gpu;
    for(int f=foliage?-8:-24;f<(foliage?65:180);++f)
    {
     const int i=std::max(f,0);
     camera.transform.SetWorldPosition(shot.x+(std::string(shot.name)=="cruise"?(foliage?1.4:.33)*i:0),shot.y,shot.z);
     camera.transform.rotation={shot.pitch,shot.yaw,0};
     terrain.setWindTime(i/60.f); terrain.setWeatherTime(i/60.f);
     auto work=renderer.generationPipeline ? renderer.generationPipeline->m_generatedSamples:0;
     auto start=std::chrono::steady_clock::now();
     renderer.Render(scene,camera);
     double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
     waitGPU(g);
     if(f<0) continue;
     auto time=g.GetLastGPUTimeMilliseconds(); require(time.has_value(),"missing GPU time");
     cpu.push_back(ms);gpu.push_back(*time);
     auto samples=renderer.generationPipeline->m_generatedSamples-work;
     csv<<(foliage?test.substr(2):"columns")<<','<<shot.name<<','<<i<<','<<ms<<','<<*time<<','<<(samples>0)<<','<<samples<<'\n';
    }
    std::cout<<shot.name<<" CPU median "<<percentile(cpu,.5)<<" GPU median "<<percentile(gpu,.5)
        <<" p95 "<<percentile(gpu,.95)<<std::endl;
   }
   DestroyWindow(hwnd); return 0;
  }
  for(auto mode:{VS64::TerrainRenderMode::Splats,VS64::TerrainRenderMode::CooperativeColumns})
  for(const auto* phase:{"static","rotate","move"})
  {
   terrain.setRenderMode(mode); camera.transform.position={1900,220,-250}; camera.transform.rotation={.12f,.95f,0};
   for(int warm=0;warm<8;++warm) {renderer.Render(scene,camera);waitGPU(g);}
   std::vector<double> cpu,gpu,updated; size_t total=0,peak=0; uint64_t work=0,fullWork=0;
   for(int frame=0;frame<180;++frame)
   {
    if(std::string(phase)=="rotate") camera.transform.rotation.y+=.0005f;
    if(std::string(phase)=="move") {camera.transform.position.x+=.25f;camera.transform.position.z+=.125f;}
    std::vector<VS64::TerrainGenerationRegion> before; for(const auto& tile:renderer.generatedResources[0].levels) before.push_back(tile.region);
    const auto samples=renderer.generationPipeline->m_generatedSamples;
    auto start=std::chrono::steady_clock::now(); renderer.Render(scene,camera);
    const double cpuMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count(); waitGPU(g);
    auto gpuMs=g.GetLastGPUTimeMilliseconds(); require(gpuMs.has_value(),"missing GPU time");
    size_t changed=0; const auto& levels=renderer.generatedResources[0].levels;
    for(size_t i=0;i<levels.size();++i)
     if(before[i].originX!=levels[i].region.originX || before[i].originZ!=levels[i].region.originZ)
     {++changed;fullWork+=uint64_t(levels[i].region.width+8)*(levels[i].region.height+8);}
    const auto generated=renderer.generationPipeline->m_generatedSamples-samples; work+=generated;
    cpu.push_back(cpuMs);gpu.push_back(*gpuMs);total+=changed;peak=std::max(peak,changed);if(changed) updated.push_back(*gpuMs);
    csv<<(mode==VS64::TerrainRenderMode::Splats?"splats":"columns")<<','<<phase<<','<<frame<<','<<cpuMs<<','<<*gpuMs<<','<<changed<<','<<generated<<'\n';
   }
   std::cout<<(mode==VS64::TerrainRenderMode::Splats?"splats":"columns")<<' '<<phase<<": CPU median/p99="<<percentile(cpu,.5)<<'/'<<percentile(cpu,.99)
    <<"ms GPU median/p99/max="<<percentile(gpu,.5)<<'/'<<percentile(gpu,.99)<<'/'<<percentile(gpu,1)
    <<"ms updates="<<total<<" peak_levels="<<peak<<" regenerated="<<work<<" vs full="<<fullWork<<std::endl;
  }
  DestroyWindow(hwnd); return 0;
 } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
