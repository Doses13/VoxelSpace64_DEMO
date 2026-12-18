#pragma once

#include "scene.h"
#include "renderer.h"
#include "input.h"
#include "cameraController.h"
#include "voxelTerrain.h"
#include "terrainGenerator.h"
#include <chrono>

namespace VS64
{
	class VoxelSpace64
	{
	public:
		VoxelSpace64() = default;
		VoxelSpace64(const VoxelSpace64&) = delete;				// Prevent copying
		VoxelSpace64& operator=(const VoxelSpace64&) = delete;	// Prevent assignment
		~VoxelSpace64() = default;

		bool Initialize(HWND hwnd);
		// Call once before game logic. DeltaTime is seconds and stays fixed for the frame.
		void BeginFrame();
		float DeltaTime() const { return deltaTime; }
		// Maximum frame starts per second. Zero disables the software cap.
		void SetFrameRateLimit(unsigned int framesPerSecond);
		void SetVSync(bool enabled);
		const InputState& Input() const { return input.State(); }
		bool SetMouseCaptured(bool captured) { return input.SetMouseCaptured(captured); }
		bool MouseCaptured() const { return input.MouseCaptured(); }
		bool ProcessWindowMessage(UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result);
		// Restart timing after a pause. The first subsequent frame has zero delta.
		void ResetTimer();
		void Render(Scene& scene, Camera& camera);
	private:
		Renderer renderer;
		InputSystem input;
		std::chrono::steady_clock::time_point previousFrame;
		float deltaTime = 0.0f;
		bool timerStarted = false;
		unsigned int frameRateLimit = 0;
	};
}
