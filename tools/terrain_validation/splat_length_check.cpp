// Isolated coverage regression using the production splat VS and GPU length shader.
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

int main(int argc,char** argv)
{
    try
    {
        ComPtr<ID3D12Debug> debug;
        require(SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug))),"D3D12 debug layer required");
        debug->EnableDebugLayer();
        auto module=GetModuleHandleW(nullptr);
        WNDCLASSW wc{}; wc.lpfnWndProc=DefWindowProcW; wc.hInstance=module; wc.lpszClassName=L"VS64SplatCliffCheck";
        RegisterClassW(&wc);
        RECT rect{0,0,320,240}; AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
        HWND hwnd=CreateWindowW(wc.lpszClassName,L"Splat cliff check",WS_OVERLAPPEDWINDOW,
            0,0,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,module,nullptr);
        VS64::Renderer renderer; require(renderer.Initialize(hwnd),"renderer initialization"); renderer.SetVSync(false);
        auto& g=renderer.graphicsContext;
        ComPtr<ID3D12InfoQueue> info; g.m_device.As(&info); info->ClearStoredMessages();
        using namespace ezD3D12;
        RootSignature lengthRoot(g,std::initializer_list<ConstantBufferBinding>{{0}},
            std::initializer_list<TextureBinding>{},std::initializer_list<SamplerBinding>{},
            std::initializer_list<StorageBufferBinding>{{0},{0,ShaderStage::All,BufferAccess::ReadWrite}});
        ComputePipeline lengthPipeline(g,lengthRoot,L"TerrainGenerateLengthCS.cso");
        constexpr UINT side=128,pitch=side*4;
        GPUBuffer heightBuffer(g,pitch*side),lengthBuffer(g,pitch*side);
        Texture2D height(g,side,side,TextureFormat::R32_Float),length(g,side,side,TextureFormat::R32_Float);
        Texture2D color(g,1,1,TextureFormat::RGBA8_UNorm),zero(g,1,1,TextureFormat::R32_Float),selection(g,1,1,TextureFormat::R8_UInt);
        // Only dimensions/step/pitch/spacing are used by the production length shader.
        std::array<uint32_t,128> generation{}; generation[0]=generation[1]=side;
        generation[4]=1; generation[6]=pitch; float spacing=1; std::memcpy(&generation[8],&spacing,4);
        Buffer lengthConstants(g,512,256); lengthConstants.SetData(generation.data(),sizeof(generation));
        Buffer drawConstants(g,256,256);
        bool first=true; size_t failures=0;
        const std::filesystem::path folder=argc>1?argv[1]:"outputs/terrain_validation/splat_length_results";
        std::filesystem::create_directories(folder);
        for(float diagonal:{0.f,.35f})
        {
            std::vector<float> heights(side*side);
            for(UINT z=0;z<side;++z) for(UINT x=0;x<side;++x)
                heights[size_t(z)*side+x]=std::clamp((float(z)-60.25f+(float(x)-64)*diagonal)*50.f,0.f,100.f);
            require(g.BeginFrame({.05f,.05f,.1f,1}),"begin length preparation");
            if(first)
            {
                const uint32_t green=0xff00ff00,black=0;
                g.UploadTexture(color,&green,4); g.UploadTexture(zero,&black,4); g.UploadTexture(selection,&black,1); first=false;
            }
            g.UploadBuffer(heightBuffer,heights.data(),heights.size()*4);
            lengthPipeline.Bind(g); g.BindConstantBuffer(0,lengthConstants);
            g.BindStorageBuffer(1,heightBuffer,BufferAccess::ReadOnly);
            g.BindStorageBuffer(2,lengthBuffer,BufferAccess::ReadWrite);
            g.Dispatch(side/8,side/8);
            g.CopyBufferToTexture(height,heightBuffer,pitch); g.CopyBufferToTexture(length,lengthBuffer,pitch);
            require(g.EndFrame(),"end length preparation"); capture(g);
            auto lengthValues=readTexture(g,length);
            require(*std::max_element(lengthValues.begin(),lengthValues.end())>=50,"steep slope was lost in preparation");
            for(float step:{.5f,1.f,2.f,4.f,8.f}) for(UINT generated:{0u,1u})
            {
                require(g.BeginFrame({.05f,.05f,.1f,1}),"begin cliff draw");
                Constants c{};
                auto world=DirectX::XMMatrixIdentity();
                auto view=DirectX::XMMatrixLookAtLH(DirectX::XMVectorSet(64,50,-10,1),DirectX::XMVectorSet(64,50,100,1),DirectX::XMVectorSet(0,1,0,0));
                DirectX::XMStoreFloat4x4(&c.world,world);
                DirectX::XMStoreFloat4x4(&c.wvp,view*DirectX::XMMatrixOrthographicLH(128,120,300,.1f));
                c.outer=1000; c.viewport={320,240}; c.splat=std::max(8.f,step*2.5f+2); c.scale=1; c.step=step;
                c.mapSize=c.baseSize={side,side}; c.baseStep=c.sourceSpacing=1; c.generated=generated;
                c.gridSize={UINT((side-1)/step)+1,UINT((side-1)/step)+1};
                drawConstants.SetData(&c,sizeof(c)); renderer.terrainPipeline->Bind(g); g.BindConstantBuffer(0,drawConstants);
                Texture2D* textures[]={&height,&color,&selection,&zero,&color,&height,&height,&length,&zero,&zero};
                for(UINT i=0;i<10;++i) g.BindTexture(i+1,*textures[i]);
                g.Draw(4,c.gridSize.x*c.gridSize.y); require(g.EndFrame(),"end cliff draw");
                auto image=capture(g); size_t holes=0;
                // Entire central rectangle lies strictly inside the projected cliff.
                for(UINT y=32;y<208;++y) for(UINT x=48;x<272;++x)
                {
                    const size_t i=(size_t(y)*320+x)*4;
                    holes+=image[i]!=0 || image[i+1]!=255 || image[i+2]!=0;
                }
                std::string name=(diagonal==0?"straight-":"diagonal-")+std::to_string(step)+(generated?"-generated":"-loaded");
                std::ofstream(folder/(name+".rgba"),std::ios::binary).write(reinterpret_cast<const char*>(image.data()),image.size());
                std::cout<<name<<": uncovered="<<holes<<'\n';
                failures+=holes>0;
            }
        }
        checkDebug(info.Get()); DestroyWindow(hwnd);
        require(failures==0,"steep splat surfaces contain uncovered pixels");
        std::cout<<"PASS: steep straight/diagonal walls, sub-texel and coarse lattices, generated/loaded sampling, zero D3D12 errors\n";
        return 0;
    }
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
