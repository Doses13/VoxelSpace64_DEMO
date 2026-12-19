#include <Windows.h>
#include <dxgi1_6.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <string>
#include <d3d12sdklayers.h>
#include <filesystem>
#include <fstream>
#include <vector>
#include <stdexcept>
#include <cstdint>
#include <climits>
#include <cstring>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>

#include <VoxelSpace64/VoxelSpace64.h>
#include "archipelago.h"
#include "windowMode.h"

#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxguid.lib")

using Microsoft::WRL::ComPtr;

namespace
{
	void LoadSpawn(VS64::Camera& camera, const std::filesystem::path& path)
	{
		std::ifstream file(path);
		file.imbue(std::locale::classic());
		std::string header;
		if(!(file>>header)) return;
		VS64::WorldPosition spawn;
		if(header=="VS64_SPAWN")
		{
			int version=0;
			if(!(file>>version) || version!=2 || !(file>>spawn.chunk.x>>spawn.chunk.z)) return;
		}
		else {file.clear(); file.seekg(0);} // Read the previous six-float format too.
		DirectX::XMFLOAT3 position, rotation;
		if (!(file >> position.x >> position.y >> position.z >> rotation.x >> rotation.y >> rotation.z))
			return; // A missing or invalid save keeps the default starting view.
		for (float value : {position.x, position.y, position.z, rotation.x, rotation.y, rotation.z})
			if (!std::isfinite(value)) return;
		spawn.local=position;
		try {camera.transform.SetWorldPosition(spawn);} catch(const std::exception&) {return;}
		camera.transform.rotation = rotation;
	}

	bool SaveSpawn(const VS64::Camera& camera, const std::filesystem::path& path)
	{
		std::ofstream file(path);
		file.imbue(std::locale::classic());
		const auto spawn=camera.transform.GetWorldPosition();
		const auto& p = spawn.local;
		const auto& r = camera.transform.rotation;
		file << std::setprecision(std::numeric_limits<float>::max_digits10)
			<< "VS64_SPAWN 2\n" << spawn.chunk.x << ' ' << spawn.chunk.z << '\n'
			<< p.x << ' ' << p.y << ' ' << p.z << '\n'
			<< r.x << ' ' << r.y << ' ' << r.z << '\n';
		file.close();
		return !file.fail();
	}
}

LRESULT CALLBACK WindowProc(
	HWND hwnd,
	UINT message,
	WPARAM wParam,
	LPARAM lParam)
{
	if (message == WM_NCCREATE)
	{
		const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
		SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
	}
	auto* engine = reinterpret_cast<VS64::VoxelSpace64*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
	LRESULT result = 0;
	if (engine && engine->ProcessWindowMessage(message, wParam, lParam, result))
		return result;
	if (message == WM_NCDESTROY)
		SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);

	switch (message)
	{
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;

	default:
		return DefWindowProcW(hwnd, message, wParam, lParam);
	}
}

int WINAPI wWinMain(
	HINSTANCE hInstance,		// Handle to the current instance of the application
	HINSTANCE hPrevInstance,	// Not used (legacy parameter)
	PWSTR pCmdLine,				// Command line arguments as a wide string
	int nCmdShow)				// Controls how the window is to be shown
{
	const wchar_t* CLASS_NAME = L"VoxelSpace64EngineWindow";
	
	WNDCLASSEXW wc = {};
	wc.cbSize = sizeof(WNDCLASSEXW);
	wc.style = CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc = WindowProc;
	wc.hInstance = hInstance;
	wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
	wc.lpszClassName = CLASS_NAME;

	if (!RegisterClassExW(&wc))
	{
		MessageBoxW(nullptr, L"Failed to register window class.", L"Error", MB_OK | MB_ICONERROR);
		return -1;
	}

	VS64::VoxelSpace64 vsEngine;
	HWND hwnd = CreateWindowExW(
		0,                              // Optional window styles.
		CLASS_NAME,                     // Window class
		L"VoxelSpace64 Engine - Columns (F11 fullscreen)",
		WS_OVERLAPPEDWINDOW,            // Window style
		CW_USEDEFAULT,					// X position
		CW_USEDEFAULT,					// Y position
		1920,							// Width
		1080,							// Height
		nullptr,						// Parent window
		nullptr,						// Menu
		hInstance,						// Instance handle
		&vsEngine						// Route this window's input to its engine.
	);
	
	if (!hwnd)
	{
		MessageBoxW(nullptr, L"Failed to create window.", L"Error", MB_OK | MB_ICONERROR);
		return -1;
	}

	ShowWindow(hwnd, nCmdShow);
	UpdateWindow(hwnd);



	// VoxelSpace64 engine initialization

	if (!vsEngine.Initialize(hwnd))
	{
		MessageBoxW(hwnd, L"Failed to initialize the engine.", L"Error", MB_OK | MB_ICONERROR);
		DestroyWindow(hwnd);
		return -1;
	}
	vsEngine.SetMouseCaptured(true);
	vsEngine.SetVSync(false);
	vsEngine.SetFrameRateLimit(0);

	VS64::Scene scene0;

	VS64::MeshObject& rbowTri = scene0.Create<VS64::MeshObject>();

	VS64::Vertex v0 = { { 0.0f, 0.5f, 0.0f }, { 1.0f, 0.0f, 0.0f } }; // Red vertex
	VS64::Vertex v1 = { { 0.5f, -0.5f, 0.0f }, { 0.0f, 1.0f, 0.0f } }; // Green vertex
	VS64::Vertex v2 = { { -0.5f, -0.5f, 0.0f }, { 0.0f, 0.0f, 1.0f } }; // Blue vertex

	VS64::Mesh mesh0;
	mesh0.vertices.push_back(v0);
	mesh0.vertices.push_back(v1);
	mesh0.vertices.push_back(v2);

	rbowTri.mesh = std::make_shared<VS64::Mesh>(std::move(mesh0));
	rbowTri.transform.position.x = -0.7f;
	VS64::MeshObject& secondTri = scene0.Create<VS64::MeshObject>();
	secondTri.mesh = rbowTri.mesh; // Shared mesh: both triangles use one instanced draw.
	secondTri.transform.position.x = 0.7f;

	rbowTri.transform.position.y = 0.5f;
	secondTri.transform.position.y = 0.5f;

	rbowTri.active = false;
	secondTri.active = false;

	// One line-list mesh for the XZ grid and the colored world axes.
	/*auto gridMesh = std::make_shared<VS64::Mesh>();
	gridMesh->renderMode = VS64::MeshRenderMode::Lines;
	constexpr int gridExtent = 10;
	for (int i = -gridExtent; i <= gridExtent; ++i)
	{
		const float offset = static_cast<float>(i);
		const float extent = static_cast<float>(gridExtent);
		const float shade = i % 5 == 0 ? 0.45f : 0.25f;
		const DirectX::XMFLOAT3 gray{shade, shade, shade};
		const DirectX::XMFLOAT3 zColor = i == 0 ? DirectX::XMFLOAT3{0.1f, 0.3f, 1.0f} : gray;
		const DirectX::XMFLOAT3 xColor = i == 0 ? DirectX::XMFLOAT3{1.0f, 0.1f, 0.1f} : gray;
		gridMesh->vertices.push_back({{offset, 0, -extent}, zColor});
		gridMesh->vertices.push_back({{offset, 0, extent}, zColor});
		gridMesh->vertices.push_back({{-extent, 0, offset}, xColor});
		gridMesh->vertices.push_back({{extent, 0, offset}, xColor});
	}
	const DirectX::XMFLOAT3 green{0.1f, 1.0f, 0.1f};
	gridMesh->vertices.push_back({{0, 0, 0}, green});
	gridMesh->vertices.push_back({{0, 2, 0}, green});
	VS64::MeshObject& grid = scene0.Create<VS64::MeshObject>();
	grid.mesh = gridMesh;*/

	VS64::Camera camera0;
	VS64::CameraController cameraControls;
	cameraControls.mouseSensitivity = 0.0005f;
	cameraControls.moveSpeed = 100.0f;
	cameraControls.walkSpeed = 2.0f;
	cameraControls.eyeHeight = 1.72f;

	// Above the coast of a major island, facing an elevated inland lake.
	camera0.transform.position = { -48000.0f, 1400.0f, 16000.0f };
	camera0.transform.rotation = { 0.16f, 0.86f, 0.0f };
	camera0.farPlane = 100000.0f;
	// Store beside the executable so launching from another working directory
	// still restores the same spawn. Debug and Release keep separate saves.
	wchar_t executablePath[32768]{};
	GetModuleFileNameW(nullptr, executablePath, 32768);
	const auto spawnPath = std::filesystem::path(executablePath).parent_path() / L"spawn.txt";
	LoadSpawn(camera0, spawnPath);

	// Terrain

	VS64::VoxelTerrain& terrain = scene0.Create<VS64::VoxelTerrain>();
	terrain.setColumnSize(8);
	terrain.setLOD0Radius(8.0f);
	terrain.setTiling(true);
	terrain.setMaxRenderDistance(100000.0f); // World-space radius; camera farPlane also clips.
	const auto root = spawnPath.parent_path().parent_path().parent_path();
	const auto mapPath = (root / "sandbox/assets/maps/df2").u8string();
	const std::string mapDirectory(mapPath.begin(), mapPath.end());
	if (!terrain.loadMap("dfs1", mapDirectory))
	{
		vsEngine.SetMouseCaptured(false);
		MessageBoxA(hwnd, "Could not load terrain maps.", "Terrain loading failed", MB_OK | MB_ICONERROR);
		DestroyWindow(hwnd);
		return -1;
	}

	// Generated GPU terrain takes priority; clearing this restores the loaded map.
	ConfigureArchipelago(terrain);
	cameraControls.SetWalkingTerrain(&terrain);
	size_t nextView = 0;
	const wchar_t* bookmark = nullptr;
	Fullscreen fullscreen;
	double hours=terrain.getTimeOfDay();
	bool paused=false;
	int shownMinute=-1;
	auto updateTitle=[&](bool spawnSaved=false) {
		shownMinute=int(hours*60);
		wchar_t clock[8];
		swprintf_s(clock,L"%02d:%02d",shownMinute/60,shownMinute%60);
		std::wstring title=L"VoxelSpace64  ";
		title+=clock;
		if (paused) title+=L" paused";
		title+=L"  |  ";
		title+=L"8-bit RGB 332 + dither  |  Columns";
		title+=terrain.getFloraReference()?L"  |  F9 full meshes (slow)":L"  |  F9 adaptive foliage";
		title+=cameraControls.travelMode==VS64::CameraTravelMode::Walk?L" - Walk | Shift crouch, Space jump, Ctrl run":L" - Fly";
		if(spawnSaved)title+=L" - Spawn saved";
		if (bookmark) { title+=L" - "; title+=bookmark; }
		if (!terrain.getAtmosphere()) title+=L" - Atmosphere off";
		title+=L"  |  F7 hold to advance, F8 pause, F11 fullscreen, Home sunset  |  F1 save, F3 palms, F4 tour, F5 walk/fly, F6 light, Tab movement";
		SetWindowTextW(hwnd,title.c_str());
	};
	updateTitle();

	// Message loop ---------------------------------------------------------------------------

	MSG msg = {};
	double windSeconds = 0;
	bool running = true;

	while (running)
	{

		while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			if (msg.message == WM_QUIT)
			{
				running = false;
				break;
			}

			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}

		if (!running)
			break;

		if (IsIconic(hwnd))
		{
			WaitMessage();
			vsEngine.ResetTimer(); // Exclude time spent minimized from game movement.
			continue;
		}

		// Game logic
		vsEngine.BeginFrame();
		windSeconds += vsEngine.DeltaTime();
		terrain.setWindTime(static_cast<float>(windSeconds));
		terrain.setWeatherTime(static_cast<float>(windSeconds));
		const auto& input = vsEngine.Input();
		const bool advance=input.KeyDown(VS64::Key::F7);
		if (input.KeyPressed(VS64::Key::F8)) paused=!paused;
		// A normal day lasts 48 minutes. Holding F7 also works while paused.
		hours=std::fmod(hours+vsEngine.DeltaTime()*(advance ? 1.0 : paused ? 0.0 : 1./120),24.0);
		if(input.KeyPressed(VS64::Key::F11)) fullscreen.Toggle(hwnd);
		if(input.KeyPressed(VS64::Key::Home))
		{
			hours=17.78;
			terrain.setAtmosphere(true);
			ViewSunset(camera0);
			if (cameraControls.travelMode==VS64::CameraTravelMode::Walk) cameraControls.ToggleTravelMode();
			bookmark=L"Sunset";
			nextView=0;
		}
		terrain.setTimeOfDay(float(hours));
		if (shownMinute!=int(hours*60) || input.KeyPressed(VS64::Key::F8) ||
			input.KeyPressed(VS64::Key::Home))
			updateTitle();
		if (input.KeyPressed(VS64::Key::F9))
		{
			terrain.setFloraReference(!terrain.getFloraReference());
			updateTitle();
		}
		if (input.KeyPressed(VS64::Key::F6))
		{
			terrain.setAtmosphere(!terrain.getAtmosphere());
			updateTitle();
		}
		if (input.KeyPressed(VS64::Key::F3) || input.KeyPressed(VS64::Key::F4))
		{
			if (input.KeyPressed(VS64::Key::F3))
			{
				ViewPalmStrand(camera0);
				bookmark = L"Palm strand";
				nextView = 0;
			}
			else
			{
				const auto& view = IslandViews[nextView];
				camera0.transform.SetWorldPosition(view.x,view.y,view.z);
				camera0.transform.rotation = {view.pitch,view.yaw,0};
				bookmark = view.name;
				nextView = (nextView + 1) % std::size(IslandViews);
			}
			if (cameraControls.travelMode == VS64::CameraTravelMode::Walk)
				cameraControls.ToggleTravelMode();
			updateTitle();
		}
		if(input.KeyPressed(VS64::Key::F5))
		{
			cameraControls.ToggleTravelMode();
			updateTitle();
		}
		if (input.KeyPressed(VS64::Key::Escape))
			vsEngine.SetMouseCaptured(false);
		else if (input.MousePressed(VS64::MouseButton::Left))
			vsEngine.SetMouseCaptured(true);

		if (vsEngine.MouseCaptured() && input.Focused())
		{
			if (input.KeyPressed(VS64::Key::Tab))
				cameraControls.ToggleMovementMode();
			cameraControls.Update(camera0, input, vsEngine.DeltaTime());
		}
		if (input.KeyPressed(VS64::Key::F1))
		{
			if (SaveSpawn(camera0, spawnPath))
				updateTitle(true);
			else
			{
				vsEngine.SetMouseCaptured(false);
				MessageBoxW(hwnd, L"Could not write spawn.txt beside the executable.", L"Spawn save failed", MB_OK | MB_ICONERROR);
			}
		}
		const float spinSpeed = 1.0f; // Radians per second.
		const float rotationStep = spinSpeed * vsEngine.DeltaTime();
		rbowTri.transform.rotation.y += rotationStep;
		secondTri.transform.rotation.y -= rotationStep;

		try
		{
			vsEngine.Render(scene0, camera0);
		}
		catch (const std::exception& error)
		{
			vsEngine.SetMouseCaptured(false);
			MessageBoxA(
				hwnd,
				error.what(),
				"Rendering failed",
				MB_OK | MB_ICONERROR
			);

			running = false;
		}

	}

	vsEngine.SetMouseCaptured(false);
	if (IsWindow(hwnd))
		DestroyWindow(hwnd);
	return static_cast<int>(msg.wParam);
}
