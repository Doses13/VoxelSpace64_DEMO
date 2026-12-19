// Run from the repository root with Debug x64 libraries/shaders.
#define NOMINMAX
#include <Windows.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <unordered_set>
#include <stdexcept>
#include <vector>
#define private public
#include "VoxelSpace64/terrainGeneration.h"
#include "sandbox/archipelago.h"
#undef private

using Microsoft::WRL::ComPtr;
void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void waitGPU(ezD3D12::GraphicsContext& g)
{
    const auto value = ++g.m_fenceValue;
    require(SUCCEEDED(g.m_commandQueue->Signal(g.m_fence.Get(), value)) &&
        SUCCEEDED(g.m_fence->SetEventOnCompletion(value, g.m_fenceEvent)) &&
        WaitForSingleObject(g.m_fenceEvent, 30000) == WAIT_OBJECT_0, "GPU wait");
}

// Test-only readback. Production generation never maps its GPU outputs.
std::vector<uint32_t> readTexture(ezD3D12::GraphicsContext& g, const ezD3D12::Texture2D& texture)
{
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    UINT64 bytes = 0;
    auto desc = texture.m_resource->GetDesc();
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
    ComPtr<ID3D12Resource> buffer;
    require(SUCCEEDED(g.m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE,
        &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&buffer))), "readback allocation");
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> commands;
    require(SUCCEEDED(g.m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
        IID_PPV_ARGS(&allocator))), "readback allocator");
    require(SUCCEEDED(g.m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT,
        allocator.Get(), nullptr, IID_PPV_ARGS(&commands))), "readback commands");
    constexpr auto readState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {texture.m_resource.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
        readState, D3D12_RESOURCE_STATE_COPY_SOURCE};
    commands->ResourceBarrier(1, &b);
    D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
    src.pResource = texture.m_resource.Get();
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.pResource = buffer.Get();
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint = fp;
    commands->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
    commands->ResourceBarrier(1, &b);
    require(SUCCEEDED(commands->Close()), "close readback");
    ID3D12CommandList* lists[]{commands.Get()};
    g.m_commandQueue->ExecuteCommandLists(1, lists);
    waitGPU(g);
    void* mapped = nullptr;
    require(SUCCEEDED(buffer->Map(0, nullptr, &mapped)), "readback map");
    std::vector<uint32_t> result(size_t(texture.GetWidth()) * texture.GetHeight());
    for (UINT row = 0; row < texture.GetHeight(); ++row)
    {
        auto* dst=result.data()+size_t(row)*texture.GetWidth();
        const auto* src=static_cast<const uint8_t*>(mapped)+fp.Offset+size_t(row)*fp.Footprint.RowPitch;
        if(texture.GetBytesPerPixel()==1) std::copy_n(src,texture.GetWidth(),dst);
        else std::memcpy(dst,src,size_t(texture.GetWidth())*4);
    }
    buffer->Unmap(0, nullptr);
    return result;
}

std::vector<float> readBuffer(ezD3D12::GraphicsContext& g,ezD3D12::GPUBuffer& source)
{
    D3D12_HEAP_PROPERTIES heap{}; heap.Type=D3D12_HEAP_TYPE_READBACK;
    heap.CreationNodeMask=heap.VisibleNodeMask=1;
    auto desc=source.m_resource->GetDesc(); desc.Flags=D3D12_RESOURCE_FLAG_NONE;
    ComPtr<ID3D12Resource> buffer;
    require(SUCCEEDED(g.m_device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
        D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&buffer))),"detail table readback");
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> commands;
    require(SUCCEEDED(g.m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator))),"table allocator");
    require(SUCCEEDED(g.m_device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&commands))),"table commands");
    D3D12_RESOURCE_BARRIER barrier{}; barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition={source.m_resource.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,source.m_state,D3D12_RESOURCE_STATE_COPY_SOURCE};
    commands->ResourceBarrier(1,&barrier);
    commands->CopyBufferRegion(buffer.Get(),0,source.m_resource.Get(),0,desc.Width);
    std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter); commands->ResourceBarrier(1,&barrier);
    require(SUCCEEDED(commands->Close()),"close table commands");
    ID3D12CommandList* lists[]{commands.Get()}; g.m_commandQueue->ExecuteCommandLists(1,lists); waitGPU(g);
    void* mapped=nullptr; require(SUCCEEDED(buffer->Map(0,nullptr,&mapped)),"table map");
    std::vector<float> result(size_t(desc.Width)/4); std::memcpy(result.data(),mapped,size_t(desc.Width));
    buffer->Unmap(0,nullptr); return result;
}

int main(int argc, char** argv)
{
    try
    {
        VS64::TerrainGenerator generator(12345);
        require(generator.getLOD0SamplesPerSide() == 65536 && generator.getLOD0SampleSpacing() == 1.f/64,
            "default logical resolution/spacing");
        auto invalid = [&](auto operation) {
            bool rejected = false;
            try { operation(); } catch (const std::exception&) { rejected = true; }
            require(rejected, "invalid generator request was accepted");
        };
        invalid([&] { generator.setLOD0SamplesPerSide(0); });
        invalid([&] { generator.setLOD0SamplesPerSide(65000); });
        invalid([&] { generator.setReferenceSize(std::numeric_limits<float>::quiet_NaN()); });
        auto badDepth = generator.getDepthGenerator();
        badDepth.maxIslandRadius = badDepth.islandSpacing;
        invalid([&] { generator.setDepthGenerator(badDepth); });
        badDepth=generator.getDepthGenerator(); badDepth.landCoverage=-.1f;
        invalid([&] { generator.setDepthGenerator(badDepth); });
        badDepth=generator.getDepthGenerator(); badDepth.beachWidth=0;
        invalid([&] { generator.setDepthGenerator(badDepth); });
        badDepth=generator.getDepthGenerator(); badDepth.lakeMinRadius=badDepth.lakeMaxRadius+1;
        invalid([&] { generator.setDepthGenerator(badDepth); });
        badDepth=generator.getDepthGenerator(); badDepth.lakeChance=1.1f;
        invalid([&] { generator.setDepthGenerator(badDepth); });
        badDepth=generator.getDepthGenerator(); badDepth.lakeElevationMax=badDepth.lakeElevationMin;
        invalid([&] { generator.setDepthGenerator(badDepth); });
        auto invalidLayers=generator.getDetailLayers(); invalidLayers[0].tileMeters=0;
        invalid([&] { generator.setDetailLayers(invalidLayers); });
        auto badColor = generator.getColorGenerator();
        badColor.sand.x = std::numeric_limits<float>::infinity();
        invalid([&] { generator.setColorGenerator(badColor); });

        ComPtr<ID3D12Debug> debug;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) debug->EnableDebugLayer();
        auto module = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = module;
        wc.lpszClassName = L"VS64GenerationCheck";
        RegisterClassW(&wc);
        HWND hwnd = CreateWindowW(wc.lpszClassName, L"Generation check", WS_OVERLAPPEDWINDOW,
            0, 0, 128, 128, nullptr, nullptr, module, nullptr);
        ezD3D12::GraphicsContext g;
        require(g.Initialize(hwnd), "graphics initialization");
        g.SetVSync(false);
        ComPtr<ID3D12InfoQueue> info;
        g.m_device.As(&info);
        require(info != nullptr, "D3D12 debug layer required");
        info->ClearStoredMessages();
        VS64::TerrainGenerationPipeline pipeline(g);
        VS64::TerrainGenerationRegion region{-1048576, -1048576, 512, 512, 12};
        invalid([&] { pipeline.Generate(generator, region); }); // No active frame.
        require(g.BeginFrame({0,0,0,1}), "begin generation frame");
        auto first = pipeline.Generate(generator, region);
        auto repeat = pipeline.Generate(generator, region);
        generator.setSeed(98765);
        auto changed = pipeline.Generate(generator, region);
        generator.setSeed(12345);
        const auto defaultDetails=generator.getDetailLayers();
        auto paint = generator.getColorGenerator();
        paint.seabed = paint.sand = paint.grass = paint.rock = paint.snow = paint.dirt = paint.shallow = paint.cliff = {1,0,0,1};
        paint.reliefShading=0; generator.setDetailLayers({});
        paint.variation = 0;
        generator.setColorGenerator(paint);
        auto red = pipeline.Generate(generator, region);
        invalid([&] { pipeline.Generate(generator, {0,0,65536,65536,0}); });
        invalid([&] { pipeline.Generate(generator, {INT32_MAX,0,1,1,0}); });
        require(g.EndFrame(), "end generation frame");
        auto heights = readTexture(g, *first.height);
        auto colors = readTexture(g, *first.color);
        std::unordered_set<uint32_t> terrainRGB;
        for(auto value:colors) terrainRGB.insert(value & 0xffffff);
        require(terrainRGB.size()>256,"terrain was quantized before lighting");
        std::cout<<"Terrain RGB colors: "<<terrainRGB.size()<<'\n';
        require(heights == readTexture(g, *repeat.height) && colors == readTexture(g, *repeat.color),
            "seed/world coordinates are not repeatable");
        require(heights != readTexture(g, *changed.height), "changing the seed did not change the islands");
        require(heights == readTexture(g, *red.height), "color settings changed height generation");
        auto redColors = readTexture(g, *red.color);
        for (uint32_t pixel : redColors) require(pixel == 0xff0000ff, "runtime palette was not passed to color shader");
        size_t land = 0, submerged = 0;
        for (uint32_t bits : heights)
        {
            float h; std::memcpy(&h, &bits, 4);
            require(std::isfinite(h) && h >= generator.getHeightBounds().x && h <= generator.getHeightBounds().y, "height outside expected finite range");
            land += h > 0; submerged += h < 0;
        }
        require(land > 1000 && submerged > 1000, "archipelago lacks land or seabed");
        for (uint32_t pixel : colors) require((pixel >> 24) == 255, "unexpected color alpha");

        // A separate frame and odd-sized neighboring regions exercise padded GPU
        // copies, immutable constants per job, negative coordinates, and borders.
        generator.setColorGenerator({});
        require(g.BeginFrame({0,0,0,1}), "begin neighbor frame");
        auto a = pipeline.Generate(generator, {-16384,-16384,73,49,7});
        auto b = pipeline.Generate(generator, {-16384+72*128,-16384,73,49,7});
        auto coarse = pipeline.Generate(generator, {-16384,-16384,37,25,8});
        auto tallerSettings = generator.getDepthGenerator();
        tallerSettings.islandHeight *= 2;
        generator.setDepthGenerator(tallerSettings);
        auto taller = pipeline.Generate(generator, region);
        // Exercise replacement of an existing shader-readable texture and reject
        // invalid footprints before any commands can reference them.
        ezD3D12::Texture2D copied(g, 3, 2, ezD3D12::TextureFormat::RGBA8_UNorm);
        ezD3D12::GPUBuffer copySource(g, 512), shortSource(g, 4);
        std::array<uint32_t,128> copyPixels{};
        copyPixels[0] = 0xff123456; copyPixels[1] = 0xffabcdef; copyPixels[2] = 0xff010203;
        copyPixels[64] = 0xff112233; copyPixels[65] = 0xff445566; copyPixels[66] = 0xff778899;
        g.UploadBuffer(copySource, copyPixels.data(), sizeof(copyPixels));
        g.CopyBufferToTexture(copied, copySource, 256);
        ezD3D12::Texture2D partial(g,5,4,ezD3D12::TextureFormat::RGBA8_UNorm);
        ezD3D12::Texture2D extracted(g,2,2,ezD3D12::TextureFormat::RGBA8_UNorm);
        std::array<uint32_t,20> blank{}; g.UploadTexture(partial,blank.data(),sizeof(blank));
        g.CopyBufferToTextureRegion(partial,copySource,256,1,2,2,2,1,0);
        g.CopyTextureRegion(extracted,partial,0,0,1,2,2,2);
        invalid([&] {g.CopyTextureRegion(partial,partial,0,0,0,0,1,1);});
        invalid([&] {g.CopyTextureRegion(extracted,partial,0,0,4,3,2,2);});
        invalid([&] {g.CopyBufferToTextureRegion(partial,copySource,256,5,0,1,1);});
        invalid([&] {g.CopyBufferToTextureRegion(partial,shortSource,256,0,0,1,2);});
        invalid([&] { g.CopyBufferToTexture(copied, copySource, 12); });
        invalid([&] { g.CopyBufferToTexture(copied, shortSource, 256); });
        copyPixels[0] = 0xffaabbcc;
        g.UploadBuffer(copySource, copyPixels.data(), sizeof(copyPixels));
        g.CopyBufferToTexture(copied, copySource, 256);
        require(g.EndFrame(), "end neighbor frame");
        require(readTexture(g, copied) == std::vector<uint32_t>{copyPixels[0], copyPixels[1], copyPixels[2],
            copyPixels[64], copyPixels[65], copyPixels[66]}, "GPU texture replacement/padded rows");
        blank[11]=copyPixels[1]; blank[12]=copyPixels[2]; blank[16]=copyPixels[65]; blank[17]=copyPixels[66];
        require(readTexture(g,partial)==std::vector<uint32_t>(blank.begin(),blank.end()),"partial GPU buffer-to-texture copy");
        require(readTexture(g,extracted)==std::vector<uint32_t>{copyPixels[1],copyPixels[2],copyPixels[65],copyPixels[66]},
            "texture-region overlap copy");
        auto ah = readTexture(g, *a.height), bh = readTexture(g, *b.height);
        auto ac = readTexture(g, *a.color), bc = readTexture(g, *b.color);
        auto ch = readTexture(g, *coarse.height);
        for (UINT z = 1; z <= 49; ++z)
        {
            require(ah[size_t(z)*75+73] == bh[size_t(z)*75+1], "height mismatch at common chunk edge");
            require(ac[size_t(z)*75+73] == bc[size_t(z)*75+1], "slope/color mismatch at common chunk edge");
        }
        for (UINT z = 0; z < 25; ++z)
            for (UINT x = 0; x < 37; ++x)
                require(ah[size_t(2*z+1)*75+2*x+1] == ch[size_t(z+1)*39+x+1],
                    "LOD changed height at the same world coordinate");
        require(heights != readTexture(g, *taller.height), "runtime depth settings did not reach shader");
        // Close-up material stamps are world anchored and truly modify both
        // height and color. Test their seams and cache reuse at LOD 0.
        generator.setDepthGenerator({}); generator.setDetailLayers(defaultDetails);
        size_t chosen=0;
        for(size_t i=515;i+515<heights.size();++i)
        {
            float h; std::memcpy(&h,&heights[i],4);
            if(h>20 && h<150) {chosen=i;break;}
        }
        require(chosen!=0,"no terrain point for detail fixture");
        const int32_t fx=region.originX+(int32_t(chosen%514)-1)*4096;
        const int32_t fz=region.originZ+(int32_t(chosen/514)-1)*4096;
        VS64::TerrainGenerationRegion fineRegion{fx,fz,128,128,0};
        require(g.BeginFrame({0,0,0,1}),"begin detail frame");
        auto detailed=pipeline.Generate(generator,fineRegion);
        auto* cachedTable=pipeline.m_detailCaches[0].table.get();
        auto repeated=pipeline.Generate(generator,fineRegion);
        require(cachedTable==pipeline.m_detailCaches[0].table.get(),"unchanged detail table rebuilt");
        auto neighborRegion=fineRegion; neighborRegion.originX+=127;
        auto neighbor=pipeline.Generate(generator,neighborRegion);
        require(g.EndFrame(),"end detail frame");
        auto dh=readTexture(g,*detailed.height),dc=readTexture(g,*detailed.color);
        auto nh=readTexture(g,*neighbor.height),nc=readTexture(g,*neighbor.color);
        require(dh==readTexture(g,*repeated.height) && dc==readTexture(g,*repeated.color),"detail stamps not repeatable");
        for(UINT z=1;z<=128;++z)
        {
            require(dh[size_t(z)*130+128]==nh[size_t(z)*130+1],"detail height seam");
            require(dc[size_t(z)*130+128]==nc[size_t(z)*130+1],"detail color seam");
        }
        auto table=readBuffer(g,*pipeline.m_detailCaches[0].table);
        for(float value:table) require(std::isfinite(value),"non-finite detail library texel");
        // The final 1x1 mip is the average of its 64x64 base tile.
        for(size_t layer=0;layer<defaultDetails.size();++layer) for(size_t channel=0;channel<4;++channel)
        {
            double sum=0;
            for(size_t i=0;i<4096;++i) sum+=table[(layer*5461+i)*4+channel];
            require(std::abs(sum/4096-table[(layer*5461+5460)*4+channel])<.00001,"detail mip mean mismatch");
        }
        require(g.BeginFrame({0,0,0,1}),"begin feature control frame");
        auto noHeight=defaultDetails;
        // Force coverage and slope eligibility in this effect fixture; a random
        // patch may legitimately receive no color stamp under default masks.
        for(auto& layer:noHeight) { layer.coverage=1; layer.slopeMax=1000000; }
        generator.setDetailLayers(noHeight);
        auto forcedDetails=pipeline.Generate(generator,fineRegion);
        for(auto& layer:noHeight) layer.heightStrength=0;
        generator.setDetailLayers(noHeight);
        auto unstampedHeight=pipeline.Generate(generator,fineRegion);
        for(auto& layer:noHeight) layer.colorStrength=0;
        generator.setDetailLayers(noHeight);
        auto unstampedColor=pipeline.Generate(generator,fineRegion);
        auto depth=generator.getDepthGenerator(); depth.landCoverage=.08f; generator.setDepthGenerator(depth);
        auto sparse=pipeline.Generate(generator,region);
        depth.landCoverage=.55f; generator.setDepthGenerator(depth);
        auto dense=pipeline.Generate(generator,region);
        depth.landCoverage=.22f; depth.coveStrength=0; generator.setDepthGenerator(depth);
        auto noCoves=pipeline.Generate(generator,region);
        depth.coveStrength=1; generator.setDepthGenerator(depth);
        auto coves=pipeline.Generate(generator,region);
        depth.coastVariation=0; generator.setDepthGenerator(depth);
        auto uniformCoast=pipeline.Generate(generator,region);
        depth.coastVariation=1;
        depth.landCoverage=.22f; depth.cliffStrength=0; depth.terraceStrength=0; generator.setDepthGenerator(depth);
        auto smooth=pipeline.Generate(generator,region);
        depth.cliffStrength=1; depth.terraceStrength=1; generator.setDepthGenerator(depth);
        auto ledges=pipeline.Generate(generator,region);
        depth.volcanoChance=1; generator.setDepthGenerator(depth);
        auto volcanoes=pipeline.Generate(generator,region);
        depth.landCoverage=0; generator.setDepthGenerator(depth);
        auto ocean=pipeline.Generate(generator,region);
        depth.landCoverage=1; generator.setDepthGenerator(depth);
        auto continent=pipeline.Generate(generator,region);
        require(g.EndFrame(),"end feature control frame");
        require(readTexture(g,*forcedDetails.height)!=readTexture(g,*unstampedHeight.height),"height stamp table had no effect");
        require(readTexture(g,*unstampedHeight.color)!=readTexture(g,*unstampedColor.color),"color stamp table had no effect");
        auto landCount=[](const std::vector<uint32_t>& data) {
            size_t n=0; for(auto bits:data) {float h;std::memcpy(&h,&bits,4);n+=h>0;} return n;
        };
        const size_t sparseLand=landCount(readTexture(g,*sparse.height)),denseLand=landCount(readTexture(g,*dense.height));
        require(denseLand>sparseLand*1.4,"land coverage did not increase land area");
        require(readTexture(g,*noCoves.height)!=readTexture(g,*coves.height),"cove control had no effect");
        require(readTexture(g,*uniformCoast.height)!=readTexture(g,*coves.height),"coast variety had no effect");
        require(readTexture(g,*smooth.height)!=readTexture(g,*ledges.height),"cliff/terrace controls had no effect");
        require(readTexture(g,*ledges.height)!=readTexture(g,*volcanoes.height),"volcano control had no effect");
        require(landCount(readTexture(g,*ocean.height))==0,"zero coverage did not produce ocean");
        require(landCount(readTexture(g,*continent.height))==heights.size(),"full coverage did not produce land");

        // Flat green ground isolates actual height spikes from
        // the landforms. Colors must classify the ground, not the blade slopes.
        VS64::TerrainGenerator surface(12345);
        auto flat=surface.getDepthGenerator();
        flat.landCoverage=1; flat.islandHeight=200;
        flat.hills=flat.detailHeight=flat.ridgeStrength=flat.erosionStrength=0;
        flat.cliffStrength=flat.terraceStrength=flat.volcanoChance=flat.fantasyStrength=flat.macroVariation=0;
        surface.setDepthGenerator(flat); surface.setDetailLayers({});
        VS64::TerrainGenerationRegion surfaceRegion{0,0,256,256,0};
        require(g.BeginFrame({0,0,0,1}),"begin surface feature frame");
        auto grassGround=pipeline.Generate(surface,surfaceRegion);
        auto grassLayer=defaultDetails[0]; grassLayer.coverage=grassLayer.colorStrength=1;
        surface.setDetailLayers({grassLayer});
        auto grassSpikes=pipeline.Generate(surface,surfaceRegion);
        require(g.EndFrame(),"end surface feature frame");
        auto value=[](uint32_t bits) {float h;std::memcpy(&h,&bits,4);return h;};
        auto gh=readTexture(g,*grassGround.height),gs=readTexture(g,*grassSpikes.height);
        auto gc=readTexture(g,*grassSpikes.color);
        size_t peaks=0,low=0,greenPeaks=0; float maximumSpike=0;
        for(size_t i=0;i<gs.size();++i)
        {
            const float delta=value(gs[i])-value(gh[i]);
            maximumSpike=std::max(maximumSpike,delta); peaks+=delta>.15f; low+=delta<.03f;
            greenPeaks+=delta>.15f && ((gc[i]>>8)&255)>(gc[i]&255);
        }
        require(maximumSpike>.25f && peaks>100 && low>gs.size()/2,"grass lacks sparse tall height spikes");
        require(greenPeaks>peaks*.95,"grass spikes were misclassified as rock");

        // A 2m coastal probe covers the small island in front of the starter
        // camera. Compare broad gentle beaches and flood-fill a shore-to-inland
        // route allowing at most 0.35m rise per meter in either direction.
        VS64::TerrainGenerator coastGenerator(12345); coastGenerator.setDetailLayers({});
        VS64::TerrainGenerationRegion coastRegion{163840,0,1024,1024,7};
        require(g.BeginFrame({0,0,0,1}),"begin coast frame");
        auto coastTile=pipeline.Generate(coastGenerator,coastRegion);
        auto coastSettings=coastGenerator.getDepthGenerator(); coastSettings.coveStrength=0;
        coastGenerator.setDepthGenerator(coastSettings);
        auto cliffTile=pipeline.Generate(coastGenerator,coastRegion);
        require(g.EndFrame(),"end coast frame");
        auto coastHeight=readTexture(g,*coastTile.height),cliffHeight=readTexture(g,*cliffTile.height);
        auto coastColor=readTexture(g,*coastTile.color);
        auto beachSamples=[&](const std::vector<uint32_t>& data) {
            size_t count=0; constexpr size_t side=1026;
            for(size_t y=1;y+1<side;++y) for(size_t x=1;x+1<side;++x)
            {
                const size_t i=y*side+x; float h=value(data[i]);
                float slope=std::max(std::abs(value(data[i+1])-value(data[i-1])),
                    std::abs(value(data[i+side])-value(data[i-side])))*.25f;
                count+=h>0 && h<4 && slope<.15f;
            }
            return count;
        };
        const size_t beach=beachSamples(coastHeight),withoutCoves=beachSamples(cliffHeight);
        require(beach>withoutCoves*1.3,"coves did not create broad gentle beaches");
        std::vector<unsigned char> visited(coastHeight.size(),0); std::vector<size_t> queue;
        for(size_t y=1;y<1025;++y) for(size_t x=1;x<1025;++x)
        {
            size_t i=y*1026+x; float h=value(coastHeight[i]);
            if(h>=0 && h<.3f) {visited[i]=1;queue.push_back(i);}
        }
        size_t inlandReachable=0;
        for(size_t at=0;at<queue.size();++at)
        {
            size_t i=queue[at]; float h=value(coastHeight[i]);
            inlandReachable+=h>25;
            for(int offset:{-1,1,-1026,1026})
            {
                size_t n=size_t(int64_t(i)+offset);
                if(n>=coastHeight.size() || n%1026==0 || n%1026==1025 || n/1026==0 || n/1026==1025 || visited[n]) continue;
                float next=value(coastHeight[n]);
                if(next>=0 && std::abs(next-h)<=.7f) {visited[n]=1;queue.push_back(n);}
            }
        }
        require(inlandReachable>1000,"no gentle route from shore to inland terrain");
        std::cout<<"Surface features: grass max="<<maximumSpike<<"m, green peaks="<<greenPeaks<<'/'<<peaks
            <<", gentle beach samples="<<beach<<" vs "<<withoutCoves
            <<", inland reachable="<<inlandReachable<<'\n';
        // The sandbox's geographic settings retain centimeter detail spacing.
        // Measure connected land/water bodies in a seeded 128km survey on GPU.
        VS64::TerrainGenerator large(12345); auto largeSettings=large.getDepthGenerator();
        largeSettings.landCoverage=.1f; largeSettings.islandSpacing=65536;
        largeSettings.chainLength=48000; largeSettings.minIslandRadius=120;
        largeSettings.maxIslandRadius=10000; largeSettings.islandHeight=2400;
        largeSettings.heightSizePower=.75f; largeSettings.erosionScale=900;
        large.setDepthGenerator(largeSettings); large.setDetailLayers({});
        require(large.getLOD0SampleSpacing()==1.f/64,"geographic scaling changed detail resolution");
        const VS64::TerrainGenerationRegion largeRegion{-4194304,-4194304,2048,2048,12};
        require(g.BeginFrame({0,0,0,1}),"begin large-island survey");
        auto largeTile=pipeline.Generate(large,largeRegion);
        require(g.EndFrame(),"end large-island survey");
        auto largeH=readTexture(g,*largeTile.height),largeW=readTexture(g,*largeTile.water);
        auto largeC=readTexture(g,*largeTile.color);
        constexpr size_t largeSide=2050;
        size_t lakeProbe=0,largestLakeProbe=0; float peakHeight=0;
        for(size_t i=0;i<largeH.size();++i)
        {
            float h=value(largeH[i]),w=value(largeW[i]); peakHeight=std::max(peakHeight,h);
            require(std::isfinite(h) && std::isfinite(w),"nonfinite large-island height/water");
            require(h>=large.getHeightBounds().x && h<=large.getHeightBounds().y,"large-island height outside bounds");
            if(w>10 && h<w) lakeProbe=i;
        }
        auto bodySpan=[&](bool lakes) {
            std::vector<unsigned char> seen(largeH.size()); std::vector<size_t> body;
            float largest=0; size_t bodies=0,smallBodies=0;
            auto inside=[&](size_t i) {return lakes ? value(largeW[i])>10 && value(largeH[i])<value(largeW[i]) : value(largeH[i])>0;};
            for(size_t i=0;i<largeH.size();++i)
            {
                if(seen[i] || !inside(i)) continue;
                seen[i]=1; body.assign(1,i);
                size_t minX=i%largeSide,maxX=minX,minZ=i/largeSide,maxZ=minZ;
                float lowWater=value(largeW[i]),highWater=lowWater;
                for(size_t at=0;at<body.size();++at)
                {
                    size_t n=body[at],x=n%largeSide,z=n/largeSide;
                    minX=std::min(minX,x); maxX=std::max(maxX,x); minZ=std::min(minZ,z); maxZ=std::max(maxZ,z);
                    lowWater=std::min(lowWater,value(largeW[n])); highWater=std::max(highWater,value(largeW[n]));
                    for(int offset:{-1,1,-int(largeSide),int(largeSide)})
                    {
                        if((offset==-1 && !x) || (offset==1 && x+1==largeSide) || (offset<0 && n<size_t(-offset))) continue;
                        size_t next=size_t(int64_t(n)+offset);
                        if(next>=seen.size() || seen[next] || !inside(next)) continue;
                        seen[next]=1; body.push_back(next);
                    }
                }
                float span=float(std::max(maxX-minX+1,maxZ-minZ+1))*64;
                if(span>largest) {largest=span; if(lakes) largestLakeProbe=body[body.size()/2];}
                ++bodies; smallBodies+=span<1000;
                if(lakes) require(highWater==lowWater,"lake water is not a flat plane");
            }
            std::cout<<(lakes?"Lakes":"Islands")<<": bodies="<<bodies<<", under 1km="<<smallBodies<<", largest axis span="<<largest<<"m\n";
            return largest;
        };
        const float islandSpan=bodySpan(false),lakeSpan=bodySpan(true);
        require(islandSpan>10000 && peakHeight>1000,"large islands or matching mountain relief missing");
        require(lakeProbe && lakeSpan>=1000,"missing elevated or kilometer-wide lakes");
        // At a lake, water must remain identical across neighbors, source LODs,
        // camera-driven cache strips and a fresh generation of that same area.
        const int32_t probeX=largeRegion.originX+(int32_t(largestLakeProbe%largeSide)-1)*4096;
        const int32_t probeZ=largeRegion.originZ+(int32_t(largestLakeProbe/largeSide)-1)*4096;
        VS64::TerrainGenerationRegion lakeRegion{probeX,probeZ,73,49,5};
        require(g.BeginFrame({0,0,0,1}),"begin local lake check");
        auto lakeCache=pipeline.Generate(large,lakeRegion);
        auto lakeNeighbor=pipeline.Generate(large,{probeX+72*32,probeZ,73,49,5});
        auto lakeCoarse=pipeline.Generate(large,{probeX,probeZ,37,25,6});
        require(g.EndFrame(),"end local lake check");
        auto lakeW=readTexture(g,*lakeCache.water),neighborW=readTexture(g,*lakeNeighbor.water),coarseW=readTexture(g,*lakeCoarse.water);
        require(lakeW[76]==largeW[largestLakeProbe],"water differs between common coarse/fine world coordinates");
        for(size_t z=1;z<=49;++z) require(lakeW[z*75+73]==neighborW[z*75+1],"lake chunk seam");
        for(size_t z=0;z<25;++z) for(size_t x=0;x<37;++x)
            require(lakeW[(1+z*2)*75+1+x*2]==coarseW[(1+z)*39+1+x],"lake source LOD mismatch");
        for(auto delta:std::vector<std::pair<int,int>>{{17,-9},{-23,11},{4,5}})
        {
            lakeRegion.originX+=delta.first*32; lakeRegion.originZ+=delta.second*32;
            require(g.BeginFrame({0,0,0,1}),"begin moving lake check");
            pipeline.Update(large,lakeCache,lakeRegion); auto fresh=pipeline.Generate(large,lakeRegion);
            require(g.EndFrame(),"end moving lake check");
            require(readTexture(g,*lakeCache.water)==readTexture(g,*fresh.water),"incremental lake water mismatch");
            require(readTexture(g,*lakeCache.height)==readTexture(g,*fresh.height),"incremental lake bed mismatch");
            require(readTexture(g,*lakeCache.color)==readTexture(g,*fresh.color),"incremental lake color mismatch");
        }
        auto noLakes=largeSettings; noLakes.lakeChance=0;
        large.setDepthGenerator(noLakes);
        require(g.BeginFrame({0,0,0,1}),"begin lake disable refresh");
        pipeline.Update(large,lakeCache,lakeRegion);
        require(g.EndFrame(),"end lake disable refresh");
        for(uint32_t bits:readTexture(g,*lakeCache.water)) require(value(bits)==noLakes.seaLevel,"disabling lakes left stale water in the cache");
        large.setDepthGenerator(largeSettings);
        if(argc>1)
        {
            std::filesystem::path folder(argv[1]); std::filesystem::create_directories(folder);
            std::ofstream(folder/"large_height.f32",std::ios::binary).write(reinterpret_cast<const char*>(largeH.data()),largeH.size()*4);
            std::ofstream(folder/"large_water.f32",std::ios::binary).write(reinterpret_cast<const char*>(largeW.data()),largeW.size()*4);
            std::ofstream(folder/"large_color.rgba",std::ios::binary).write(reinterpret_cast<const char*>(largeC.data()),largeC.size()*4);
            std::ofstream(folder/"large_region.txt")<<"2050 2050\nseed=12345, interior origin=(-65536,-65536)m, spacing=64m, 1-texel border\n"
                <<"largest land span="<<islandSpan<<"m, largest lake span="<<lakeSpan<<"m, peak="<<peakHeight<<"m\n"
                <<"lake probe="<<probeX/64.f<<","<<probeZ/64.f<<"m, water="<<value(largeW[largestLakeProbe])<<"m\n";
        }
        // Incremental strips must exactly match fresh generation, including
        // cache borders and the composed slope stencils used for splat lengths.
        VS64::TerrainGenerator streamed(12345);
        VS64::TerrainGenerationRegion walking{fineRegion.originX,fineRegion.originZ,73,49,0};
        require(g.BeginFrame({0,0,0,1}),"begin streaming initialization");
        auto cache=pipeline.Generate(streamed,walking);
        require(g.EndFrame(),"end streaming initialization");
        auto compare=[&](const VS64::GeneratedTerrainTile& fresh) {
            require(readTexture(g,*cache.height)==readTexture(g,*fresh.height),"incremental height differs from full generation");
            require(readTexture(g,*cache.color)==readTexture(g,*fresh.color),"incremental color differs from full generation");
            require(readTexture(g,*cache.length)==readTexture(g,*fresh.length),"incremental length differs from full generation");
            require(readTexture(g,*cache.water)==readTexture(g,*fresh.water),"incremental water differs from full generation");
        };
        for(auto delta:std::vector<std::pair<int,int>>{{17,0},{-5,13},{0,-21},{1,1},{-47,-2},{180,190},{0,0}})
        {
            walking.originX+=delta.first; walking.originZ+=delta.second;
            require(g.BeginFrame({0,0,0,1}),"begin incremental frame");
            auto* scratch=pipeline.m_heights.get(); const auto work=pipeline.m_generatedSamples;
            pipeline.Update(streamed,cache,walking);
            const auto cost=pipeline.m_generatedSamples-work;
            require(pipeline.m_heights.get()==scratch,"streaming recreated scratch buffers");
            if(delta.first==17 && delta.second==0) require(cost<75*51/2,"single exposed strip regenerated a whole region");
            if(!delta.first && !delta.second) require(cost==0,"stationary cache regenerated terrain");
            auto fresh=pipeline.Generate(streamed,walking);
            require(g.EndFrame(),"end incremental frame"); compare(fresh);
        }
        require(g.BeginFrame({0,0,0,1}),"begin revision refresh");
        streamed.setSeed(6789); pipeline.Update(streamed,cache,walking);
        auto refreshed=pipeline.Generate(streamed,walking);
        require(g.EndFrame(),"end revision refresh"); compare(refreshed);
        // Several frames in flight exercise the reusable constant pages and
        // alternating output textures without a diagnostic wait between frames.
        for(int frame=0;frame<10;++frame)
        {
            ++walking.originX; --walking.originZ;
            require(g.BeginFrame({0,0,0,1}),"begin queued movement frame");
            pipeline.Update(streamed,cache,walking);
            require(g.EndFrame(),"end queued movement frame");
        }
        require(g.BeginFrame({0,0,0,1}),"begin queued reference");
        auto queued=pipeline.Generate(streamed,walking);
        require(g.EndFrame(),"end queued reference"); compare(queued);
        walking.lod=2; walking.width=91; walking.height=37;
        for(auto delta:std::vector<std::pair<int,int>>{{0,0},{16,-24},{-12,8},{1,0}})
        {
            walking.originX+=delta.first; walking.originZ+=delta.second;
            require(g.BeginFrame({0,0,0,1}),"begin coarse incremental frame");
            pipeline.Update(streamed,cache,walking);
            auto fresh=pipeline.Generate(streamed,walking);
            require(g.EndFrame(),"end coarse incremental frame"); compare(fresh);
        }
        std::cout<<"PASS: incremental height/color/length/water matches full generation, signed/diagonal strips, "
            "teleports, revisions, no-op, size/LOD changes, queued frames, scratch reuse\n";
        if (argc > 1)
        {
            const std::filesystem::path folder(argv[1]);
            std::filesystem::create_directories(folder);
            std::ofstream(folder/"height.f32", std::ios::binary).write(
                reinterpret_cast<const char*>(heights.data()), heights.size()*4);
            std::ofstream(folder/"color.rgba", std::ios::binary).write(
                reinterpret_cast<const char*>(colors.data()), colors.size()*4);
            std::ofstream(folder/"region.txt") << "514 514\nseed=12345, origin=(-16384,-16384)m, spacing=64m, 1-texel border\n";
            std::ofstream(folder/"detail_table.f32",std::ios::binary).write(reinterpret_cast<const char*>(table.data()),table.size()*4);
            std::ofstream(folder/"detail_height.f32",std::ios::binary).write(reinterpret_cast<const char*>(dh.data()),dh.size()*4);
            std::ofstream(folder/"detail_color.rgba",std::ios::binary).write(reinterpret_cast<const char*>(dc.data()),dc.size()*4);
            std::ofstream(folder/"coast_height.f32",std::ios::binary).write(reinterpret_cast<const char*>(coastHeight.data()),coastHeight.size()*4);
            std::ofstream(folder/"coast_color.rgba",std::ios::binary).write(reinterpret_cast<const char*>(coastColor.data()),coastColor.size()*4);
            std::ofstream(folder/"grass_height.f32",std::ios::binary).write(reinterpret_cast<const char*>(gs.data()),gs.size()*4);
            std::ofstream(folder/"grass_color.rgba",std::ios::binary).write(reinterpret_cast<const char*>(gc.data()),gc.size()*4);
        }
        // Use the game preset so a missing or unreachable habitat is visible
        // even when the current camera looks straight at another biome.
        VS64::VoxelTerrain archipelago;
        ConfigureArchipelago(archipelago);
        const auto& islands=*archipelago.getGenerator();
        require(!islands.getDepthGenerator().coastalShelves && !islands.getDepthGenerator().pillarKarst,
            "sandbox must use a single terrain surface");
        VS64::TerrainGenerationRegion district{-49800*64,15800*64,768,768,7};
        require(g.BeginFrame({0,0,0,1}),"begin canopy generation");
        auto ground=pipeline.Generate(islands,district);
        district.canopy=true;
        auto forest=pipeline.Generate(islands,district);
        require(g.EndFrame(),"end canopy generation");
        require(readTexture(g,*ground.height)==readTexture(g,*forest.height),"canopy changed ground heights");
        auto vegetation=readTexture(g,*forest.color);
        size_t crowns=0;
        for(auto rgba:vegetation) if((rgba>>24)>80) ++crowns;
        require(crowns>1000,"missing forest canopy");
        district.originX+=17*128; district.originZ-=9*128;
        require(g.BeginFrame({0,0,0,1}),"begin canopy scroll");
        pipeline.Update(islands,forest,district);
        auto reference=pipeline.Generate(islands,district);
        require(g.EndFrame(),"end canopy scroll");
        require(readTexture(g,*forest.color)==readTexture(g,*reference.color),"canopy strip seam");
        std::cout<<"Forest samples above 10 m: "<<crowns<<'\n';
        // At half-metre spacing the same river crosses both sides of
        // a steep step. Count adjacent wet samples, excluding bank edges.
        VS64::TerrainGenerationRegion reach{-45728*64,20500*64,256,256,5};
        require(g.BeginFrame({0,0,0,1}),"begin river generation");
        auto river=pipeline.Generate(islands,reach);
        require(g.EndFrame(),"end river generation");
        const auto beds=readTexture(g,*river.height), stages=readTexture(g,*river.water);
        size_t falls=0,flow=0;
        for(size_t i=258;i<stages.size();++i)
        {
            float a=value(stages[i-258]),b=value(stages[i]);
            if(b<1 || value(beds[i])>=b || value(beds[i-258])>=a) continue;
            if(a-b>1.5f) ++falls;
            if(a-b>.01f && a-b<.15f) ++flow;
        }
        require(falls>24 && flow>500,"missing waterfall or flowing channel");
        std::cout<<"River samples: "<<flow<<", cascade: "<<falls<<'\n';
        // Trace wet neighbours from a head lake to the sea on each
        // side of the island. Allow 1 cm of floating-point stage noise.
        auto drainage=[&](int x,int z,int sx,int sz,bool fork) {
            constexpr int side=1538; // 1 sample gutter, 2 m per sample
            VS64::TerrainGenerationRegion area{x*64,z*64,side-2,side-2,7};
            require(g.BeginFrame({0,0,0,1}),"begin drainage survey");
            auto tile=pipeline.Generate(islands,area);
            require(g.EndFrame(),"end drainage survey");
            const auto bed=readTexture(g,*tile.height), stage=readTexture(g,*tile.water);
            auto index=[&](int a,int b) { return (1+(b-z)/2)*side+1+(a-x)/2; };
            auto trace=[&](int source,bool outlet) {
                require(value(stage[source])>0 && value(bed[source])<value(stage[source]),"missing source lake");
                std::vector<bool> seen(stage.size());
                std::vector<int> pending{source};
                seen[source]=true;
                bool sea=false;
                for(size_t k=0;k<pending.size();++k)
                {
                    int i=pending[k];
                    if(value(stage[i])==0 && value(bed[i])<-12) {sea=true;continue;}
                    if(i<side || i>=side*(side-1) || i%side==0 || i%side==side-1) continue;
                    for(int dz=-1;dz<=1;++dz) for(int dx=-1;dx<=1;++dx)
                    {
                        int j=i+dz*side+dx;
                        if(seen[j] || value(stage[j])<=value(bed[j]) || value(stage[j])>value(stage[i])+.01f) continue;
                        seen[j]=true;
                        pending.push_back(j);
                    }
                }
                require(sea==outlet,"unexpected outlet or interrupted downhill flow");
                return seen;
            };
            auto wet=trace(index(sx,sz),true);
            if(fork)
            {
                int overflow=index(-43528,18714);
                require(wet[index(-43598,19296)] && wet[overflow],"branch or through-lake disconnected");
                trace(overflow,false);
            }
        };
        drainage(-45000,17800,-44210,19818,true);
        drainage(-47500,19500,-45506,20150,false);
        std::cout<<"PASS: two head lakes reach the ocean, through-lake and closed overflow connected\n";

        VS64::TerrainGenerator smoothBeach(islands.getSeed());
        smoothBeach.setDepthGenerator(islands.getDepthGenerator());
        smoothBeach.setColorGenerator(islands.getColorGenerator());
        smoothBeach.setDetailLayers({});
        VS64::TerrainGenerationRegion swashRegion{-48142*64,14716*64,512,512,2};
        require(g.BeginFrame({0,0,0,1}),"begin swash test");
        auto stampedBeach=pipeline.Generate(islands,swashRegion);
        auto bareBeach=pipeline.Generate(smoothBeach,swashRegion);
        require(g.EndFrame(),"end swash test");
        const auto sand=readTexture(g,*stampedBeach.height), baseSand=readTexture(g,*bareBeach.height);
        size_t damp=0;
        for(size_t i=0;i<sand.size();++i)
        {
            if(value(baseSand[i])<=0 || value(baseSand[i])>.05f) continue;
            require(sand[i]==baseSand[i],"height stamp displaced wet sand");
            ++damp;
        }
        require(damp>500,"missing swash zone");
        std::cout<<"Undisplaced wet sand samples: "<<damp<<'\n';
        std::array<size_t,11> habitatCounts{};
        for(auto region : {VS64::TerrainGenerationRegion{-4194304,-4194304,1536,1536,13},
                           VS64::TerrainGenerationRegion{-54000*64,11000*64,1536,1536,10}})
        {
            require(g.BeginFrame({0,0,0,1}),"begin habitat survey");
            auto survey=pipeline.Generate(islands,region);
            require(g.EndFrame(),"end habitat survey");
            auto colors=readTexture(g,*survey.color);
            auto heights=readTexture(g,*survey.height);
            auto water=readTexture(g,*survey.water);
            auto bounds=islands.getHeightBounds();
            for(size_t i=0;i<colors.size();++i)
            {
                uint32_t id=colors[i]>>24;
                require(id<habitatCounts.size(),"invalid habitat ID");
                ++habitatCounts[id];
                float h=value(heights[i]), level=value(water[i]);
                require(h>=bounds.x && h<=bounds.y && std::isfinite(level),"invalid archipelago elevation");
                if(id==5) require(level>0,"lake margin outside an inland basin");
                if(id==4) require(level==0,"mangrove on a lake");
                if(id==10) require(h>1200,"summit in lowlands");
            }
        }
        std::cout<<"Habitats (water, B01 to B10):";
        for(auto count:habitatCounts)
        {
            require(count>0,"seeded archipelago missing a habitat");
            std::cout<<' '<<count;
        }
        std::cout<<'\n';
        for (UINT64 i = 0; i < info->GetNumStoredMessages(); ++i)
        {
            SIZE_T bytes = 0;
            info->GetMessage(i, nullptr, &bytes);
            std::vector<char> storage(bytes);
            auto* message = reinterpret_cast<D3D12_MESSAGE*>(storage.data());
            info->GetMessage(i, message, &bytes);
            if (message->Severity <= D3D12_MESSAGE_SEVERITY_ERROR)
            {
                std::cerr << message->pDescription << '\n';
                throw std::runtime_error("D3D12 validation error");
            }
        }
        waitGPU(g);
        std::cout << "PASS: GPU height/color generation; repeatable seed, runtime settings, neighboring chunks, LOD coordinates, "
                     "padded texture copies, detail height/color stamps and mip means, coverage controls, zero D3D12 errors. Land samples=" << land
                  << " sparse=" << sparseLand << " dense=" << denseLand << '\n';
        DestroyWindow(hwnd);
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
