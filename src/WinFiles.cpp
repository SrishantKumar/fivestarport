#include "WinHost.h"
#include "EngineHost.h"
#include <shlobj.h>
#include <shlwapi.h>
#include <vector>
#include <string>
#include <atomic>
#include <mutex>
#include <cstdio>
#include <cstring>
#include <algorithm>

extern "C" {
void *pg_win_pointer(void *host, uint64_t address, uint64_t size);
uint64_t pg_win_mem_size(void *host);
uint32_t pg_win_atomic_wait32(void *host, uint64_t offset, uint32_t expected, uint64_t timeout);
uint32_t pg_win_atomic_notify(void *host, uint64_t offset, uint32_t count);
}

static std::string g_localDataRoot;
static std::string g_shadersDir;
static std::vector<std::pair<std::string, uint64_t>> g_assetFiles;
static std::atomic<bool> g_assetsConfigured{false};
static std::atomic<uint64_t> g_bytesRead{0};
static std::atomic<uint64_t> g_requestsDone{0};
static std::atomic<uint64_t> g_requestsFailed{0};

static void *g_assetHost = nullptr;
static uint64_t g_assetTable = 0;

static void EnsureDirRecursive(const std::string &path) {
    if (path.empty()) return;
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        char c = path[i];
        cur.push_back(c);
        if ((c == '\\' || c == '/') && cur.size() > 3) {
            CreateDirectoryA(cur.c_str(), nullptr);
        }
    }
    CreateDirectoryA(path.c_str(), nullptr);
}

std::string WinGetAppDataDir() {
    char buf[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_APPDATA, nullptr, 0, buf))) {
        std::string dir = std::string(buf) + "\\GTA5Port";
        EnsureDirRecursive(dir);
        return dir;
    }
    EnsureDirRecursive("GTA5PortData");
    return "GTA5PortData";
}

std::string WinGetSaveDataDir() {
    std::string dir = WinGetAppDataDir() + "\\Data";
    EnsureDirRecursive(dir);
    return dir;
}

std::string WinGetShaderCacheDir() {
    std::string dir = WinGetAppDataDir() + "\\ShaderCache";
    EnsureDirRecursive(dir);
    return dir;
}

static bool FileExists(const std::string &p) {
    DWORD attr = GetFileAttributesA(p.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static bool DirExists(const std::string &p) {
    DWORD attr = GetFileAttributesA(p.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
}

std::string WinFindShadersDir(const std::string &gameFolder) {
    if (gameFolder.empty()) return "";
    // Check <gameFolder>/shaders/index.json
    std::string direct = gameFolder + "\\shaders";
    if (FileExists(direct + "\\index.json")) return direct;
    // Check <gameFolder>/b/<build>/shaders/index.json
    std::string bDir = gameFolder + "\\b";
    if (DirExists(bDir)) {
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA((bDir + "\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != '.') {
                    std::string candidate = bDir + "\\" + fd.cFileName + "\\shaders";
                    if (FileExists(candidate + "\\index.json")) {
                        FindClose(h);
                        return candidate;
                    }
                }
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
    }
    return "";
}

bool WinValidateGameFolder(const std::string &folder, std::string &errorOut) {
    if (folder.empty() || !DirExists(folder)) {
        errorOut = "Selected folder does not exist.";
        return false;
    }
    if (!FileExists(folder + "\\data\\manifest.json")) {
        errorOut = "Missing data\\manifest.json in the selected folder.";
        return false;
    }
    if (WinFindShadersDir(folder).empty()) {
        errorOut = "Missing shaders\\index.json (expected under b\\<build>\\shaders\\).";
        return false;
    }
    return true;
}

void WinLoadSettings(WinSettings &out) {
    std::string ini = WinGetAppDataDir() + "\\settings.ini";
    char buf[MAX_PATH] = {};
    GetPrivateProfileStringA("GTA5Port", "GameFolder", "", buf, MAX_PATH, ini.c_str());
    out.gameFolder = buf;
    out.startMode = GetPrivateProfileIntA("GTA5Port", "StartMode", 1, ini.c_str());
    out.frameLimit = GetPrivateProfileIntA("GTA5Port", "FrameLimit", 1, ini.c_str());
    out.qualityPreset = GetPrivateProfileIntA("GTA5Port", "QualityPreset", 1, ini.c_str());
    out.memoryCapMB = GetPrivateProfileIntA("GTA5Port", "MemoryCapMB", 0, ini.c_str());
    out.fullscreen = GetPrivateProfileIntA("GTA5Port", "Fullscreen", 0, ini.c_str()) != 0;
}

void WinSaveSettings(const WinSettings &in) {
    std::string ini = WinGetAppDataDir() + "\\settings.ini";
    WritePrivateProfileStringA("GTA5Port", "GameFolder", in.gameFolder.c_str(), ini.c_str());
    WritePrivateProfileStringA("GTA5Port", "StartMode", std::to_string(in.startMode).c_str(), ini.c_str());
    WritePrivateProfileStringA("GTA5Port", "FrameLimit", std::to_string(in.frameLimit).c_str(), ini.c_str());
    WritePrivateProfileStringA("GTA5Port", "QualityPreset", std::to_string(in.qualityPreset).c_str(), ini.c_str());
    WritePrivateProfileStringA("GTA5Port", "MemoryCapMB", std::to_string(in.memoryCapMB).c_str(), ini.c_str());
    WritePrivateProfileStringA("GTA5Port", "Fullscreen", in.fullscreen ? "1" : "0", ini.c_str());
}

// Parse "files": [ ["path", size], ... ] from data/manifest.json
static void ParseManifestFiles(const char *manifestPath) {
    g_assetFiles.clear();
    FILE *f = fopen(manifestPath, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 64 * 1024 * 1024) { fclose(f); return; }
    std::string text((size_t)sz, '\0');
    fread(text.data(), 1, (size_t)sz, f);
    fclose(f);

    size_t pos = text.find("\"files\"");
    if (pos == std::string::npos) return;
    pos = text.find('[', pos);
    if (pos == std::string::npos) return;
    pos++;

    while (pos < text.size()) {
        while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\n' || text[pos] == '\r' || text[pos] == '\t' || text[pos] == ',')) pos++;
        if (pos >= text.size() || text[pos] == ']') break;
        if (text[pos] != '[') { pos++; continue; }
        size_t q1 = text.find('"', pos);
        if (q1 == std::string::npos) break;
        size_t q2 = text.find('"', q1 + 1);
        if (q2 == std::string::npos) break;
        std::string rel = text.substr(q1 + 1, q2 - q1 - 1);
        size_t comma = text.find(',', q2);
        if (comma == std::string::npos) break;
        uint64_t fileSize = strtoull(text.c_str() + comma + 1, nullptr, 10);
        g_assetFiles.emplace_back(std::move(rel), fileSize);
        size_t close = text.find(']', comma);
        if (close == std::string::npos) break;
        pos = close + 1;
    }
}

static int64_t ReadLocalAsset(uint32_t id, uint64_t offset, void *dest, uint32_t length) {
    if (id >= g_assetFiles.size() || g_localDataRoot.empty()) return -1;
    std::string rel = g_assetFiles[id].first;
    std::replace(rel.begin(), rel.end(), '/', '\\');
    std::string full = g_localDataRoot + "\\" + rel;

    HANDLE h = CreateFileA(full.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        g_requestsFailed.fetch_add(1, std::memory_order_relaxed);
        return -1;
    }
    LARGE_INTEGER li;
    li.QuadPart = (LONGLONG)offset;
    if (!SetFilePointerEx(h, li, nullptr, FILE_BEGIN)) {
        CloseHandle(h);
        g_requestsFailed.fetch_add(1, std::memory_order_relaxed);
        return -1;
    }
    DWORD got = 0;
    BOOL ok = ReadFile(h, dest, (DWORD)length, &got, nullptr);
    CloseHandle(h);
    if (!ok) {
        g_requestsFailed.fetch_add(1, std::memory_order_relaxed);
        return -1;
    }
    g_bytesRead.fetch_add(got, std::memory_order_relaxed);
    g_requestsDone.fetch_add(1, std::memory_order_relaxed);
    return (int64_t)got;
}

static DWORD WINAPI AssetWorkerThread(LPVOID param) {
    (void)param;
    auto *table = reinterpret_cast<std::atomic<int32_t> *>(pg_win_pointer(g_assetHost, g_assetTable, 64));
    for (;;) {
        int32_t bell = table[0].load(std::memory_order_acquire);
        int count = table[1].load(std::memory_order_acquire);
        if (count < 0 || count > 4096) return 0;

        for (int i = 0; i < count; i++) {
            uint64_t address = g_assetTable + (16ULL + (uint64_t)i * 16ULL) * 4ULL;
            auto *slot = reinterpret_cast<std::atomic<int32_t> *>(pg_win_pointer(g_assetHost, address, 64));
            int32_t expected = 1;
            if (!slot[0].compare_exchange_strong(expected, 3, std::memory_order_acq_rel)) continue;

            uint32_t id = (uint32_t)slot[1].load(std::memory_order_acquire);
            uint32_t len = (uint32_t)slot[6].load(std::memory_order_acquire);
            uint64_t off = (uint32_t)slot[2].load(std::memory_order_acquire) |
                           ((uint64_t)(uint32_t)slot[3].load(std::memory_order_acquire) << 32);
            uint64_t dest = (uint32_t)slot[4].load(std::memory_order_acquire) |
                            ((uint64_t)(uint32_t)slot[5].load(std::memory_order_acquire) << 32);

            uint64_t memSize = pg_win_mem_size(g_assetHost);
            int64_t result = -1;
            if (dest <= memSize && (uint64_t)len <= memSize - dest) {
                result = ReadLocalAsset(id, off, pg_win_pointer(g_assetHost, dest, len), len);
            }
            slot[7].store((int32_t)result, std::memory_order_release);
            slot[0].store(2, std::memory_order_release);
            pg_win_atomic_notify(g_assetHost, address, UINT32_MAX);
        }
        pg_win_atomic_wait32(g_assetHost, g_assetTable, (uint32_t)bell, 10000000);
    }
    return 0;
}

extern "C" {

void PGSetLocalGameFolder(const char *dataPath) {
    g_localDataRoot = dataPath ? dataPath : "";
}

bool PGUsingLocalGameFolder(void) {
    return !g_localDataRoot.empty();
}

const char *pg_assets_manifest_override(void) {
    return nullptr;
}

void pg_assets_configure(const char *manifest, const char *root) {
    (void)root;
    if (g_assetsConfigured.exchange(true)) return;
    if (manifest) ParseManifestFiles(manifest);
    char line[192];
    snprintf(line, sizeof line, "Windows local asset reader configured: %zu files in manifest.", g_assetFiles.size());
    pg_log(line);
}

void pg_assets_prewarm(void) {}

void w2c_env_wasm_httpfs_io_start_js(void *host, uint64_t table) {
    if (g_assetTable) return;
    g_assetHost = host;
    g_assetTable = table;
    pg_log("Native Windows asset request queue attached.");
    for (int i = 0; i < 6; i++) {
        HANDLE th = CreateThread(nullptr, 0, AssetWorkerThread, (LPVOID)(intptr_t)i, 0, nullptr);
        if (th) CloseHandle(th);
    }
}

void PGAssetHealth(uint64_t out[6]) {
    if (!out) return;
    out[0] = g_requestsDone.load(std::memory_order_relaxed);
    out[1] = g_requestsFailed.load(std::memory_order_relaxed);
    out[2] = g_bytesRead.load(std::memory_order_relaxed);
    out[3] = 0;
    out[4] = 0;
    out[5] = 0;
}

} // extern "C"
