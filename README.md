# GTA5Port — Native Windows (x64) Port

Native Windows 10/11 (x64) port of the `fivebrowserport` / `playgta5` AOT engine, supporting **Offline Story Mode** and **Sandbox Mode** with zero browser/Electron overhead.

## Architecture (All inside `windows/`)
- **Graphics (`src/WinGraphicsHost.cpp`, `src/WinShaderTranslate.hpp`):** Direct3D 11 backend consuming the engine's shared-memory graphics command ring (`PGStartGraphics`), with native BC1–BC7 texture support, DXGI swapchain presentation, and automatic WGSL → HLSL → DXBC (`d3dcompiler_47`) shader translation with on-disk caching in `%APPDATA%\GTA5Port\ShaderCache`.
- **Audio (`src/WinAudio.cpp`):** Dedicated WASAPI 48 kHz stereo float audio thread calling `PGFillAudio`.
- **Input (`src/WinInput.cpp`):** Win32 Raw Input (`WM_INPUT`) 360° mouse look with `ClipCursor`, keyboard VK mapping (`PGSetKey`), and XInput gamepad support (`PGUpdateController`).
- **Files & Saves (`src/WinFiles.cpp`):** Local game folder reader (`data/manifest.json`, `data/...`, `b/<build>/shaders/`) implementing `w2c_env_wasm_httpfs_io_start_js` directly from disk, with Story/Sandbox saves stored in `%APPDATA%\GTA5Port\Data\`.
- **Launcher & Overlay (`src/WinUI.cpp`, `src/WinMain.cpp`):** Mode selector (**Story Mode** / **Sandbox Mode**), native Windows folder picker, quality/FPS settings, and in-game ImGui overlay (`F1` or `ESC`) for cheats, vehicle spawner, and settings.
- **POSIX / Apple Compat Shims (`compat/`):** Header-only Win32 shims (`pthread.h`, `unistd.h`, `dirent.h`, `os/lock.h`, `os/os_sync_wait_on_address.h`, `msvc_compat.h`) so `../macos/app/Source` and `../macos/app/Generated` compile unmodified.

## Build on Windows 10 / 11
1. Install **Visual Studio 2022** with the **Desktop development with C++** workload (includes MSVC, Windows SDK, and CMake).
2. Open a terminal in `windows/` and run:
   ```cmd
   build_win.bat
   ```
3. Run `build\Release\GTA5Port.exe`.
4. On first launch, select your game folder (containing `data\manifest.json` and `b\<build>\shaders\`), choose **Story Mode** or **Sandbox Mode**, and click **Launch Game**.

## Controls
- **Mouse & Keyboard:** `WASD` move, `Mouse` look, `LMB`/`RMB` fire/aim, `Space` jump/handbrake, `F` enter/exit vehicle, `E` horn/interact, `ESC` pause & release cursor, `F1` toggle overlay, `F11` / `Alt+Enter` fullscreen.
- **Xbox / XInput Controller:** Plug-and-play.
