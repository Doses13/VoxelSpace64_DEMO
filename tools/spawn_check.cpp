// Exercise the sandbox's actual save/load functions without launching the game.
#define UNICODE
#define _UNICODE
#define wWinMain UnusedSandboxEntry
#include "../sandbox/main.cpp"
#undef wWinMain
#include <iostream>

int main()
{
    const auto path=std::filesystem::temp_directory_path()/("VS64SpawnCheck-"+std::to_string(GetCurrentProcessId())+".txt");
    try
    {
        auto require=[](bool value) {if(!value) throw std::runtime_error("spawn round-trip failed");};
        VS64::Camera saved,loaded;
        saved.transform.SetWorldPosition({{1000000000000000LL,-1000000000000000LL},{1023.25f,1944.271f,.125f}});
        saved.transform.rotation={.118001424f,1.69021535f,.31f};
        require(SaveSpawn(saved,path)); LoadSpawn(loaded,path);
        require(loaded.getCurrentChunk()==saved.getCurrentChunk());
        const auto d=loaded.transform.GetWorldPosition().Difference(saved.transform.GetWorldPosition());
        require(d.x==0 && d.y==0 && d.z==0);
        require(loaded.transform.rotation.x==saved.transform.rotation.x && loaded.transform.rotation.y==saved.transform.rotation.y);
        {std::ofstream file(path); file<<"-50076.9609 2.34503388 14895.7188\n0.118001424 1.69021535 0\n";}
        LoadSpawn(loaded,path);
        require(loaded.getCurrentChunk()==VS64::ChunkCoordinate{-49,14});
        require(std::abs(loaded.transform.position.x-99.0390625f)<.0001f);
        const auto valid=loaded.transform.GetWorldPosition();
        {std::ofstream file(path); file<<"VS64_SPAWN 99\n";}
        LoadSpawn(loaded,path);
        const auto unchanged=loaded.transform.GetWorldPosition().Difference(valid);
        require(unchanged.x==0 && unchanged.y==0 && unchanged.z==0);
        std::filesystem::remove(path);
        std::cout<<"PASS: exact large-chunk spawn round-trip, previous spawn format, invalid-save fallback\n";
        return 0;
    }
    catch(const std::exception& error)
    {
        std::filesystem::remove(path); std::cerr<<error.what()<<'\n'; return 1;
    }
}
