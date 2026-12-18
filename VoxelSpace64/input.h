#pragma once

#include <Windows.h>
#include <array>
#include <cstdint>

namespace VS64
{
    enum class Key : unsigned char
    {
        W = 'W', A = 'A', S = 'S', D = 'D',
        Space = VK_SPACE, Control = VK_CONTROL, Shift = VK_SHIFT,
        Escape = VK_ESCAPE, Tab = VK_TAB, F1 = VK_F1, F2 = VK_F2, F3 = VK_F3, F4 = VK_F4, F5 = VK_F5, F6 = VK_F6,
        F7 = VK_F7, F8 = VK_F8, F9 = VK_F9, F10 = VK_F10, F11 = VK_F11, Home = VK_HOME
    };

    enum class MouseButton : unsigned char { Left, Right, Middle };

    struct MouseMotion
    {
        float x = 0.0f;
        float y = 0.0f;
    };

    class InputState
    {
    public:
        bool KeyDown(Key key) const { return keys[static_cast<unsigned char>(key)]; }
        bool KeyPressed(Key key) const { return pressed[static_cast<unsigned char>(key)]; }
        bool KeyReleased(Key key) const { return released[static_cast<unsigned char>(key)]; }
        bool MouseDown(MouseButton button) const { return buttons[static_cast<unsigned char>(button)]; }
        bool MousePressed(MouseButton button) const { return buttonsPressed[static_cast<unsigned char>(button)]; }
        bool MouseReleased(MouseButton button) const { return buttonsReleased[static_cast<unsigned char>(button)]; }
        MouseMotion MouseDelta() const { return mouseDelta; }
        bool Focused() const { return focused; }

    private:
        friend class InputSystem;
        std::array<bool, 256> keys{}, pressed{}, released{};
        std::array<bool, 3> buttons{}, buttonsPressed{}, buttonsReleased{};
        MouseMotion mouseDelta;
        bool focused = false;
    };

    class InputSystem
    {
    public:
        InputSystem() = default;
        InputSystem(const InputSystem&) = delete;
        InputSystem& operator=(const InputSystem&) = delete;
        ~InputSystem();

        bool Initialize(HWND hwnd);
        void Shutdown();
        void BeginFrame();
        const InputState& State() const { return state; }
        bool SetMouseCaptured(bool captured);
        bool MouseCaptured() const { return mouseCaptured; }
        // Unhandled messages, including WM_INPUT, must reach DefWindowProc.
        bool ProcessWindowMessage(UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result);

    private:
        void ClearState();
        void LoseFocus();
        bool UpdateCursorClip();
        void ReadMouse(HRAWINPUT handle);
        void UpdateKey(unsigned int key, bool down);
        void UpdateButton(MouseButton button, bool down);

        HWND window = nullptr;
        bool focused = false;
        bool mouseCaptured = false;
        InputState state;
        std::array<bool, 256> keys{}, pressed{}, released{};
        std::array<bool, 3> buttons{}, buttonsPressed{}, buttonsReleased{};
        std::int64_t mouseX = 0, mouseY = 0;
    };
}
