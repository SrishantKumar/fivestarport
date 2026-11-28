#include "WinHost.h"
#include "EngineHost.h"
#include <xinput.h>
#include <cmath>
#include <vector>

static bool g_cursorCaptured = false;
static int32_t g_mouseButtons = 0;

void WinInputInit(HWND hwnd) {
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01; // Generic Desktop Controls
    rid.usUsage = 0x02;     // Mouse
    rid.dwFlags = 0;
    rid.hwndTarget = hwnd;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));
}

void WinInputSetCursorCaptured(HWND hwnd, bool captured) {
    if (g_cursorCaptured == captured) return;
    g_cursorCaptured = captured;
    if (captured && hwnd) {
        RECT r{};
        GetClientRect(hwnd, &r);
        POINT tl{r.left, r.top}, br{r.right, r.bottom};
        ClientToScreen(hwnd, &tl);
        ClientToScreen(hwnd, &br);
        RECT clip{tl.x, tl.y, br.x, br.y};
        ClipCursor(&clip);
        while (ShowCursor(FALSE) >= 0) {}
    } else {
        ClipCursor(nullptr);
        while (ShowCursor(TRUE) < 0) {}
        PGReleaseAllKeys();
        g_mouseButtons = 0;
        PGMouseInput(0, 0, 0);
    }
    PGSetMouseFocus(true, captured);
}

bool WinInputIsCursorCaptured() {
    return g_cursorCaptured;
}

void WinInputProcessRawInput(LPARAM lParam) {
    if (!g_cursorCaptured) return;
    UINT size = 0;
    GetRawInputData((HRAWINPUT)lParam, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
    if (size == 0 || size > 4096) return;
    uint8_t buf[4096];
    if (GetRawInputData((HRAWINPUT)lParam, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER)) != size) return;

    RAWINPUT *raw = reinterpret_cast<RAWINPUT *>(buf);
    if (raw->header.dwType != RIM_TYPEMOUSE) return;
    const RAWMOUSE &m = raw->data.mouse;

    int32_t dx = (m.usFlags & MOUSE_MOVE_ABSOLUTE) ? 0 : (int32_t)m.lLastX;
    int32_t dy = (m.usFlags & MOUSE_MOVE_ABSOLUTE) ? 0 : (int32_t)m.lLastY;

    if (m.usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN)   g_mouseButtons |= 1;
    if (m.usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP)     g_mouseButtons &= ~1;
    if (m.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN)  g_mouseButtons |= 2;
    if (m.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_UP)    g_mouseButtons &= ~2;
    if (m.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN) g_mouseButtons |= 4;
    if (m.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_UP)   g_mouseButtons &= ~4;

    if (dx != 0 || dy != 0 || (m.usButtonFlags & 0x3F)) {
        PGMouseInput(dx, dy, g_mouseButtons);
    }
    if (m.usButtonFlags & RI_MOUSE_WHEEL) {
        SHORT wheelDelta = (SHORT)m.usButtonData;
        PGMouseWheel((int32_t)(wheelDelta / WHEEL_DELTA));
    }
}

void WinInputHandleKey(WPARAM vk, bool down) {
    if (!g_cursorCaptured && down) return;
    if (vk < 256) {
        PGSetKey((uint8_t)vk, down);
        PGAsiSetKey((int)vk, down);
    }
}

void WinInputHandleMouseButton(int button, bool down) {
    if (!g_cursorCaptured) return;
    int bit = (button == 0) ? 1 : (button == 1) ? 2 : 4;
    if (down) g_mouseButtons |= bit;
    else g_mouseButtons &= ~bit;
    PGMouseInput(0, 0, g_mouseButtons);
}

void WinInputHandleMouseWheel(int delta) {
    if (!g_cursorCaptured) return;
    PGMouseWheel(delta / WHEEL_DELTA);
}

static float NormalizeStick(SHORT val, SHORT deadzone) {
    float f = (float)val;
    if (std::fabs(f) < (float)deadzone) return 0.0f;
    float sign = (f > 0.0f) ? 1.0f : -1.0f;
    float norm = (std::fabs(f) - deadzone) / (32767.0f - deadzone);
    return sign * (norm > 1.0f ? 1.0f : norm);
}

void WinInputPollGamepad(double elapsedSeconds) {
    XINPUT_STATE st{};
    if (XInputGetState(0, &st) != ERROR_SUCCESS) return;

    PGControllerState cs{};
    cs.leftX  = NormalizeStick(st.Gamepad.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
    cs.leftY  = NormalizeStick(st.Gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
    cs.rightX = NormalizeStick(st.Gamepad.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
    cs.rightY = NormalizeStick(st.Gamepad.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
    cs.leftTrigger  = (st.Gamepad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) ? (st.Gamepad.bLeftTrigger / 255.0f) : 0.0f;
    cs.rightTrigger = (st.Gamepad.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) ? (st.Gamepad.bRightTrigger / 255.0f) : 0.0f;

    // EngineHost.h: buttons: A B X Y LB RB Menu Up Down Left Right in bits 0...10
    WORD b = st.Gamepad.wButtons;
    if (b & XINPUT_GAMEPAD_A)              cs.buttons |= (1u << 0);
    if (b & XINPUT_GAMEPAD_B)              cs.buttons |= (1u << 1);
    if (b & XINPUT_GAMEPAD_X)              cs.buttons |= (1u << 2);
    if (b & XINPUT_GAMEPAD_Y)              cs.buttons |= (1u << 3);
    if (b & XINPUT_GAMEPAD_LEFT_SHOULDER)  cs.buttons |= (1u << 4);
    if (b & XINPUT_GAMEPAD_RIGHT_SHOULDER) cs.buttons |= (1u << 5);
    if (b & XINPUT_GAMEPAD_START)          cs.buttons |= (1u << 6);
    if (b & XINPUT_GAMEPAD_DPAD_UP)        cs.buttons |= (1u << 7);
    if (b & XINPUT_GAMEPAD_DPAD_DOWN)      cs.buttons |= (1u << 8);
    if (b & XINPUT_GAMEPAD_DPAD_LEFT)      cs.buttons |= (1u << 9);
    if (b & XINPUT_GAMEPAD_DPAD_RIGHT)     cs.buttons |= (1u << 10);

    PGUpdateController(cs, elapsedSeconds);
}
