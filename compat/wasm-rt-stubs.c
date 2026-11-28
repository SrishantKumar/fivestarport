// Windows host stubs for optional macOS-only subsystems (perf counters, online RTC, OIV).
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <time.h>
#include <windows.h>

#ifdef PG_HAS_GENERATED_GAME
#include "HostInternal.h"
#include "WasmFutex.h"
void *pg_win_pointer(void *host, uint64_t address, uint64_t size) {
    return pg_pointer((struct w2c_env *)host, address, size);
}
uint64_t pg_win_mem_size(void *host) {
    return ((struct w2c_env *)host)->memory.size;
}
uint32_t pg_win_atomic_wait32(void *host, uint64_t offset, uint32_t expected, uint64_t timeout) {
    return pg_atomic_wait32(&((struct w2c_env *)host)->memory, offset, expected, timeout);
}
uint32_t pg_win_atomic_notify(void *host, uint64_t offset, uint32_t count) {
    return pg_atomic_notify(&((struct w2c_env *)host)->memory, offset, count);
}
#else
void *pg_win_pointer(void *host, uint64_t address, uint64_t size) { (void)host; (void)address; (void)size; return NULL; }
uint64_t pg_win_mem_size(void *host) { (void)host; return 0; }
uint32_t pg_win_atomic_wait32(void *host, uint64_t offset, uint32_t expected, uint64_t timeout) { (void)host; (void)offset; (void)expected; (void)timeout; return 0; }
uint32_t pg_win_atomic_notify(void *host, uint64_t offset, uint32_t count) { (void)host; (void)offset; (void)count; return 0; }
#endif

#ifdef __cplusplus
extern "C" {
#endif

void PGPerfCountersStart(void) {}

int pg_get_gmtoff(void) {
    TIME_ZONE_INFORMATION tzi;
    DWORD r = GetTimeZoneInformation(&tzi);
    long bias = tzi.Bias;
    if (r == TIME_ZONE_ID_DAYLIGHT) bias += tzi.DaylightBias;
    else if (r == TIME_ZONE_ID_STANDARD) bias += tzi.StandardBias;
    return (int)(-bias * 60);
}

int PGPerfOverlaySample(double *watts, double *cores, double *pShare) {
    if (watts) *watts = 0.0;
    if (cores) *cores = 0.0;
    if (pShare) *pShare = 0.0;
    return 0;
}

// Offline Story & Sandbox mode: network/RTC multiplayer stubs
double pg_net_epoch_ms(void) {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER ui;
    ui.LowPart = ft.dwLowDateTime;
    ui.HighPart = ft.dwHighDateTime;
    // 100ns intervals from 1601-01-01 to 1970-01-01
    return (double)((ui.QuadPart - 116444736000000000ULL) / 10000ULL);
}

double pg_net_utc_ms(void) {
    return pg_net_epoch_ms();
}

uint32_t pg_net_get_pid(void) {
    return (uint32_t)GetCurrentProcessId();
}

uint32_t pg_net_ghost_start(uint64_t a1, uint64_t a2) {
    (void)a1; (void)a2;
    return 0;
}

uint32_t pg_net_start(void *mem, uint64_t memSize, uint64_t a1) {
    (void)mem; (void)memSize; (void)a1;
    return 0;
}

void pg_net_ui(const char *label, int mode) {
    (void)label; (void)mode;
}

void pg_net_push_audio(const float *samples, uint32_t count) {
    (void)samples; (void)count;
}

// Mod archive hooks (stubbed cleanly when no .oiv mods are loaded)
#ifdef PG_HAS_GENERATED_GAME
int pg_mods_for_archive(const char *enginePath, const PGModPiece **pieces) {
#else
typedef struct { const char *inner; uint64_t offset, length; uint32_t low, high; int resource; } PGModPieceStub;
int pg_mods_for_archive(const char *enginePath, const PGModPieceStub **pieces) {
#endif
    (void)enginePath;
    if (pieces) *pieces = NULL;
    return 0;
}
const char *pg_mods_folder_path(void) { return NULL; }
void pg_mod_path_used(const char *path) { (void)path; }
const char *pg_game_index_path(void) { return NULL; }
const char *pg_game_files_version(void) { return "8b0b5899ed"; }
bool pg_mods_archive_path(const char *enginePath, char *out, size_t cap) {
    (void)enginePath; (void)out; (void)cap;
    return false;
}
bool PGModFileProblem(const char *path, char *why, size_t n) {
    (void)path; (void)why; (void)n;
    return false;
}

uint64_t clock_gettime_nsec_np(int clk_id) {
    (void)clk_id;
    static LARGE_INTEGER freq = {0};
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (uint64_t)((now.QuadPart * 1000000000ULL) / (uint64_t)freq.QuadPart);
}

const char *PGSelectedGameLanguage(void) {
    return "english";
}

const char *pg_app_symbol(uintptr_t pc) {
    (void)pc;
    return NULL;
}

uint32_t pg_opus_frame(void *instance, uint64_t st, uint64_t data, uint32_t len, uint64_t pcm, uint32_t frameSize, uint32_t *result) {
    (void)instance; (void)st; (void)data; (void)len; (void)pcm; (void)frameSize; (void)result;
    return 0;
}

#ifdef __cplusplus
}
#endif
