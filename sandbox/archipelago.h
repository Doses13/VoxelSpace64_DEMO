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
	terrain.setFloraDetailScale(1.f); // Higher keeps full meshes longer. F9 bypasses simplification.
	terrain.setAtmosphere(true);
	terrain.setTimeOfDay(7.0f); // Starting hour on a 24-hour clock. Sunrise is 06:00.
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
	{L"Jungle trail", -48124,84.69,19862,0,.78f},
	{L"Plunge pool", -45628,99,20600,-.16f,3.56f},
	{L"Flowering hills", -48610,222,16310,.48f,1.71f},
	{L"Blue glade", -47954,223,16376,.27f,1.44f},
	{L"Headwater lake", -45459,243,20102,.35f,-.88f},
	{L"River fork", -43375,450,19269,.83f,3.07f},
	{L"Overflow pond", -43310,117,18978,.49f,4.02f},
	{L"River bend", -45630,96.1,20595,.02f,.4f},
	{L"Mango grove", -49182,84.18,16276.5,-.03f,1.58f},
	{L"Breaking waves", -48134,2.7,14725,.32f,-.54f},
	{L"Hanging gardens", -41736,98,26680,-.02f,2.32f},
	{L"Above the canopy", -49182,137,16328,.24f,1.47f},
	{L"Forest from sea", -42130,360,27375,.21f,2.36f},
	{L"Offshore", -48183,2,14676,-.025f,.74f},
	{L"Palm shadows", -48092,2.6,14765,.10f,1.19f},
	{L"Lake reflections", -43620,138,19361,.2f,4.1f},
	{L"Sand spit", -48190,8,14742,.03f,1.56f},
	{L"Far shore", -48137,3,14648,-.095f,-1.97f},
	{L"Reef approach", -52050,1140,13000,.173f,.77f},
	{L"Lowland forest", -49169.5,84.21,16285,.03f,.75f},
	{L"Lake margin", -43785,88,19220,.02f,.91f},
	{L"Dry headland", -47952,113,16072,.19f,.73f},
	{L"Mangrove inlet", -50125,2.43,16491,-.053f,-1.f},
	{L"Upper falls", -45604,121,20644,-.018f,3.67f},
	{L"Cloud forest", -43888,935,21176,.22f,2.9f},
	{L"High peaks", -13400,2320,88200,-.036f,.31f},
	{L"Lake overlook", -46700,1220,16750,.16f,.8f}
};
