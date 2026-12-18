#include "pch.h"
#include "framework.h"
#include "VoxelSpace64.h"
#include <thread>

namespace VS64
{
    bool VoxelSpace64::Initialize(HWND hwnd)
    {
        ResetTimer();
        if (!input.Initialize(hwnd))
            return false;
        if (!renderer.Initialize(hwnd))
        {
            input.Shutdown();
            return false;
        }
        return true;
    }

    void VoxelSpace64::BeginFrame()
    {
        renderer.PollTerrainFeedback();
        if (timerStarted && frameRateLimit != 0)
        {
            const auto interval = std::chrono::ceil<std::chrono::steady_clock::duration>(
                std::chrono::duration<double>(1.0 / frameRateLimit));
            // Account for work already done; do not add a whole frame's sleep.
            std::this_thread::sleep_until(previousFrame + interval);
        }

        // Include any limiter sleep in the game's delta time.
        const auto now = std::chrono::steady_clock::now();
        deltaTime = timerStarted
            ? std::chrono::duration<float>(now - previousFrame).count()
            : 0.0f;
        previousFrame = now;
        timerStarted = true;
        input.BeginFrame();
    }

    void VoxelSpace64::SetFrameRateLimit(unsigned int framesPerSecond)
    {
        frameRateLimit = framesPerSecond;
    }

    void VoxelSpace64::SetVSync(bool enabled)
    {
        renderer.SetVSync(enabled);
    }

    void VoxelSpace64::ResetTimer()
    {
        deltaTime = 0.0f;
        timerStarted = false;
    }

    bool VoxelSpace64::ProcessWindowMessage(
        UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result)
    {
        if (message == WM_KILLFOCUS ||
            (message == WM_ACTIVATEAPP && !wParam) ||
            (message == WM_SIZE && wParam == SIZE_MINIMIZED))
            ResetTimer();
        return input.ProcessWindowMessage(message, wParam, lParam, result);
    }

    void VoxelSpace64::Render(Scene& scene, Camera& camera)
    {
        renderer.Render(scene, camera);
    }
}
