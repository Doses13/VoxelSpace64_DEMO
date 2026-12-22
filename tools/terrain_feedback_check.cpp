// Reuse the diagnostic-only readback helpers; no native graphics calls are
// introduced into VS64. The legacy diagnostic entry point is not executed.
#define main UnusedGenerationCheck
#include "terrain_validation/generation_check.cpp"
#undef main
#include "sandbox/archipelagoV2.h"
#define private public
#include "VoxelSpace64/renderer.h"
#include "VoxelSpace64/voxelTerrain.h"
#include "VoxelSpace64/cameraController.h"
#undef private
#include "VoxelSpace64/floraModels.h"
#include <algorithm>
#include <bit>
#include <numeric>

std::shared_ptr<VS64::BaseHeightMap> planeMap(VS64::ChunkCoordinate chunk,uint64_t revision,float dx,float dz,float level,uint64_t version=0)
{
    using Map=VS64::BaseHeightMap;
    std::vector<float> samples(Map::SampleCount);
    for(uint32_t z=0;z<Map::Stride;++z) for(uint32_t x=0;x<Map::Stride;++x)
        samples[size_t(z)*Map::Stride+x]=float((double(chunk.x)*1024+x)*dx+(double(chunk.z)*1024+z)*dz+level);
    return std::make_shared<Map>(chunk,revision,std::move(samples),version);
}
void publish(VS64::TerrainHeightCache& cache,VS64::ChunkCoordinate chunk,float dx=0,float dz=0,float level=5)
{
    require(cache.requestChunk(chunk),"request fixture map");
    auto request=cache.acquire();require(request && request->chunk==chunk,"fixture map scheduling");
    cache.complete(*request,planeMap(chunk,request->revision,dx,dz,level,request->token));
}
void cacheChecks()
{
    VS64::TerrainHeightCache cache;cache.setMaxMaps(3);
    publish(cache,{-1,-1},.25f,.5f,100);
    auto value=cache.sample(-.25,-.75);require(value.has_value(),"negative interpolated query");
    require(std::abs(value->height-(100-.25*.25-.75*.5))<1.e-5,"bilinear interpolation");
    require(value->gradient.x==.25f && value->gradient.y==.5f,"interpolated gradient");
    auto retained=cache.getMap({-1,-1});require(retained->getRow(0).size()==1024,"base map resolution");
    require(cache.isCurrent(*retained),"fresh snapshot version");
    publish(cache,{0,-1},.25f,.5f,100);
    require(retained->sample(1024,10.5).height==cache.getMap({0,-1})->sample(0,10.5).height,"map interpolation border seam");
    cache.invalidateChunk({0,-1});require(!cache.sample(-.25,-.75),"invalidated neighbor border stayed fresh");
    require(!cache.isCurrent(*retained),"old snapshot incorrectly reported current");
    require(cache.getMap({-1,-1},true)==retained,"explicit stale snapshot unavailable");
    auto stale=cache.acquire();require(stale.has_value(),"stale request missing");
    cache.setSourceRevision(2);cache.complete(*stale,planeMap(stale->chunk,stale->revision,0,0,900));
    require(!cache.getMap(stale->chunk),"old in-flight result replaced a newer revision");
    VS64::TerrainHeightCache bounded;bounded.setMaxMaps(2);
    publish(bounded,{0,0});publish(bounded,{1,0});publish(bounded,{2,0});
    require(!bounded.getMap({0,0}) && bounded.getStatistics().bytes<=2*VS64::BaseHeightMap::SampleCount*4,"LRU memory bound");
    bounded.requestAround(10000,-10000);require(bounded.getStatistics().maps<=2,"prefetch exceeded capacity");
    VS64::TerrainHeightCache general;
    general.requestChunk({99,99});general.requestAround(0,0);
    auto explicitRequest=general.acquire();require(explicitRequest && explicitRequest->chunk==VS64::ChunkCoordinate{99,99},"prefetch starved an explicit consumer");
    VS64::TerrainHeightCache failed;failed.setMaxMaps(1);failed.requestChunk({99,99});auto bad=failed.acquire();failed.fail(*bad);
    failed.requestAround(0,0);auto retry=failed.acquire();require(retry && retry->chunk==VS64::ChunkCoordinate{0,0},"failed requests poisoned cache capacity");
    require(retained->sample(1024,10.5).gradient.x==.25f,"retained immutable snapshot changed");
    std::cout<<"PASS: 1024 base maps, interpolation/borders, negative coordinates, LRU, explicit requests, staleness, old-result rejection\n";
}
void walkChecks(HWND window)
{
    VS64::InputSystem input;require(input.Initialize(window),"walking input");LRESULT result=0;
    input.ProcessWindowMessage(WM_SETFOCUS,0,0,result);
    auto key=[&](VS64::Key key,bool down) {input.ProcessWindowMessage(down?WM_KEYDOWN:WM_KEYUP,WPARAM(key),0,result);input.BeginFrame();};
    VS64::VoxelTerrain terrain;terrain.setSize(4,4);terrain.setTiling(true);terrain.m_heightmap.assign(16,10);
    VS64::Camera camera;camera.transform.SetWorldPosition(1,100,1);
    VS64::CameraController controller;controller.SetWalkingTerrain(&terrain);controller.ToggleTravelMode();
    controller.Update(camera,input.State(),.1f);
    require(controller.IsGroundReady() && camera.transform.position.y==7,"walking eye height");
    key(VS64::Key::Space,true);controller.Update(camera,input.State(),.1f);
    require(camera.transform.position.y>7.15f,"jump failed");key(VS64::Key::Space,false);
    for(int i=0;i<15;++i)controller.Update(camera,input.State(),.1f);
    require(std::abs(camera.transform.position.y-7)<.001f,"jump did not land");
    key(VS64::Key::Shift,true);
    for(int i=0;i<5;++i)controller.Update(camera,input.State(),.1f);
    require(std::abs(camera.transform.position.y-6.1f)<.01f,"crouch height");
    key(VS64::Key::Shift,false);
    for(size_t z=0;z<4;++z)for(size_t x=0;x<4;++x)terrain.m_heightmap[z*4+x]=uint8_t(x*10);
    camera.transform.SetWorldPosition(1,100,1);key(VS64::Key::D,true);
    controller.Update(camera,input.State(),.1f);require(camera.transform.position.x==1,"steep uphill was not blocked");
    controller.limitWalkSlope=false;controller.Update(camera,input.State(),.1f);
    require(camera.transform.position.x>1.05f && camera.transform.position.x<1.15f,"slope limit toggle had no effect");
    controller.limitWalkSlope=true;key(VS64::Key::D,false);key(VS64::Key::A,true);
    const float high=camera.transform.position.x;controller.Update(camera,input.State(),.1f);
    require(camera.transform.position.x<high,"downhill movement blocked");key(VS64::Key::A,false);
    key(VS64::Key::W,true);const float before=camera.transform.position.z;controller.Update(camera,input.State(),.1f);
    require(camera.transform.position.z>before,"contour movement blocked");key(VS64::Key::W,false);
    terrain.m_heightmap.assign(16,10);camera.transform.SetWorldPosition(1023.99,100,1);
    key(VS64::Key::D,true);controller.Update(camera,input.State(),.1f);
    require(camera.getCurrentChunk().x==1 && std::abs(camera.transform.position.y-7)<.02f,"walking chunk crossing");key(VS64::Key::D,false);
    // A trunk 1 m ahead stops the body one combined radius short.
    terrain.setFlora(true);
    camera.transform.SetWorldPosition(1,7,1);
    terrain.m_walker.origin=camera.transform.GetWorldPosition();
    terrain.m_walker.stems={{{0,-1,1},{0,3,1},.2f}};
    key(VS64::Key::W,true);
    for(int i=0;i<15;++i) controller.Update(camera,input.State(),.1f);
    require(std::abs(camera.transform.position.z-1.5f)<.01f,"walked through trunk");
    key(VS64::Key::W,false);
    terrain.setFlora(false);
    controller.bobAmplitude=0;
    controller.ToggleMovementMode();require(controller.mode==VS64::CameraMovementMode::CameraUp,"Tab mode regression");
    controller.ToggleTravelMode();key(VS64::Key::Space,true);controller.Update(camera,input.State(),.1f);
    require(camera.transform.position.y>7,"fly mode did not restore vertical movement");key(VS64::Key::Space,false);
    auto generator=std::make_shared<VS64::TerrainGenerator>();terrain.setGenerator(generator);
    camera.transform.SetWorldPosition(10,90,10);controller.ToggleTravelMode();key(VS64::Key::D,true);
    controller.Update(camera,input.State(),.1f);
    require(!controller.IsGroundReady() && camera.transform.position.x==10 && camera.transform.position.y==90,"missing map did not freeze walking safely");
    auto& cache=generator->getBaseMapCache();publish(cache,{0,0},0,0,30);
    controller.Update(camera,input.State(),.1f);require(camera.transform.position.y==32,"walking did not resume on a completed map");
    cache.invalidateChunk({0,0});const auto old=camera.transform.GetWorldPosition();controller.Update(camera,input.State(),.1f);
    require(!controller.IsGroundReady() && camera.transform.GetWorldPosition().Difference(old).x==0,"walking used stale terrain");
    publish(cache,{0,0},0,0,50);controller.Update(camera,input.State(),.1f);require(camera.transform.position.y==52,"walking missed a refreshed map");
    terrain.transform.SetWorldPosition({{1000000000000000LL,-7},{10,10,20}});terrain.transform.scale={2,3,2};terrain.transform.rotation.y=DirectX::XM_PIDIV2;
    auto query=terrain.transform.GetWorldPosition();query.local.x+=2;query.local.z-=2;query.Normalize();
    auto ground=terrain.sampleGround(query);require(ground && ground->position.local.y==160,"chunk/scale/yaw ground query");
    terrain.transform.rotation.x=.1f;require(!terrain.sampleGround(query),"tilted heightfield was silently treated as upright");
    input.Shutdown();std::cout<<"PASS: walk/fly, jump, crouch, stem collision, eye height, uphill/downhill/contour, slope toggle, chunks, missing/stale maps, transformed queries\n";
}
void leafRigChecks()
{
    using namespace VS64::FloraModels;
    for(int form=0;form<3;++form)
    {
        Builder mesh;
        mesh.form=form;
        mesh.Pineapple();
        mesh.Banana();
        mesh.Mango();
        mesh.Palm(false);
        mesh.Monstera();
        bool rind=false,split=false;
        for(size_t i=0;i<mesh.vertices.size();++i)
        {
            const auto& v=mesh.vertices[i];
            const int tile=int(v.uv.x*float(Count));
            if(tile==Rind || tile==MangoSkin || tile==Peel || tile==Bark || tile==Wood)
                require(v.bend.x==0,"fruit or wood bound to a moving leaf");
            rind|=tile==Rind;
            split|=tile==SwissCheese && v.bend.y>0;
            const auto first=mesh.vertices[i-i%3].bend;
            require(first.x==v.bend.x && first.y==v.bend.y,"triangle spans two joints");
            if(v.bend.y==0 || (i && mesh.vertices[i-1].bend.y>0)) continue;
            // A strip ends its first half with C,D and starts the second with D,C.
            require(i>=2 && v.bend.x==mesh.vertices[i-1].bend.x,"orphan leaf tip");
            const auto& rig=mesh.rigs.at(size_t(v.bend.x)-1);
            for(int end=0;end<2;++end)
            {
                P hinge=rig.pivot+rig.axis*(end?1.f:-1.f);
                P delta=hinge+mesh.vertices[i-1-end].position*(-1);
                require(std::hypot(delta.x,delta.y,delta.z)<1.e-5f,"hinge misses the shared leaf edge");
            }
        }
        require(rind && split,"missing pineapple or hinged Monstera blade");
    }
    std::cout<<"PASS: rigid fruit and wood, one joint per triangle, shared leaf hinges\n";
}
int main(int argc,char** argv)
{
    try
    {
        cacheChecks();
        leafRigChecks();
        ComPtr<ID3D12Debug> debug;require(SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug))),"debug layer");debug->EnableDebugLayer();
        WNDCLASSW wc{};wc.lpfnWndProc=DefWindowProcW;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"TerrainFeedbackCheck";RegisterClassW(&wc);
        HWND window=CreateWindowW(wc.lpszClassName,L"Feedback check",WS_OVERLAPPEDWINDOW,0,0,128,128,nullptr,nullptr,wc.hInstance,nullptr);
        walkChecks(window);
        const bool timing=argc>1 && std::string(argv[1])=="--timing";
        std::ofstream report;
        if(timing)
        {
            std::filesystem::create_directories("outputs/terrain_validation/base_feedback_results");
            report.open("outputs/terrain_validation/base_feedback_results/timings.csv");report<<"chunk_x,chunk_z,first_row,rows,gpu_ms\n";
        }
        VS64::Renderer renderer;renderer.graphicsContext.EnableGPUTiming(timing);
        require(renderer.Initialize(window),"renderer initialization");renderer.SetVSync(false);
        auto& g=renderer.graphicsContext;ComPtr<ID3D12InfoQueue> info;g.m_device.As(&info);require(info!=nullptr,"debug info queue");info->ClearStoredMessages();
        {
            ezD3D12::GPUBuffer storage(g,64);ezD3D12::ReadbackBuffer readback(g,64);
            std::array<uint32_t,16> pattern{};std::iota(pattern.begin(),pattern.end(),123u);
            require(!readback.IsReady(),"new readback incorrectly ready");require(g.BeginFrame({0,0,0,1}),"begin readback");
            g.UploadBuffer(storage,pattern.data(),sizeof(pattern));g.CopyBufferToReadback(readback,storage,sizeof(pattern));
            std::array<uint32_t,16> result{};
            require(!readback.TryRead(std::as_writable_bytes(std::span(result))),"readback exposed an unsubmitted copy");
            bool rejected=false;try {g.CopyBufferToReadback(readback,storage,64);}catch(const std::logic_error&){rejected=true;}
            require(rejected,"in-flight readback overwrite accepted");require(g.EndFrame(),"submit readback");waitGPU(g);
            require(readback.TryRead(std::as_writable_bytes(std::span(result))) && result==pattern,"generic GPU readback bytes");
            require(g.BeginFrame({0,0,0,1}),"begin abandoned readback");
            auto abandoned=std::make_unique<ezD3D12::ReadbackBuffer>(g,64);g.CopyBufferToReadback(*abandoned,storage,64);abandoned.reset();
            require(g.EndFrame(),"abandoned readback resource lifetime");waitGPU(g);
        }
        VS64::TerrainGenerationPipeline pipeline(g);VS64::TerrainGenerator source(12345);
        auto depth=source.getDepthGenerator();depth.detailHeight=50;source.setDepthGenerator(depth);
        auto exportMap=[&](VS64::ChunkCoordinate chunk,const VS64::TerrainGenerator& generator) {
            std::vector<double> times;
            ezD3D12::ReadbackBuffer readback(g,VS64::BaseHeightMap::SampleCount*4);
            for(uint32_t row=0;row<VS64::BaseHeightMap::Stride;row+=64)
            {
                const uint32_t count=std::min(64u,VS64::BaseHeightMap::Stride-row);
                require(g.BeginFrame({0,0,0,1}),"begin base strip");
                pipeline.GenerateBaseMapRows(generator,chunk,row,count,row+count==VS64::BaseHeightMap::Stride?&readback:nullptr);
                require(g.EndFrame(),"end base strip");
                if(timing)
                {
                    waitGPU(g);auto ms=g.GetLastGPUTimeMilliseconds();require(ms.has_value(),"feedback GPU timestamps");
                    times.push_back(*ms);report<<chunk.x<<','<<chunk.z<<','<<row<<','<<count<<','<<*ms<<'\n';
                }
            }
            waitGPU(g);std::vector<float> samples(VS64::BaseHeightMap::SampleCount);
            require(readback.TryRead(std::as_writable_bytes(std::span(samples))),"base map not readable after completion");
            for(float h:samples)require(std::isfinite(h),"base export contains nonfinite heights");
            if(timing) {std::sort(times.begin(),times.end());std::cout<<"Base-map GPU strips "<<chunk.x<<','<<chunk.z<<": median="<<times[times.size()/2]<<"ms, max="<<times.back()<<"ms\n";}
            return std::make_shared<VS64::BaseHeightMap>(chunk,generator.getBaseMapRevision(),std::move(samples));
        };
        auto map=exportMap({3,0},source),east=exportMap({4,0},source),negative=exportMap({-1,-1},source);
        for(uint32_t z=0;z<1024;++z)require(map->sample(1024,z).height==east->sample(0,z).height,"GPU-exported chunk seam");
        require(negative->getChunk()==VS64::ChunkCoordinate{-1,-1},"negative GPU base map");
        VS64::TerrainGenerator reference(12345);depth.detailHeight=0;reference.setDepthGenerator(depth);reference.setDetailLayers({});
        require(g.BeginFrame({0,0,0,1}),"begin base reference");
        auto tile=pipeline.Generate(reference,{3*65536,0,1024,1024,6});
        require(g.EndFrame(),"end base reference");auto raw=readTexture(g,*tile.height);
        size_t land=0;
        for(uint32_t z=0;z<1024;++z)for(uint32_t x=0;x<1024;++x)
        {
            float expected;std::memcpy(&expected,&raw[size_t(z+1)*1026+x+1],4);
            require(map->getRow(z)[x]==expected,"base feedback contains microdetail or differs from base generation");land+=expected>0;
        }
        require(land>100,"base export fixture did not contain land");
        const auto baseRevision=source.getBaseMapRevision();auto color=source.getColorGenerator();color.variation=.3f;source.setColorGenerator(color);source.setDetailLayers({});
        require(source.getBaseMapRevision()==baseRevision,"color/detail settings invalidated base maps");
        // New relief must survive the base-feedback flags and match the
        // walkable ground, including the same drainage cuts on steep slopes.
        VS64::VoxelTerrain preset;
        ConfigureArchipelago(preset);
        auto profile=preset.getGenerator()->getDepthGenerator();
        source.setDepthGenerator(profile);
        auto mountain=exportMap({-44,19},source);
        profile.detailHeight=0;
        reference.setDepthGenerator(profile);
        require(g.BeginFrame({0,0,0,1}),"begin archipelago feedback reference");
        auto ridge=pipeline.Generate(reference,{-44*65536,19*65536,1024,1024,6});
        require(g.EndFrame(),"end archipelago feedback reference");
        auto rock=readTexture(g,*ridge.height);
        for(uint32_t z=0;z<1024;++z)
            require(!std::memcmp(mountain->getRow(z).data(),&rock[size_t(z+1)*1026+1],1024*sizeof(float)),
                "archipelago feedback and visual base heights differ");
        if(timing)
        {
            auto large=source.getDepthGenerator();large.landCoverage=.1f;large.islandSpacing=65536;large.chainLength=48000;
            large.minIslandRadius=120;large.maxIslandRadius=10000;large.islandHeight=2400;large.heightSizePower=.75f;large.erosionScale=900;
            source.setDepthGenerator(large);exportMap({-42,20},source);
        }
        // Exercise both recipes in the same pipeline. The V2 chunk straddles
        // the main waterfall lip, plunge basin and the downstream meadow.
        ConfigureArchipelagoV2(preset);
        auto& v2=*preset.getGenerator();
        auto base=exportMap({-1,3},v2);
        v2.setDetailLayers({});
        require(g.BeginFrame({0,0,0,1}),"begin V2 feedback reference");
        auto falls=pipeline.Generate(v2,{-65536,3*65536,1024,1024,6});
        auto coarse=pipeline.Generate(v2,{-65536,3*65536,512,512,7});
        require(g.EndFrame(),"end V2 feedback reference");
        auto bed=readTexture(g,*falls.height),water=readTexture(g,*falls.water);
        auto levels=readTexture(g,*coarse.water);
        size_t flat=0,upperPool=0,lowerPool=0;
        for(uint32_t z=0;z<1024;++z)
        {
            auto row=base->getRow(z);
            require(!std::memcmp(row.data(),&bed[size_t(z+1)*1026+1],1024*sizeof(float)),
                "V2 walking surface and visual base differ");
            for(uint32_t x=0;x<1024;++x)
            {
                const auto stage=water[size_t(z+1)*1026+x+1];
                if((x%2+z%2)==0)
                    require(stage==levels[(z/2+1)*514+x/2+1],"V2 water changed at shared LOD coordinate");
                float h; std::memcpy(&h,&stage,4);
                if(row[x]<h) {upperPool+=h>120;lowerPool+=h>10 && h<20;}
                else if(x<1023 && z<1023 && std::abs(row[x]-row[x+1])<.05f &&
                        std::abs(row[x]-base->getRow(z+1)[x])<.05f) ++flat;
            }
        }
        require(upperPool>100 && lowerPool>5000 && flat>300000,"V2 lost its falls, pool or flats");
        std::cout<<"PASS: V2 walking heights, shared LOD water, waterfall and floodplain\n";

        // Flood from open sea on an 8 m grid. Require two metres of draft
        // and reject steps like a waterfall, even when both cells are wet.
        using Point=std::pair<int,int>;
        auto checkRoute=[&](int x,int z,uint32_t width,uint32_t height,Point sea,
                            std::initializer_list<Point> destinations)
        {
            require(g.BeginFrame({0,0,0,1}),"begin V2 river survey");
            auto tile=pipeline.Generate(v2,{x*64,z*64,width,height,9});
            require(g.EndFrame(),"end V2 river survey");
            auto bed=readTexture(g,*tile.height),water=readTexture(g,*tile.water);
            int stride=int(width)+2;
            auto index=[&](Point p) {
                int i=(p.first-x)/8,j=(p.second-z)/8;
                require(i>=0 && j>=0 && i<int(width) && j<int(height),"river fixture outside tile");
                return (j+1)*stride+i+1;
            };
            std::vector<unsigned char> reached(bed.size());
            std::vector<int> queue{index(sea)};
            reached[queue[0]]=1;
            for(size_t n=0;n<queue.size();++n)
            {
                int i=queue[n];
                for(int j:{i-1,i+1,i-stride,i+stride})
                {
                    if(j<stride || j>=int(bed.size())-stride || j%stride==0 || j%stride==stride-1 || reached[j]) continue;
                    float surface=std::bit_cast<float>(water[j]);
                    if(surface-std::bit_cast<float>(bed[j])<2 || std::abs(surface-std::bit_cast<float>(water[i]))>.85f) continue;
                    reached[j]=1;
                    queue.push_back(j);
                }
            }
            for(auto p:destinations)
                require(reached[index(p)],"V2 boat route blocked before a lake or pool");
        };
        checkRoute(-10240,-3072,1024,512,{-9896,-2144},{{-5080,8},{-3000,-920},{-2624,40}});
        checkRoute(1536,512,896,448,{8264,2904},{{4200,1400},{2080,1104},{2160,2352}});
        checkRoute(-2048,3968,256,448,{-1520,7000},{{-568,5296},{-776,4056}});
        std::cout<<"PASS: V2 sea routes to seven lakes and the lower plunge pool\n";
        VS64::Scene scene;auto& terrain=scene.Create<VS64::VoxelTerrain>();auto generated=std::make_shared<VS64::TerrainGenerator>(10);
        auto ocean=generated->getDepthGenerator();ocean.landCoverage=0;generated->setDepthGenerator(ocean);
        terrain.setGenerator(generated);terrain.setSeaSurface(true);terrain.setMaxRenderDistance(8);
        VS64::Camera camera;camera.transform.SetWorldPosition(1024.25,5,-.25);camera.farPlane=64;
        auto& cache=generated->getBaseMapCache();require(!terrain.sampleGround(camera.transform.GetWorldPosition()),"unrequested generated sample was magically available");
        for(int frame=0;frame<220 && cache.getStatistics().fresh<9;++frame) {renderer.Render(scene,camera);waitGPU(g);renderer.PollTerrainFeedback();}
        require(cache.getStatistics().fresh==9 && cache.getStatistics().maps==9,"automatic neighborhood cache did not fill");
        require(cache.getStatistics().bytes==9*VS64::BaseHeightMap::SampleCount*4,"base cache memory accounting");
        auto ground=terrain.sampleGround(camera.transform.GetWorldPosition());require(ground && ground->position.local.y==-100,"query used sea surface instead of bare ground");
        const auto work=renderer.generationPipeline->m_generatedSamples;renderer.Render(scene,camera);waitGPU(g);renderer.PollTerrainFeedback();
        require(work==renderer.generationPipeline->m_generatedSamples,"stationary fresh feedback regenerated");
        cache.invalidateChunk({1,-1});require(!terrain.sampleGround(camera.transform.GetWorldPosition()),"invalidated automatic feedback stayed fresh");
        for(int frame=0;frame<5;++frame)renderer.Render(scene,camera);
        ocean.seaFloorDepth=40;generated->setDepthGenerator(ocean);
        require(!cache.getMap({1,-1}),"held cache reference did not immediately observe a source change");
        for(int frame=0;frame<40 && !terrain.sampleGround(camera.transform.GetWorldPosition());++frame)
        {renderer.Render(scene,camera);waitGPU(g);renderer.PollTerrainFeedback();}
        ground=terrain.sampleGround(camera.transform.GetWorldPosition());require(ground && ground->position.local.y==-40,"outdated in-flight map won over a new revision");
        VS64::InputSystem liveInput;require(liveInput.Initialize(window),"live walking input");LRESULT liveResult=0;
        liveInput.ProcessWindowMessage(WM_SETFOCUS,0,0,liveResult);liveInput.BeginFrame();
        VS64::CameraController liveWalk;liveWalk.SetWalkingTerrain(&terrain);liveWalk.ToggleTravelMode();
        liveWalk.Update(camera,liveInput.State(),1.f/60);
        require(liveWalk.IsGroundReady() && camera.transform.position.y==-38,"walking did not use real GPU-exported ground");
        const auto liveStart=camera.transform.GetWorldPosition();
        liveInput.ProcessWindowMessage(WM_KEYDOWN,WPARAM(VS64::Key::W),0,liveResult);liveInput.BeginFrame();
        for(int frame=0;frame<8;++frame)
        {
            liveWalk.Update(camera,liveInput.State(),1.f/60);renderer.Render(scene,camera);waitGPU(g);renderer.PollTerrainFeedback();
            require(std::abs(camera.transform.position.y+38)<=.01f,"head bob exceeded one centimetre");
        }
        require(camera.transform.GetWorldPosition().Difference(liveStart).z>.1,"walking did not advance over GPU-exported ground");
        liveInput.Shutdown();
        camera.transform.SetWorldPosition(10000,5,10000);renderer.Render(scene,camera);waitGPU(g);renderer.PollTerrainFeedback();
        require(cache.getStatistics().maps<=9,"teleport exceeded cache capacity");
        for(UINT64 i=0;i<info->GetNumStoredMessages();++i)
        {
            SIZE_T size=0;info->GetMessage(i,nullptr,&size);std::vector<char> bytes(size);auto* message=reinterpret_cast<D3D12_MESSAGE*>(bytes.data());info->GetMessage(i,message,&size);
            if(message->Severity<=D3D12_MESSAGE_SEVERITY_ERROR) {std::cerr<<message->pDescription<<'\n';throw std::runtime_error("GPU validation error");}
        }
        waitGPU(g);DestroyWindow(window);
        std::cout<<"PASS: asynchronous readback, strip exports, bare-map equivalence, CPU queries, nine-map residency, staleness/revisions, no stationary work, zero GPU errors\n";
        return 0;
    }
    catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
