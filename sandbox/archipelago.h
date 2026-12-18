#pragma once
#include <VoxelSpace64/terrainGenerator.h>
#include <VoxelSpace64/voxelTerrain.h>

// The sandbox and the offscreen flora check use the same island and palette.
inline void ConfigureArchipelago(VS64::VoxelTerrain& terrain)
{
	auto generator = std::make_shared<VS64::TerrainGenerator>(12345);
	auto depth = generator->getDepthGenerator();
	depth.landCoverage = 0.1f;
	// Geographic scale is independent of the 1/64m finest sample spacing.
	depth.islandSpacing = 65536.0f;
	depth.chainLength = 48000.0f;
	depth.minIslandRadius = 120.0f;
	depth.maxIslandRadius = 10000.0f;
	depth.islandHeight = 3200.0f;
	depth.heightSizePower = 0.75f; // Small islands have lower relief than major islands.
	depth.erosionScale = 900.0f;
	depth.archipelagoRelief = true;
	depth.coastalShelves = true;
	depth.lakeChance = 0.32f;
	depth.lakeMinRadius = 80.0f;
	depth.ridgeStrength = 0.85f;
	depth.erosionStrength = 0.74f;
	depth.pathStrength = 0.0f;
	depth.detailHeight = 0.35f;
	depth.lakeMaxRadius = 1000.0f;
	generator->setDepthGenerator(depth);
	auto color = generator->getColorGenerator();
	color.tropicalBiomes = true;
	color.reliefShading = 0; // The moving sun lights the resident heightmaps.
	color.shoreBlend = 9.0f;
	color.rock = {.235f,.215f,.246f,1};
	color.cliff = {.58f,.49f,.425f,1};
	color.grass = {0.12f, 0.46f, 0.23f, 1};
	color.sand = {0.98f, 0.85f, 0.60f, 1};
	color.shallow = {0.06f, 0.73f, 0.69f, 1};
	color.snowHeight = 3000.0f;
	generator->setColorGenerator(color);
	auto layers = generator->getDetailLayers();
	for (auto& layer : layers)
	{
		if (layer.material == VS64::TerrainDetailMaterial::Grass)
		{
			layer.heightStrength *= .40f;
			layer.colorStrength *= .62f;
			layer.maxHeight = 1600;
			layer.slopeMax = .85f;
		}
	}
	generator->setDetailLayers(layers);
	terrain.setGenerator(generator);
	terrain.setRenderMode(VS64::TerrainRenderMode::CooperativeColumns);
	terrain.setSeaSurface(true);
	terrain.setFlora(true);
	terrain.setAtmosphere(true);
	terrain.setTimeOfDay(15.5f);
	terrain.setPlanetRadius(VS64::VoxelTerrain::EarthRadius);
}

inline void ViewPalmStrand(VS64::Camera& camera)
{
	camera.transform.SetWorldPosition(-48028, 4.83, 14815);
	camera.transform.rotation = {-.088f, -2.25f, 0};
}

inline void ViewSunset(VS64::Camera& camera)
{
	camera.transform.SetWorldPosition(-48074,4.15,14781);
	camera.transform.rotation={-.092f,-2.21f,0};
}

struct IslandView
{
	const wchar_t* name;
	double x,y,z;
	float pitch,yaw;
};
inline constexpr IslandView IslandViews[] = {
	{L"Wave-cut headland", -36544,4,23623,-.24f,3.2116f},
	{L"Sea arch", -43171,3,26252,-.081f,5.14f},
	{L"Needle lookout", -38140,4,25448,-.19f,5.3f},
	{L"North ramparts", -41760,24,27060,-.19f,2.6f},
	{L"Offshore", -48183,2,14676,-.025f,.74f},
	{L"Palm shadows", -48092,2.6,14765,.10f,1.19f},
	{L"Lake reflections", -42550,360,19920,.08f,.01f},
	{L"Sand spit", -48190,8,14742,.03f,1.56f},
	{L"Far shore", -48137,3,14648,-.095f,-1.97f},
	{L"Reef approach", -52050,1140,13000,.173f,.77f},
	{L"Lowland forest", -49152,84.04,16328,.04f,1.47f},
	{L"Lake margin", -42576,351.75,19704,-.147f,-.37f},
	{L"Dry headland", -47952,86,16072,-.045f,.73f},
	{L"Mangrove inlet", -50125,2.43,16491,-.053f,-1.f},
	{L"Ravine", -48144,63.1,19912,-.05f,1.5f},
	{L"Cloud forest", -43888,1132,21176,-.10f,2.9f},
	{L"High peaks", -13400,2320,88200,-.036f,.31f},
	{L"Lake overlook", -46700,1220,16750,.16f,.8f}
};
