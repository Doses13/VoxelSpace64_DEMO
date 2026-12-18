#include "pch.h"
#include "input.h"
#include <vector>

namespace VS64
{
    InputSystem::~InputSystem() { Shutdown(); }

    bool InputSystem::Initialize(HWND hwnd)
    {
        Shutdown();
        if (!IsWindow(hwnd))
            return false;

        // Foreground raw mouse input; keep normal keyboard/button messages.
        RAWINPUTDEVICE mouse = { 0x01, 0x02, 0, hwnd };
        if (!RegisterRawInputDevices(&mouse, 1, sizeof(mouse)))
            return false;
        window = hwnd;
        focused = GetFocus() == hwnd;
        state.focused = focused;
        return true;
    }

    void InputSystem::Shutdown()
    {
        SetMouseCaptured(false);
        if (window)
        {
            RAWINPUTDEVICE mouse = { 0x01, 0x02, RIDEV_REMOVE, nullptr };
            RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
        }
        window = nullptr;
        focused = false;
        ClearState();
    }

    void InputSystem::ClearState()
    {
        keys.fill(false);
        pressed.fill(false);
        released.fill(false);
        buttons.fill(false);
        buttonsPressed.fill(false);
        buttonsReleased.fill(false);
        mouseX = mouseY = 0;
        state = {};
        state.focused = focused;
    }

    void InputSystem::LoseFocus()
    {
        focused = false;
        SetMouseCaptured(false);
        ClearState();
    }

    void InputSystem::BeginFrame()
    {
        // Publish events collected before BeginFrame; repeated queries are stable.
        state.keys = keys;
        state.pressed = pressed;
        state.released = released;
        state.buttons = buttons;
        state.buttonsPressed = buttonsPressed;
        state.buttonsReleased = buttonsReleased;
        state.mouseDelta = { static_cast<float>(mouseX), static_cast<float>(mouseY) };
        state.focused = focused;
        pressed.fill(false);
        released.fill(false);
        buttonsPressed.fill(false);
        buttonsReleased.fill(false);
        mouseX = mouseY = 0;
    }

    bool InputSystem::UpdateCursorClip()
    {
        RECT rect{};
        if (!GetClientRect(window, &rect) || rect.right <= rect.left || rect.bottom <= rect.top)
            return false;
        POINT topLeft{rect.left, rect.top}, bottomRight{rect.right, rect.bottom};
        if (!ClientToScreen(window, &topLeft) || !ClientToScreen(window, &bottomRight))
            return false;
        rect = { topLeft.x, topLeft.y, bottomRight.x, bottomRight.y };
        return ClipCursor(&rect) != FALSE;
    }

    bool InputSystem::SetMouseCaptured(bool captured)
    {
        if (!captured)
        {
            if (mouseCaptured)
            {
                ClipCursor(nullptr);
                SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            }
            mouseCaptured = false;
        }
        else
        {
            if (!window || !focused || IsIconic(window) || !UpdateCursorClip())
                return false;
            mouseCaptured = true;
            SetCursor(nullptr);
        }
        mouseX = mouseY = 0;
        state.mouseDelta = {};
        return true;
    }

    void InputSystem::UpdateKey(unsigned int key, bool down)
    {
        if (!focused || key >= keys.size())
            return;
        if (down && !keys[key]) pressed[key] = true;
        if (!down && keys[key]) released[key] = true;
        keys[key] = down;
    }

    void InputSystem::UpdateButton(MouseButton button, bool down)
    {
        if (!focused)
            return;
        const auto index = static_cast<unsigned char>(button);
        if (down && !buttons[index]) buttonsPressed[index] = true;
        if (!down && buttons[index]) buttonsReleased[index] = true;
        buttons[index] = down;
    }

    void InputSystem::ReadMouse(HRAWINPUT handle)
    {
        if (!focused || !mouseCaptured)
            return;
        UINT bytes = 0;
        if (GetRawInputData(handle, RID_INPUT, nullptr, &bytes, sizeof(RAWINPUTHEADER)) != 0 ||
            bytes < sizeof(RAWINPUTHEADER))
            return;
        std::vector<unsigned char> storage(bytes);
        const UINT read = GetRawInputData(handle, RID_INPUT, storage.data(), &bytes, sizeof(RAWINPUTHEADER));
        if (read == static_cast<UINT>(-1) || read < sizeof(RAWINPUT))
            return;
        const auto* raw = reinterpret_cast<const RAWINPUT*>(storage.data());
        if (raw->header.dwType == RIM_TYPEMOUSE &&
            !(raw->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE))
        {
            mouseX += raw->data.mouse.lLastX;
            mouseY += raw->data.mouse.lLastY;
        }
    }

    bool InputSystem::ProcessWindowMessage(UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result)
    {
        if (!window)
            return false;
        switch (message)
        {
        case WM_SETFOCUS:
            focused = true;
            ClearState();
            break;
        case WM_KILLFOCUS:
            LoseFocus();
            break;
        case WM_ACTIVATEAPP:
            if (!wParam) LoseFocus();
            break;
        case WM_SIZE:
            if (wParam == SIZE_MINIMIZED) LoseFocus();
            else if (mouseCaptured && !UpdateCursorClip()) SetMouseCaptured(false);
            break;
        case WM_MOVE:
            if (mouseCaptured && !UpdateCursorClip()) SetMouseCaptured(false);
            break;
        case WM_ENTERSIZEMOVE:
        case WM_ENTERMENULOOP:
        case WM_CANCELMODE:
            SetMouseCaptured(false);
            ClearState();
            break;
        case WM_KEYDOWN: case WM_SYSKEYDOWN:
            UpdateKey(static_cast<unsigned int>(wParam), true);
            break;
        case WM_KEYUP: case WM_SYSKEYUP:
            UpdateKey(static_cast<unsigned int>(wParam), false);
            break;
        case WM_LBUTTONDOWN: UpdateButton(MouseButton::Left, true); break;
        case WM_LBUTTONUP: UpdateButton(MouseButton::Left, false); break;
        case WM_RBUTTONDOWN: UpdateButton(MouseButton::Right, true); break;
        case WM_RBUTTONUP: UpdateButton(MouseButton::Right, false); break;
        case WM_MBUTTONDOWN: UpdateButton(MouseButton::Middle, true); break;
        case WM_MBUTTONUP: UpdateButton(MouseButton::Middle, false); break;
        case WM_INPUT:
            ReadMouse(reinterpret_cast<HRAWINPUT>(lParam));
            break; // DefWindowProc performs foreground raw-input cleanup.
        case WM_SETCURSOR:
            if (mouseCaptured && LOWORD(lParam) == HTCLIENT)
            {
                SetCursor(nullptr);
                result = TRUE;
                return true;
            }
            break;
        case WM_DESTROY:
            Shutdown();
            break;
        }
        return false;
    }
}
