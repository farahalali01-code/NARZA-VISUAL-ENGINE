#include "ui.h"

#include <cstdio>
#include <cstring>

#include "engine.h"
#include "imgui.h"
#include "backends/imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

#pragma comment(lib, "imm32.lib")

namespace narza {

std::recursive_mutex& UiMutex() { static std::recursive_mutex m; return m; }

namespace {
HWND g_hwnd = nullptr;
WNDPROC g_origProc = nullptr;
bool g_ctx = false, g_win32 = false;
std::string g_iniPath;
bool g_capturingKey = false;
char g_presetName[64] = "My Preset";

const ImVec4 kGold(0.83f, 0.69f, 0.22f, 1.f);
const ImVec4 kGoldDim(0.55f, 0.46f, 0.16f, 1.f);

LRESULT CALLBACK HookedWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Engine& e = Engine::Get();
    if (e.uiVisible && g_ctx) {
        { std::lock_guard<std::recursive_mutex> lk(UiMutex()); ImGui_ImplWin32_WndProcHandler(h, m, w, l); }
        const bool mouse = (m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) || m == WM_SETCURSOR;
        const bool key = (m >= WM_KEYFIRST && m <= WM_KEYLAST) || m == WM_SYSKEYDOWN || m == WM_SYSKEYUP;
        if (m == WM_INPUT) return DefWindowProcW(h, m, w, l);  // swallow raw input but let Windows clean it up
        if (mouse || key) return (m == WM_SETCURSOR) ? TRUE : 0;
    }
    return CallWindowProcW(g_origProc, h, m, w, l);
}

void ApplyTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 4; s.FrameRounding = 3; s.GrabRounding = 3; s.TabRounding = 3; s.ScrollbarRounding = 3;
    s.WindowPadding = ImVec2(12, 10); s.ItemSpacing = ImVec2(8, 7); s.FramePadding = ImVec2(8, 4);
    s.WindowBorderSize = 1; s.FrameBorderSize = 0;
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.075f, 0.082f, 0.96f);
    c[ImGuiCol_ChildBg] = ImVec4(0.09f, 0.09f, 0.10f, 1.f);
    c[ImGuiCol_Border] = ImVec4(0.30f, 0.26f, 0.12f, 0.6f);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = ImVec4(0.06f, 0.06f, 0.065f, 1.f);
    c[ImGuiCol_Text] = ImVec4(0.90f, 0.90f, 0.88f, 1.f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.50f, 0.50f, 1.f);
    c[ImGuiCol_FrameBg] = ImVec4(0.14f, 0.14f, 0.15f, 1.f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.20f, 0.19f, 0.14f, 1.f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.26f, 0.23f, 0.12f, 1.f);
    c[ImGuiCol_CheckMark] = kGold;
    c[ImGuiCol_SliderGrab] = kGoldDim;
    c[ImGuiCol_SliderGrabActive] = kGold;
    c[ImGuiCol_Button] = ImVec4(0.17f, 0.16f, 0.12f, 1.f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.32f, 0.27f, 0.11f, 1.f);
    c[ImGuiCol_ButtonActive] = kGoldDim;
    c[ImGuiCol_Header] = ImVec4(0.20f, 0.18f, 0.10f, 1.f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.30f, 0.26f, 0.11f, 1.f);
    c[ImGuiCol_HeaderActive] = kGoldDim;
    c[ImGuiCol_Tab] = ImVec4(0.12f, 0.12f, 0.13f, 1.f);
    c[ImGuiCol_TabHovered] = ImVec4(0.32f, 0.27f, 0.11f, 1.f);
    c[ImGuiCol_TabActive] = ImVec4(0.26f, 0.22f, 0.09f, 1.f);
    c[ImGuiCol_Separator] = ImVec4(0.30f, 0.26f, 0.12f, 0.5f);
    c[ImGuiCol_PlotLines] = kGold;
}

bool DrawField(Engine& e, const FieldDesc& f) {
    float v = GetField(e.settings, f);
    bool changed = false;
    switch (f.type) {
        case FieldDesc::Type::Bool: {
            bool b = v >= 0.5f;
            if (ImGui::Checkbox(f.label, &b)) { SetField(e.settings, f, b ? 1.f : 0.f); changed = true; }
            break;
        }
        case FieldDesc::Type::Int: {
            if (std::strcmp(f.key, "BloomDivisor") == 0) {
                int idx = (static_cast<int>(v) == 2) ? 1 : 0;
                if (ImGui::Combo(f.label, &idx, "Quarter res (fast)\0Half res (quality)\0\0")) {
                    SetField(e.settings, f, idx == 1 ? 2.f : 4.f);
                    changed = true;
                }
            } else if (f.options) {
                int i = static_cast<int>(v);
                if (ImGui::Combo(f.label, &i, f.options)) { SetField(e.settings, f, static_cast<float>(i)); changed = true; }
            }
            break;
        }
        default:
            if (ImGui::SliderFloat(f.label, &v, f.minV, f.maxV, "%.2f")) { SetField(e.settings, f, v); changed = true; }
            break;
    }
    return changed;
}

bool DrawGroup(Engine& e, const char* group) {
    bool any = false;
    for (const auto& f : SettingsFields())
        if (std::strcmp(f.group, group) == 0) any |= DrawField(e, f);
    return any;
}

const char* FormatName(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R8G8B8A8_UNORM: return "R8G8B8A8_UNORM";
        case DXGI_FORMAT_B8G8R8A8_UNORM: return "B8G8R8A8_UNORM";
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return "R8G8B8A8_UNORM_SRGB";
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return "B8G8R8A8_UNORM_SRGB";
        case DXGI_FORMAT_R10G10B10A2_UNORM: return "R10G10B10A2_UNORM";
        case DXGI_FORMAT_R16G16B16A16_FLOAT: return "R16G16B16A16_FLOAT";
        default: return "other";
    }
}

void TabDashboard(Engine& e) {
    bool ch = false;
    for (const auto& f : SettingsFields())
        if (std::strcmp(f.key, "Enabled") == 0 && std::strcmp(f.section, "General") == 0) ch |= DrawField(e, f);
    ImGui::Separator();
    // quick preset switch
    if (ImGui::BeginCombo("Preset", e.activePreset.c_str())) {
        for (const auto& n : e.presets->Names())
            if (ImGui::Selectable(n.c_str(), n == e.activePreset)) e.ApplyPreset(n);
        ImGui::EndCombo();
    }
    if (!PresetFieldsEqual(e.settings, e.baseline)) { ImGui::SameLine(); ImGui::TextColored(kGold, "(modified)"); }
    ImGui::Separator();
    ImGui::Text("Status:   %s", e.status.state.c_str());
    ImGui::Text("Post-FX:  %s", e.status.postfxActive ? "active" : "inactive");
    if (!e.status.postfxActive) ImGui::TextColored(kGold, "Reason: %s", e.status.postfxReason.c_str());
    ImGui::Text("Queue: %s", e.status.queueSource.c_str());
    ImGui::Text("Backbuffer: %ux%u  %s", e.status.width, e.status.height, e.status.formatName.c_str());
    auto snap = e.stats.Snapshot();
    ImGui::Text("FPS %.1f   1%% low %.1f   frame %.2f ms", snap.avgFps, snap.onePercentLowFps, snap.avgMs);
    ImGui::Text("NARZA GPU cost: %.3f ms", e.status.gpuMs);
    if (ch) e.MarkDirty();
}

void TabPostFx(Engine& e) {
    bool ch = false;
    ImGui::PushStyleColor(ImGuiCol_Text, kGold);
    ImGui::TextUnformatted("Master"); ImGui::PopStyleColor();
    ch |= DrawGroup(e, "Master");
    for (const char* g : {"Color", "Tone", "Detail", "Bloom"}) {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, kGold);
        ImGui::TextUnformatted(g); ImGui::PopStyleColor();
        ImGui::Separator();
        ch |= DrawGroup(e, g);
    }
    if (ch) e.MarkDirty();
}

void TabPresets(Engine& e) {
    ImGui::Text("Active: %s%s", e.activePreset.c_str(), PresetFieldsEqual(e.settings, e.baseline) ? "" : "  (modified)");
    ImGui::Separator();
    for (const auto& n : e.presets->Names()) {
        ImGui::PushID(n.c_str());
        if (ImGui::Selectable(n.c_str(), n == e.activePreset)) e.ApplyPreset(n);
        ImGui::PopID();
    }
    ImGui::Separator();
    if (ImGui::Button("Reload from disk")) e.ApplyPreset(e.activePreset);
    ImGui::SameLine();
    if (PresetManager::IsBuiltin(e.activePreset) && ImGui::Button("Reset to built-in defaults")) e.ResetPresetToBuiltin();
    if (!PresetManager::IsBuiltin(e.activePreset)) {
        ImGui::SameLine();
        if (ImGui::Button("Delete preset")) {
            e.presets->Delete(e.activePreset);
            e.ApplyPreset("NARZA NATURAL");
        }
    }
    ImGui::Separator();
    ImGui::InputText("Name", g_presetName, sizeof g_presetName);
    if (ImGui::Button("Save current settings as preset")) e.SavePresetAs(g_presetName);
    if (!e.uiMessage.empty()) ImGui::TextColored(kGold, "%s", e.uiMessage.c_str());
}

void TabPerformance(Engine& e) {
    auto snap = e.stats.Snapshot();
    ImGui::Text("Average FPS:     %.1f", snap.avgFps);
    ImGui::Text("1%% low FPS:      %.1f", snap.onePercentLowFps);
    ImGui::Text("Avg frame time:  %.2f ms   (max %.2f ms)", snap.avgMs, snap.maxMs);
    ImGui::Text("NARZA GPU cost:  %.3f ms  (timestamp queries)", e.status.gpuMs);
    ImGui::Text("Samples: %zu", snap.samples);
    auto v = e.stats.Recent(300);
    if (!v.empty()) ImGui::PlotLines("##ft", v.data(), static_cast<int>(v.size()), 0, "frame ms", 0.f, 40.f, ImVec2(-1, 90));
    ImGui::Separator();
    bool before = e.settings.perfCsv;
    ImGui::Checkbox("Write performance CSV (NARZA/logs)", &e.settings.perfCsv);
    if (before != e.settings.perfCsv) e.MarkDirty();
    ImGui::TextDisabled("CPU/VRAM/GPU-utilisation are not measured by NARZA; use PresentMon/GPU-Z/PIX.");
}

void TabSettings(Engine& e) {
    bool ch = false;
    ch |= DrawGroup(e, "General");
    ImGui::Separator();
    char kn[96];
    {
        wchar_t wk[64] = {};
        UINT sc = MapVirtualKeyW(static_cast<UINT>(e.settings.toggleKey), MAPVK_VK_TO_VSC);
        if (GetKeyNameTextW(static_cast<LONG>(sc << 16), wk, 64) > 0) std::snprintf(kn, sizeof kn, "%s", Utf8(wk).c_str());
        else std::snprintf(kn, sizeof kn, "VK 0x%02X", e.settings.toggleKey);
    }
    ImGui::Text("Toggle key: %s", kn);
    ImGui::SameLine();
    if (ImGui::Button(g_capturingKey ? "Press a key..." : "Rebind")) g_capturingKey = true;
    if (g_capturingKey) {
        for (int vk = 8; vk < 255; ++vk) {
            if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_ESCAPE) continue;
            if (GetAsyncKeyState(vk) & 0x8000) { e.settings.toggleKey = vk; g_capturingKey = false; ch = true; break; }
        }
        if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) g_capturingKey = false;
    }
    if (ImGui::Button("Save settings now")) e.SaveConfig();
    ImGui::SameLine();
    if (ImGui::Button("Reset general settings")) {
        Settings d;
        for (const auto& f : SettingsFields()) if (!f.presetScoped) SetField(e.settings, f, GetField(d, f));
        ch = true;
    }
    if (ch) { e.MarkDirty(); LogSetLevel(static_cast<LogLevel>(e.settings.logLevel)); }
}

void TabAbout(Engine&) {
    ImGui::TextColored(kGold, "NARZA VISUAL ENGINE  v%s", NARZA_VERSION_STRING);
    ImGui::Text("Target: GTA V Enhanced %s", NARZA_SUPPORTED_GAME_VERSION);
    ImGui::Separator();
    ImGui::TextWrapped("Implemented: post-processing pass (exposure, white balance, contrast, filmic/S-curve, saturation, "
                       "vignette, sharpen, bloom), presets, performance overlay.");
    ImGui::TextWrapped("NOT implemented (and therefore not shown in this UI): lighting, sky, clouds, weather, fog, "
                       "reflections, ambient occlusion, time control. These need game-internal data and are future work.");
    ImGui::TextWrapped("Offline / single-player use only. Do not use in GTA Online.");
    ImGui::TextDisabled("Third-party: Dear ImGui (MIT), MinHook (BSD-2).");
}
}  // namespace

void UiCreate(HWND hwnd) {
    std::lock_guard<std::recursive_mutex> lk(UiMutex());
    if (!g_ctx) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        g_ctx = true;
        ImGuiIO& io = ImGui::GetIO();
        g_iniPath = Utf8((DataDir() / L"imgui.ini").wstring());
        io.IniFilename = g_iniPath.c_str();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.MouseDrawCursor = true;
        ApplyTheme();
    }
    if (g_win32 && g_hwnd != hwnd) UiDestroy(), UiCreate(hwnd);
    if (!g_win32) {
        ImGui_ImplWin32_Init(hwnd);
        g_win32 = true;
        g_hwnd = hwnd;
        g_origProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(HookedWndProc)));
        LOGI("UI created; WndProc hooked on HWND %p", static_cast<void*>(hwnd));
    }
}

void UiDestroy() {
    std::lock_guard<std::recursive_mutex> lk(UiMutex());
    if (g_hwnd && g_origProc && reinterpret_cast<WNDPROC>(GetWindowLongPtrW(g_hwnd, GWLP_WNDPROC)) == HookedWndProc)
        SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_origProc));
    g_origProc = nullptr;
    g_hwnd = nullptr;
    if (g_win32) { ImGui_ImplWin32_Shutdown(); g_win32 = false; }
    if (g_ctx) { ImGui::DestroyContext(); g_ctx = false; }
}

void UiBuild() {
    Engine& e = Engine::Get();
    ImGuiIO& io = ImGui::GetIO();
    io.FontGlobalScale = e.settings.uiScale;
    ImGui::SetNextWindowSize(ImVec2(560, 520), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(40, 40), ImGuiCond_FirstUseEver);
    ImGui::PushStyleColor(ImGuiCol_Text, kGold);
    bool open = ImGui::Begin("NARZA VISUAL ENGINE", nullptr, ImGuiWindowFlags_NoCollapse);
    ImGui::PopStyleColor();
    if (open && ImGui::BeginTabBar("tabs")) {
        if (ImGui::BeginTabItem("Dashboard")) { TabDashboard(e); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Post Processing")) { TabPostFx(e); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Presets")) { TabPresets(e); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Performance")) { TabPerformance(e); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Settings")) { TabSettings(e); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("About")) { TabAbout(e); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

}  // namespace narza
