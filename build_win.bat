@echo off
setlocal enabledelayedexpansion

echo ======================================================================
echo   GTA5Port - Native Windows x64 Build (Direct3D 11 + WASAPI + XInput)
echo ======================================================================
echo.

cd /d "%~dp0"

where cmake >nul 2>nul
if errorlevel 1 (
    echo [ERROR] CMake was not found in PATH.
    echo Install Visual Studio 2022 with "Desktop development with C++" or CMake 3.20+.
    exit /b 1
)

set BUILD_TYPE=Release
if not "%~1"=="" set BUILD_TYPE=%~1

echo Configuring CMake (%BUILD_TYPE%)...
cmake -G "Visual Studio 17 2022" -A x64 -B build -S . -DCMAKE_BUILD_TYPE=%BUILD_TYPE%
if errorlevel 1 (
    echo [ERROR] CMake configuration failed.
    exit /b 1
)

echo Building GTA5Port.exe (parallel)...
cmake --build build --config %BUILD_TYPE% --parallel
if errorlevel 1 (
    echo [ERROR] Build failed.
    exit /b 1
)

echo.
echo ======================================================================
echo   Build succeeded!
echo   Executable: build\%BUILD_TYPE%\GTA5Port.exe
echo ======================================================================
endlocal
