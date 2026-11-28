#include "WinHost.h"
#include "EngineHost.h"
#include "imgui_impl_win32.h"
#include <objbase.h>
#include <string>
#include <vector>
#include <chrono>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
void WinUIAddLog(const char *msg);
void WinGraphicsRenderLauncherFrame();
void WinGraphicsSetShadersDir(const std::string &dir);

static HWND g_hwnd = nullptr;
static bool g_fullscreen = false;
static WINDOWPLACEMENT g_wpPrev{sizeof(WINDOWPLACEMENT)};
static WinSettings g_launchSettings;

static void ToggleFullscreen(HWND hwnd) {
    DWORD style = GetWindowLong(hwnd, GWL_STYLE);
    if (!g_fullscreen) {
        MONITORINFO mi{sizeof(MONITORINFO)};
        if (GetWindowPlacement(hwnd, &g_wpPrev) && GetMonitorInfo(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLong(hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            g_fullscreen = true;
        }
    } else {
        SetWindowLong(hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(hwnd, &g_wpPrev);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        g_fullscreen = false;
    }
}

static void EngineLogCb(const char *msg, void *) {
    WinUIAddLog(msg);
    OutputDebugStringA(msg);
    OutputDebugStringA("\n");
}

static DWORD WINAPI EngineStartThread(LPVOID) {
    RECT rc{};
    GetClientRect(g_hwnd, &rc);
    int w = rc.right > 0 ? rc.right : 1280;
    int h = rc.bottom > 0 ? rc.bottom : 720;

    std::string dataDir = g_launchSettings.gameFolder + "\\data";
    std::string manifest = dataDir + "\\manifest.json";
    std::string saveRoot = WinGetSaveDataDir();
    std::string shadersDir = WinFindShadersDir(g_launchSettings.gameFolder);

    WinGraphicsSetShadersDir(shadersDir);
    PGSetLocalGameFolder(dataDir.c_str());
    PGSetStartMode(g_launchSettings.startMode);
    PGSetMultiplayerMode(false);
    if (g_launchSettings.memoryCapMB > 0) PGSetMemoryCap(g_launchSettings.memoryCapMB);

    std::vector<const char *> qflags;
    if (g_launchSettings.qualityPreset == 0) {
        qflags = { "-shadowQuality=0", "-textureQuality=0", "-shaderQuality=0" };
    } else if (g_launchSettings.qualityPreset == 2) {
        qflags = { "-shadowQuality=2", "-textureQuality=2", "-shaderQuality=2" };
    } else {
        qflags = { "-shadowQuality=1", "-textureQuality=1", "-shaderQuality=1" };
    }
    PGConfigureEngine(qflags.data(), (unsigned)qflags.size(), w, h, g_launchSettings.frameLimit);

    WinAudioStart();
    PGStartEngine(manifest.c_str(), saveRoot.c_str(), EngineLogCb, nullptr);
    return 0;
}

static void OnLaunchGame(const WinSettings &s) {
    g_launchSettings = s;
    HANDLE th = CreateThread(nullptr, 0, EngineStartThread, nullptr, 0, nullptr);
    if (th) CloseHandle(th);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (!WinUIShouldCaptureInput() && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam))
        return true;

    switch (msg) {
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            WinGraphicsResize(LOWORD(lParam), HIWORD(lParam));
        }
        return 0;
    case WM_INPUT:
        WinInputProcessRawInput(lParam);
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (wParam == VK_F1) {
            WinUIToggleOverlay();
            return 0;
        }
        if (wParam == VK_ESCAPE && WinUIIsGameLaunched()) {
            WinUIToggleOverlay();
            return 0;
        }
        if (wParam == VK_F11 || (wParam == VK_RETURN && (GetKeyState(VK_MENU) & 0x8000))) {
            ToggleFullscreen(hwnd);
            return 0;
        }
        WinInputHandleKey(wParam, true);
        return 0;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        WinInputHandleKey(wParam, false);
        return 0;
    case WM_LBUTTONDOWN: WinInputHandleMouseButton(0, true); return 0;
    case WM_LBUTTONUP:   WinInputHandleMouseButton(0, false); return 0;
    case WM_RBUTTONDOWN: WinInputHandleMouseButton(1, true); return 0;
    case WM_RBUTTONUP:   WinInputHandleMouseButton(1, false); return 0;
    case WM_MBUTTONDOWN: WinInputHandleMouseButton(2, true); return 0;
    case WM_MBUTTONUP:   WinInputHandleMouseButton(2, false); return 0;
    case WM_MOUSEWHEEL:  WinInputHandleMouseWheel(GET_WHEEL_DELTA_WPARAM(wParam)); return 0;
    case WM_KILLFOCUS:
        if (WinUIIsGameLaunched()) WinInputSetCursorCaptured(hwnd, false);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSEXW wc{sizeof(WNDCLASSEXW)};
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"GTA5PortWindow";
    RegisterClassExW(&wc);

    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"GTA5Port - Native Windows (Direct3D 11)",
                             WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1280, 720,
                             nullptr, nullptr, hInstance, nullptr);
    if (!g_hwnd) return 1;

    if (!WinGraphicsInitWindow(g_hwnd, 1280, 720)) {
        MessageBoxW(g_hwnd, L"Failed to initialize Direct3D 11.", L"GTA5Port Error", MB_ICONERROR);
        return 1;
    }

    WinSettings settings;
    WinLoadSettings(settings);

    WinInputInit(g_hwnd);
    WinUIInit(g_hwnd, settings);
    WinUISetLaunchCallback(OnLaunchGame);
    WinGraphicsSetOverlayCallback(WinUIRenderOverlay);

    ShowWindow(g_hwnd, nCmdShow);
    UpdateWindow(g_hwnd);

    auto lastTime = std::chrono::steady_clock::now();
    MSG msg{};
    while (msg.message != WM_QUIT) {
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        auto now = std::chrono::steady_clock::now();
        double dt = std::chrono::duration<double>(now - lastTime).count();
        lastTime = now;

        if (WinUIIsGameLaunched()) {
            WinInputPollGamepad(dt);
            Sleep(4);
        } else {
            WinGraphicsRenderLauncherFrame();
        }
    }

    WinAudioStop();
    WinGraphicsShutdown();
    CoUninitialize();
    return 0;
}
