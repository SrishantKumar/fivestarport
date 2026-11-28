#pragma once
#include <windows.h>
#include <stdint.h>
#include <stdbool.h>
#include <string>

struct WinSettings {
    std::string gameFolder;     // Root folder containing data/ and b/
    int startMode = 1;          // 1 = Story Mode, 2 = Sandbox Mode
    int frameLimit = 1;         // 0 = Unlimited, 1 = 60 FPS, 2 = 30 FPS
    int qualityPreset = 1;      // 0 = Low, 1 = Normal, 2 = High
    int memoryCapMB = 0;        // 0 = Auto
    bool fullscreen = false;
};

// Settings & paths (WinFiles.cpp)
std::string WinGetAppDataDir();
std::string WinGetSaveDataDir();
std::string WinGetShaderCacheDir();
std::string WinFindShadersDir(const std::string &gameFolder);
bool WinValidateGameFolder(const std::string &folder, std::string &errorOut);
void WinLoadSettings(WinSettings &out);
void WinSaveSettings(const WinSettings &in);

// Graphics (WinGraphicsHost.cpp)
bool WinGraphicsInitWindow(HWND hwnd, int width, int height);
void WinGraphicsResize(int width, int height);
void WinGraphicsSetOverlayCallback(void (*cb)());
void WinGraphicsShutdown();

// Audio (WinAudio.cpp)
bool WinAudioStart();
void WinAudioStop();

// Input (WinInput.cpp)
void WinInputInit(HWND hwnd);
void WinInputProcessRawInput(LPARAM lParam);
void WinInputHandleKey(WPARAM vk, bool down);
void WinInputHandleMouseButton(int button, bool down);
void WinInputHandleMouseWheel(int delta);
void WinInputPollGamepad(double elapsedSeconds);
void WinInputSetCursorCaptured(HWND hwnd, bool captured);
bool WinInputIsCursorCaptured();

// UI (WinUI.cpp)
bool WinPickGameFolderDialog(HWND owner, std::string &outPath);
void WinUIInit(HWND hwnd, const WinSettings &settings);
void WinUIRenderOverlay();
bool WinUIShouldCaptureInput();
bool WinUIIsGameLaunched();
void WinUISetGameLaunched(bool launched);
void WinUIToggleOverlay();
void WinUISetLaunchCallback(void (*cb)(const WinSettings &));
