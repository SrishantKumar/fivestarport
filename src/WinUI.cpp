#include "WinHost.h"
#include "EngineHost.h"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include <shobjidl.h>
#include <d3d11.h>
#include <xinput.h>
#include <mutex>
#include <vector>
#include <string>

ID3D11Device *WinGraphicsGetDevice();
ID3D11DeviceContext *WinGraphicsGetContext();

static HWND g_hwnd = nullptr;
static WinSettings g_settings;
static std::string g_folderError;
static bool g_folderValid = false;
static bool g_gameLaunched = false;
static bool g_showOverlay = true;
static bool g_showSettingsModal = false;
static int g_sandboxMap = 0; // 0 = Los Santos (mode 2), 1 = Test Level (mode 3)
static void (*g_launchCb)(const WinSettings &) = nullptr;

static std::mutex g_logLock;
static std::vector<std::string> g_logs;

static int g_timeHour = 12;
static int g_weatherIdx = 0;
static int g_cashAmount = 1000000;
static char g_vehFilter[64] = "";

void WinUIAddLog(const char *msg) {
    if (!msg) return;
    std::lock_guard<std::mutex> lock(g_logLock);
    g_logs.emplace_back(msg);
    if (g_logs.size() > 300) g_logs.erase(g_logs.begin(), g_logs.begin() + 100);
}

bool WinPickGameFolderDialog(HWND owner, std::string &outPath) {
    IFileOpenDialog *dlg = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dlg));
    if (FAILED(hr) || !dlg) return false;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST);
    dlg->SetTitle(L"Select GTA V Game Folder (containing data\\ and b\\)");
    bool ok = false;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem *item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)) && item) {
            PWSTR wpath = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &wpath)) && wpath) {
                int len = WideCharToMultiByte(CP_UTF8, 0, wpath, -1, nullptr, 0, nullptr, nullptr);
                if (len > 0) {
                    outPath.resize((size_t)len - 1);
                    WideCharToMultiByte(CP_UTF8, 0, wpath, -1, outPath.data(), len, nullptr, nullptr);
                    ok = true;
                }
                CoTaskMemFree(wpath);
            }
            item->Release();
        }
    }
    dlg->Release();
    return ok;
}

static void ApplyTheme() {
    ImGuiStyle &st = ImGui::GetStyle();
    st.WindowRounding = 12.0f;
    st.ChildRounding = 12.0f;
    st.FrameRounding = 8.0f;
    st.GrabRounding = 8.0f;
    st.WindowPadding = ImVec2(16, 16);
    st.FramePadding = ImVec2(12, 8);
    st.ItemSpacing = ImVec2(10, 10);

    ImVec4 *c = st.Colors;
    c[ImGuiCol_WindowBg]         = ImVec4(0.08f, 0.09f, 0.11f, 0.92f);
    c[ImGuiCol_ChildBg]          = ImVec4(0.11f, 0.12f, 0.15f, 0.78f);
    c[ImGuiCol_Border]           = ImVec4(1.00f, 1.00f, 1.00f, 0.10f);
    c[ImGuiCol_FrameBg]          = ImVec4(0.16f, 0.18f, 0.22f, 0.85f);
    c[ImGuiCol_FrameBgHovered]   = ImVec4(0.22f, 0.25f, 0.30f, 0.95f);
    c[ImGuiCol_Button]           = ImVec4(0.18f, 0.20f, 0.25f, 0.85f);
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.25f, 0.28f, 0.34f, 0.95f);
    c[ImGuiCol_ButtonActive]     = ImVec4(0.30f, 0.34f, 0.42f, 1.00f);
    c[ImGuiCol_Header]           = ImVec4(0.20f, 0.52f, 0.34f, 0.55f);
    c[ImGuiCol_HeaderHovered]    = ImVec4(0.24f, 0.62f, 0.40f, 0.75f);
}

void WinUIInit(HWND hwnd, const WinSettings &settings) {
    g_hwnd = hwnd;
    g_settings = settings;
    if (g_settings.startMode == 3) {
        g_settings.startMode = 2;
        g_sandboxMap = 1;
    }
    g_folderValid = WinValidateGameFolder(g_settings.gameFolder, g_folderError);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ApplyTheme();

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(WinGraphicsGetDevice(), WinGraphicsGetContext());
}

void WinUISetLaunchCallback(void (*cb)(const WinSettings &)) { g_launchCb = cb; }
bool WinUIIsGameLaunched() { return g_gameLaunched; }
void WinUISetGameLaunched(bool launched) { g_gameLaunched = launched; }
bool WinUIShouldCaptureInput() { return g_gameLaunched && !g_showOverlay; }

void WinUIToggleOverlay() {
    if (!g_gameLaunched) return;
    g_showOverlay = !g_showOverlay;
    WinInputSetCursorCaptured(g_hwnd, !g_showOverlay);
}

static void RenderHomeLauncher() {
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
    ImGui::Begin("##HomeBackdrop", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBringToFrontOnFocus);

    float W = vp->Size.x;
    float H = vp->Size.y;
    float colW = (W * 0.42f < 440.0f) ? (W * 0.42f > 320.0f ? W * 0.42f : 320.0f) : 440.0f;
    float leftX = 28.0f;

    // Top-right Settings glass button (HomeView.swift style)
    ImGui::SetCursorPos(ImVec2(W - 128.0f, 18.0f));
    if (ImGui::Button("Settings", ImVec2(108.0f, 34.0f))) {
        g_showSettingsModal = true;
    }

    // Left Column (Header, Files Card, Mode Cards, Map Chips, Play Button, Controller Status)
    float colH = 470.0f;
    float startY = (H - colH) * 0.5f;
    if (startY < 24.0f) startY = 24.0f;

    ImGui::SetCursorPos(ImVec2(leftX, startY));
    ImGui::BeginChild("##HomeLeftCol", ImVec2(colW, H - startY - 20.0f), false);

    // Header: Rounded badge + GTA V + Native Windows
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.15f, 0.55f, 0.32f, 1.0f));
    ImGui::BeginChild("##IconBadge", ImVec2(52, 52), true);
    ImGui::SetCursorPos(ImVec2(12, 16));
    ImGui::Text("V");
    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::SameLine(0, 14.0f);
    ImGui::BeginGroup();
    ImGui::SetWindowFontScale(1.8f);
    ImGui::Text("GTA V");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::TextColored(ImVec4(0.68f, 0.72f, 0.78f, 1.0f), "Native Windows (Direct3D 11) · v1.0");
    ImGui::EndGroup();

    ImGui::Dummy(ImVec2(0, 10));

    // Game Files Card (clickable glass card)
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.14f, 0.18f, 0.90f));
    ImGui::BeginChild("##FilesCard", ImVec2(colW, 74), true);
    ImGui::TextColored(g_folderValid ? ImVec4(0.30f, 0.88f, 0.45f, 1.0f) : ImVec4(0.98f, 0.68f, 0.25f, 1.0f),
                       g_folderValid ? "Game Files Ready" : "Select Game Folder");
    ImGui::SameLine(colW - 96.0f);
    if (ImGui::SmallButton("Browse...")) {
        std::string picked;
        if (WinPickGameFolderDialog(g_hwnd, picked)) {
            g_settings.gameFolder = picked;
            g_folderValid = WinValidateGameFolder(g_settings.gameFolder, g_folderError);
            WinSaveSettings(g_settings);
        }
    }
    if (g_folderValid) {
        ImGui::TextWrapped("%s", g_settings.gameFolder.c_str());
    } else {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.45f, 1.0f), "%s", g_folderError.c_str());
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::Dummy(ImVec2(0, 4));

    // Mode Cards (Story Mode vs Sandbox Mode)
    float cardW = (colW - 10.0f) * 0.5f;
    for (int m = 0; m < 2; m++) {
        int modeVal = (m == 0) ? 1 : 2;
        bool selected = (g_settings.startMode == modeVal);
        if (m == 1) ImGui::SameLine(0, 10.0f);
        ImGui::PushStyleColor(ImGuiCol_Button, selected ? ImVec4(0.18f, 0.48f, 0.30f, 0.95f) : ImVec4(0.13f, 0.15f, 0.19f, 0.85f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, selected ? ImVec4(0.22f, 0.56f, 0.36f, 1.0f) : ImVec4(0.19f, 0.22f, 0.27f, 0.95f));
        if (ImGui::Button(m == 0 ? "Story Mode" : "Sandbox Mode", ImVec2(cardW, 54))) {
            g_settings.startMode = modeVal;
            WinSaveSettings(g_settings);
        }
        ImGui::PopStyleColor(2);
    }

    if (g_settings.startMode == 1) {
        ImGui::TextColored(ImVec4(0.68f, 0.72f, 0.78f, 1.0f), "Offline Story Mode: continues your latest save or starts Prologue.");
    } else {
        ImGui::TextColored(ImVec4(0.68f, 0.72f, 0.78f, 1.0f), "Sandbox Mode: free roam with vehicle spawner & cheats.");
        ImGui::Text("Map:");
        ImGui::SameLine();
        if (ImGui::RadioButton("Los Santos", g_sandboxMap == 0)) g_sandboxMap = 0;
        ImGui::SameLine();
        if (ImGui::RadioButton("Test Level", g_sandboxMap == 1)) g_sandboxMap = 1;
    }

    ImGui::Dummy(ImVec2(0, 6));

    // Primary Play Button
    ImGui::BeginDisabled(!g_folderValid);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.65f, 0.36f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.74f, 0.42f, 1.0f));
    if (ImGui::Button("Play", ImVec2(colW, 46))) {
        WinSettings launch = g_settings;
        if (launch.startMode == 2 && g_sandboxMap == 1) launch.startMode = 3;
        WinSaveSettings(g_settings);
        g_gameLaunched = true;
        g_showOverlay = false;
        if (g_launchCb) g_launchCb(launch);
        WinInputSetCursorCaptured(g_hwnd, true);
    }
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();

    // Controller status line
    XINPUT_STATE xst{};
    bool padConnected = (XInputGetState(0, &xst) == ERROR_SUCCESS);
    ImGui::TextColored(ImVec4(0.55f, 0.59f, 0.65f, 1.0f),
                       padConnected ? "Xbox / XInput controller connected." : "Keyboard & Mouse ready (Raw Input).");

    ImGui::EndChild();

    // Right Column: Live Engine Log Panel (HomeView.swift log view)
    float logX = leftX + colW + 20.0f;
    float logW = W - logX - 20.0f;
    if (logW > 200.0f) {
        ImGui::SetCursorPos(ImVec2(logX, 64.0f));
        ImGui::BeginChild("##HomeLogPanel", ImVec2(logW, H - 84.0f), true);
        ImGui::TextColored(ImVec4(0.68f, 0.72f, 0.78f, 1.0f), "Engine Log");
        ImGui::Separator();
        std::lock_guard<std::mutex> lock(g_logLock);
        for (const auto &l : g_logs) ImGui::TextUnformatted(l.c_str());
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
        ImGui::EndChild();
    }

    // Settings Modal
    if (g_showSettingsModal) {
        ImGui::OpenPopup("Settings");
        g_showSettingsModal = false;
    }
    if (ImGui::BeginPopupModal("Settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const char *fpsItems[] = { "Unlimited", "60 FPS", "30 FPS" };
        ImGui::Combo("Frame Limit", &g_settings.frameLimit, fpsItems, 3);
        const char *qualItems[] = { "Low", "Normal", "High" };
        ImGui::Combo("Graphics Quality", &g_settings.qualityPreset, qualItems, 3);
        ImGui::InputInt("Memory Cap (MB, 0=Auto)", &g_settings.memoryCapMB);
        if (ImGui::Button("Save & Close", ImVec2(140, 0))) {
            WinSaveSettings(g_settings);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::End();
    ImGui::PopStyleColor();
}

void WinUIRenderOverlay() {
    if (!g_showOverlay && g_gameLaunched) return;

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    if (!g_gameLaunched) {
        RenderHomeLauncher();
    } else {
        ImGui::SetNextWindowSize(ImVec2(520, 460), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("GTA5Port Overlay (F1 / ESC to resume)", &g_showOverlay)) {
            if (ImGui::Button("Resume Game")) {
                g_showOverlay = false;
                WinInputSetCursorCaptured(g_hwnd, true);
            }
            ImGui::SameLine();
            if (ImGui::Combo("FPS Limit", &g_settings.frameLimit, "Unlimited\0 60 FPS\0 30 FPS\0")) {
                PGSetFrameLimit(g_settings.frameLimit);
                WinSaveSettings(g_settings);
            }

            if (ImGui::BeginTabBar("OverlayTabs")) {
                if (ImGui::BeginTabItem("Sandbox & Cheats")) {
                    bool god = PGCheatEnabled(PGCheatGodMode);
                    if (ImGui::Checkbox("God Mode", &god)) PGSetPersistentCheatEnabled(PGCheatGodMode, god);
                    ImGui::SameLine();
                    bool nw = PGCheatEnabled(PGCheatNeverWanted);
                    if (ImGui::Checkbox("Never Wanted", &nw)) PGSetPersistentCheatEnabled(PGCheatNeverWanted, nw);

                    if (ImGui::Button("Repair Vehicle")) PGQueueCheat(PGCheatRepairVehicle, 0);
                    ImGui::SameLine();
                    if (ImGui::Button("Clean Vehicle")) PGQueueCheat(PGCheatCleanVehicle, 0);

                    ImGui::SliderInt("Hour", &g_timeHour, 0, 23);
                    ImGui::SameLine();
                    if (ImGui::Button("Set Time")) PGQueueCheat(PGCheatSetTime, g_timeHour);

                    const char *weathers[] = { "Clear", "Extra Sunny", "Clouds", "Overcast", "Rain", "Thunder", "Fog" };
                    ImGui::Combo("Weather", &g_weatherIdx, weathers, 7);
                    ImGui::SameLine();
                    if (ImGui::Button("Apply")) PGQueueCheat(PGCheatSetWeather, g_weatherIdx);

                    ImGui::InputInt("Cash", &g_cashAmount);
                    ImGui::SameLine();
                    if (ImGui::Button("Set Cash")) PGSetPlayerCash(g_cashAmount);

                    ImGui::Separator();
                    if (ImGui::Button("Load Vehicle List")) PGRequestVehicleCatalog();
                    int32_t vcount = PGVehicleCatalogCount();
                    if (vcount > 0) {
                        ImGui::InputText("Filter Vehicles", g_vehFilter, sizeof(g_vehFilter));
                        ImGui::BeginChild("VehList", ImVec2(0, 150), true);
                        for (int32_t i = 0; i < vcount; i++) {
                            PGVehicleEntry e{};
                            if (PGVehicleCatalogEntryAt((uint32_t)i, &e)) {
                                const char *disp = e.label[0] ? e.label : e.name;
                                if (g_vehFilter[0] && !strstr(disp, g_vehFilter) && !strstr(e.name, g_vehFilter)) continue;
                                if (ImGui::Selectable(disp)) PGSpawnVehicle(e.model, true);
                            }
                        }
                        ImGui::EndChild();
                    }
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Engine Log")) {
                    ImGui::BeginChild("LogScroll", ImVec2(0, 320), true);
                    std::lock_guard<std::mutex> lock(g_logLock);
                    for (const auto &l : g_logs) ImGui::TextUnformatted(l.c_str());
                    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
        }
        ImGui::End();
        if (!g_showOverlay) WinInputSetCursorCaptured(g_hwnd, true);
    }

    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}
