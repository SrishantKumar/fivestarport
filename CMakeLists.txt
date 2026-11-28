cmake_minimum_required(VERSION 3.20)
project(GTA5Port LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT WIN32)
    message(FATAL_ERROR "This CMakeLists.txt is for native Windows (x64) builds.")
endif()

set(ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/engine")

add_compile_definitions(
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    _CRT_NONSTDC_NO_WARNINGS
    _ALLOW_COMPILER_AND_STL_VERSION_MISMATCH
    WASM_RT_USE_MMAP=0
    WASM_RT_MEMCHECK_BOUNDS_CHECK=1
    PG_UNCHECKED_MEMORY=1
    PG_LOCAL_MEMORY_BASE=1
    WASM_RT_SKIP_SIGNAL_RECOVERY=1
    WASM_RT_MAX_CALL_STACK_DEPTH=10000
    PG_NATIVE_WINDOWS=1
)

# Check if AOT compiled game engine wasm2c output exists
if(EXISTS "${ENGINE_DIR}/Generated/game.h")
    set(PG_HAS_GENERATED_GAME 1)
    add_compile_definitions(PG_HAS_GENERATED_GAME=1)
    message(STATUS "AOT Game Engine: FOUND in engine/Generated (game.h)")
else()
    set(PG_HAS_GENERATED_GAME 0)
    add_compile_definitions(PG_HAS_GENERATED_GAME=0)
    message(STATUS "AOT Game Engine: NOT found (using stub engine shell)")
endif()

include(FetchContent)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui/imgui.cpp")
    set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
else()
    FetchContent_Declare(
        imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.91.5
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(imgui)
    set(IMGUI_DIR "${imgui_SOURCE_DIR}")
endif()

if(NOT TARGET zlibstatic)
    FetchContent_Declare(
        zlib
        GIT_REPOSITORY https://github.com/madler/zlib.git
        GIT_TAG v1.3.1
        GIT_SHALLOW TRUE
    )
    set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(zlib)
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/compat
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    ${zlib_SOURCE_DIR}
    ${zlib_BINARY_DIR}
    ${ENGINE_DIR}/Generated
    ${ENGINE_DIR}/wabt/include
    ${ENGINE_DIR}/wabt/wasm2c
    ${ENGINE_DIR}/Source
    ${ENGINE_DIR}/simde
    ${ENGINE_DIR}/Vendor/blink
    ${ENGINE_DIR}/Vendor/zstd
)

set(WINDOWS_SOURCES
    src/WinMain.cpp
    src/WinGraphicsHost.cpp
    src/WinInput.cpp
    src/WinAudio.cpp
    src/WinFiles.cpp
    src/WinUI.cpp
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
)

set(ENGINE_SOURCES
    ${ENGINE_DIR}/Source/EngineHost.c
    ${ENGINE_DIR}/Source/NativeASI.c
    ${ENGINE_DIR}/Source/NativeFiles.c
    ${ENGINE_DIR}/Source/NativeThreads.c
    ${ENGINE_DIR}/Source/NativeDecompress.c
    ${ENGINE_DIR}/Source/NativeHudLayout.c
    ${ENGINE_DIR}/Source/NativeMeshRelease.c
    ${ENGINE_DIR}/Source/NativeUserMusic.c
    ${ENGINE_DIR}/Source/WasmFutex.c
    ${ENGINE_DIR}/Source/BCTextureDecoder.c
    ${ENGINE_DIR}/Source/RenderListGuard.c
    ${ENGINE_DIR}/Source/StoredVehicleMods.c
    ${ENGINE_DIR}/Source/NativeStreamingHealth.c
    ${ENGINE_DIR}/Source/NativeThreadCPU.c
    ${ENGINE_DIR}/Source/NativeMemoryBreakdown.c
    ${ENGINE_DIR}/Source/NativeProxy.c
    compat/wasm-rt-stubs.c
)

file(GLOB ALL_GENERATED_SOURCES "${ENGINE_DIR}/Generated/*.c")
set(GENERATED_ENGINE_SOURCES "")
foreach(SRC ${ALL_GENERATED_SOURCES})
    get_filename_component(SRC_NAME ${SRC} NAME)
    if(NOT SRC_NAME MATCHES "^\\._")
        list(APPEND GENERATED_ENGINE_SOURCES ${SRC})
    endif()
endforeach()
if(GENERATED_ENGINE_SOURCES)
    list(APPEND ENGINE_SOURCES ${GENERATED_ENGINE_SOURCES})
    message(STATUS "Including pre-generated AOT engine source files.")
endif()

set(WABT_RUNTIME
    ${ENGINE_DIR}/wabt/wasm2c/wasm-rt-impl.c
    ${ENGINE_DIR}/wabt/wasm2c/wasm-rt-mem-impl.c
    ${ENGINE_DIR}/wabt/wasm2c/wasm-rt-exceptions-impl.c
)
foreach(SRC ${WABT_RUNTIME})
    if(EXISTS ${SRC})
        list(APPEND ENGINE_SOURCES ${SRC})
    endif()
endforeach()

add_executable(GTA5Port WIN32
    ${WINDOWS_SOURCES}
    ${ENGINE_SOURCES}
)

target_link_libraries(GTA5Port PRIVATE
    zlibstatic
    d3d11
    dxgi
    d3dcompiler
    comdlg32
    xinput
    ole32
    shell32
    shlwapi
    uuid
    user32
    gdi32
    advapi32
    winmm
    avrt
    synchronization
    ws2_32
    dwmapi
    imm32
    bcrypt
)

if(MSVC)
    set_property(TARGET GTA5Port PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_options(GTA5Port PRIVATE
        /W3
        /bigobj
        /permissive-
        /EHsc
        /fp:fast
        /wd4996
        /wd4005
        /wd4244
        /wd4267
        /wd4018
        /wd4146
        /wd4756
        /FImsvc_compat.h
        $<$<AND:$<C_COMPILER_ID:MSVC>,$<COMPILE_LANGUAGE:C>>:/experimental:c11atomics>
        $<$<AND:$<C_COMPILER_ID:Clang>,$<COMPILE_LANGUAGE:C>>:-Wno-implicit-function-declaration -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-unused-value -Wno-parentheses-equality>
    )
    target_link_options(GTA5Port PRIVATE "/MANIFEST:NO")
endif()

message(STATUS "Configured GTA5Port native Direct3D 11 Windows build.")
