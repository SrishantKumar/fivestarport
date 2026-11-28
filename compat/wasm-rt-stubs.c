// Windows host stubs for optional macOS-only subsystems (perf counters, online RTC, OIV).
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <time.h>
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

void PGPerfCountersStart(void) {}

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
typedef struct { const char *inner; uint64_t offset, length; uint32_t low, high; int resource; } PGModPieceStub;
int pg_mods_for_archive(const char *enginePath, const PGModPieceStub **pieces) {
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

#ifdef __cplusplus
}
#endif
