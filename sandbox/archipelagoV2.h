#pragma once
#include "archipelago.h"

// Independent of the classic preset. Distances are in metres.
inline void ConfigureArchipelagoV2(VS64::VoxelTerrain& terrain)
{
    using namespace VS64;
    auto generator=std::make_shared<TerrainGenerator>(12345,TerrainShaderSet::ArchipelagoV2);
    auto d=generator->getDepthGenerator();
    d.islandSpacing=33792;
    d.minIslandRadius=900;
    d.maxIslandRadius=9440;    // 1.27 times this bounds all land, including headlands
    d.landCoverage=.39f;       // Chance of a major landmass per region
    d.islandHeight=2370;
    d.heightSizePower=.83f;
    d.seaFloorDepth=110;
    d.archipelagoRelief=true;
    d.coastDistortion=.48f;
    d.beachWidth=90;
    d.beachSlope=.042f;
    d.ridgeStrength=.79f;
    d.hills=.76f;
    d.volcanoChance=.63f;
    d.craterDepth=.24f;
    d.cliffStrength=.9f;
    d.terraceStrength=.78f;    // Chance of a mesa province
    d.lakeChance=.8f;          // Conditional on rainfall and island size
    d.lakeMinIslandRadius=4300;
    d.lakeMinRadius=36;
    d.lakeMaxRadius=1050;
    d.lakeDepth=7;
    generator->setDepthGenerator(d);
    auto c=generator->getColorGenerator();
    c.tropicalBiomes=true;
    c.reliefShading=0;
    c.shoreBlend=8;
    c.rock={.265f,.16f,.135f,1};
    c.cliff={.74f,.475f,.29f,1};
    c.grass={.12f,.46f,.23f,1};
    c.sand={.99f,.845f,.60f,1};
    c.shallow={.06f,.73f,.69f,1};
    c.snowHeight=3000;
    generator->setColorGenerator(c);
    auto layers=generator->getDetailLayers();
    for(auto& layer:layers)
    {
        layer.heightStrength*=layer.material==TerrainDetailMaterial::Grass ? .1f : .18f;
        layer.colorStrength*=.6f;
    }
    generator->setDetailLayers(layers);
    terrain.setGenerator(generator);
    terrain.setRenderMode(TerrainRenderMode::CooperativeColumns);
    terrain.setSeaSurface(true);
    terrain.setFlora(true);
    terrain.setFloraDetailScale(1);
    terrain.setAtmosphere(true);
    terrain.setTimeOfDay(7);
    terrain.setPlanetRadius(VoxelTerrain::EarthRadius);
}

// Bookmarks for seed 12345. The generator never reads these coordinates.
inline constexpr IslandView StrandV2{L"Palm strand",-3020,3.15,6630,-0.06f,1.1f};
inline constexpr IslandView SunsetV2{L"West beach",-9351,3.1,-1390,-0.06f,-2.26f};
inline constexpr IslandView IslandViewsV2[] = {
    {L"Stepped plateaus",3440,510,5220,0.26f,-2.57f},
    {L"Western plain",-4540,126,-2410,0.09f,-0.53f},
    {L"Eastern foothills",5900,255,910,0.145f,-1.85f},
    {L"Broken peaks",1230,2180,-3290,0.12f,-1.83f},
    {L"Coastal volcano",-6720,1380,3120,0.07f,2.64f},
    {L"Great lake",4600,420,-1100,0.3f,-2.47f},
    {L"Giant rainforest",-3200,195,4710,0.31f,2.66f},
    {L"Under the canopy",-2930,22,3890,-0.179f,2.4f},
    {L"Eastern gorge",3470,243,1800,0.42f,-2.1f},
    {L"West confluence",-4370,308,-800,0.53f,1.17f},
    {L"Lake fork",-3990,415,-608,0.48f,-1.51f},
    {L"Flowering banks",-4200,24,-743,0.06f,1.193f},
    {L"Twin falls",-810,159,4282,0.19f,2.88f},
    {L"Plunge pool",-763,18,4095,-0.447f,2.89f},
    {L"East estuary",8050,171,2820,0.165f,-1.54f},
    {L"Western headland",-7590,524,-1260,0.31f,-2.04f},
    {L"Hibiscus strand",-960,4,6642,0.045f,1.25f},
    {L"Ruby Monstera",-2770.57,9.00,6616.14,0.215f,5.095f},
    {L"Pineapple clearing",-2760.50,8.66,6601.30,0.253f,5.912f}
};
