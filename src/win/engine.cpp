#include "engine.h"

#include <cstdio>
#include <ctime>
#include <cwchar>
#include <exception>

#include "renderer.h"
#include "hooks.h"
#include "ui.h"

namespace narza {

Engine& Engine::Get() {
    static Engine inst;
    return inst;
}
Engine::Engine() { QueryPerformanceFrequency(&qpcFreq_); }
Engine::~Engine() = default;

bool Engine::Init() {
    if (initialised_) return true;
    fs::path data = DataDir();
    LogInit(data / L"logs", LogLevel::Info);
    LOGI("NARZA Visual Engine %s starting. Module dir: %s", NARZA_VERSION_STRING, Utf8(ModuleDir().wstring()).c_str());

    presets = std::make_unique<PresetManager>(data / L"presets");
    presets->EnsureBuiltinsOnDisk();
    presets->Refresh();

    IniFile ini;
    fs::path cfg = data / L"NARZA.ini";
    bool haveCfg = ini.LoadFromFile(cfg);
    SettingsFromIni(settings, ini, false);
    activePreset = ini.Get("Preset", "Active").value_or("NARZA NATURAL");
    ClampSettings(settings);
    LogSetLevel(static_cast<LogLevel>(settings.logLevel));
    if (!presets->Load(activePreset, settings)) {
        LOGI("Preset '%s' not found, using NARZA NATURAL", activePreset.c_str());
        activePreset = "NARZA NATURAL";
        presets->Load(activePreset, settings);
    }
    baseline = settings;
    if (!haveCfg) SaveConfig();
    LOGI("Config loaded (existing file: %s), preset '%s'", haveCfg ? "yes" : "no", activePreset.c_str());
    renderer_ = std::make_unique<Renderer>();
    status.state = "Initialised; waiting for first Present";
    initialised_ = true;
    return true;
}

void Engine::Shutdown() {
    if (!initialised_) return;
    if (dirty_) SaveConfig();
    if (csv_) { fclose(csv_); csv_ = nullptr; }
    renderer_.reset();  // waits GPU idle
    UiDestroy();
    LOGI("Engine shut down");
    LogShutdown();
    initialised_ = false;
}

void Engine::MarkDirty() { dirty_ = true; dirtyAt_ = GetTickCount64(); }

void Engine::SaveConfig() {
    IniFile ini;
    SettingsToIni(settings, ini, false);
    ini.Set("Preset", "Active", activePreset);
    bool ok = ini.SaveToFile(DataDir() / L"NARZA.ini");
    if (!ok) LOGE("Failed to save NARZA.ini");
    dirty_ = false;
}

void Engine::ApplyPreset(const std::string& name) {
    Settings s = settings;
    if (!presets->Load(name, s)) { uiMessage = "Preset not found: " + name; return; }
    settings = s;
    baseline = s;
    activePreset = name;
    uiMessage = "Loaded preset: " + name;
    MarkDirty();
}

void Engine::ResetPresetToBuiltin() {
    Settings s = settings;
    if (!presets->LoadBuiltin(activePreset, s)) return;
    settings = s;
    baseline = s;
    presets->Save(activePreset, s);  // overwrite the on-disk copy with built-in values
    uiMessage = "Reset to built-in defaults: " + activePreset;
    MarkDirty();
}

void Engine::SavePresetAs(const std::string& name) {
    std::string clean = PresetManager::SanitizeName(name);
    if (clean.empty()) { uiMessage = "Invalid preset name"; return; }
    if (presets->Save(clean, settings)) {
        activePreset = clean;
        baseline = settings;
        uiMessage = "Saved preset: " + clean;
        MarkDirty();
    } else {
        uiMessage = "Failed to save preset";
    }
}

void Engine::Disable(const std::string& reason) {
    status.disabled = true;
    status.state = "DISABLED: " + reason;
    status.postfxActive = false;
    uiVisible = false;
    LOGE("Engine disabled: %s", reason.c_str());
}

void Engine::OnResizeBegin(IDXGISwapChain* sc) {
    if (!renderer_ || !primarySc_ || CanonicalPtr(sc) != primarySc_) return;   // another swapchain: not ours
    renderer_->Shutdown();                                                      // releases all refs to backbuffers (waits GPU idle)
}

bool Engine::FormatSupported(DXGI_FORMAT f, std::string& reason) const {
    switch (f) {
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
            break;
        case DXGI_FORMAT_R10G10B10A2_UNORM:
            if (!settings.allow10bit) { reason = "10-bit backbuffer (possible HDR10); enable 'Process 10-bit backbuffers' to try"; return false; }
            break;
        default:
            reason = "Unsupported/HDR backbuffer format (SDR only in this version)";
            return false;
    }
    // DXGI_COLOR_SPACE_TYPE: 0 = RGB_FULL_G22_P709 (sRGB), 2 = RGB_STUDIO_G22_P709 are SDR. Others (scRGB, HDR10...) are not.
    if (status.colorSpace != 0 && status.colorSpace != 2) { reason = "HDR / wide-gamut colour space active"; return false; }
    return true;
}

static const char* FormatText(DXGI_FORMAT f) {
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

void Engine::UpdateTiming() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (lastQpc_.QuadPart != 0) {
        double ms = double(now.QuadPart - lastQpc_.QuadPart) * 1000.0 / double(qpcFreq_.QuadPart);
        stats.Push(ms);
    }
    lastQpc_ = now;
}

void Engine::PollToggleKey(HWND hwnd) {
    bool down = (GetAsyncKeyState(settings.toggleKey) & 0x8000) != 0;
    if (down && !keyWasDown_ && GetForegroundWindow() == hwnd) {
        uiVisible = !uiVisible;
        if (!uiVisible && dirty_) SaveConfig();
        LOGD("UI %s", uiVisible ? "shown" : "hidden");
    }
    keyWasDown_ = down;
}

void Engine::WritePerfCsv() {
    ULONGLONG now = GetTickCount64();
    if (!settings.perfCsv) { if (csv_) { fclose(csv_); csv_ = nullptr; } return; }
    if (now - lastCsv_ < 1000) return;
    lastCsv_ = now;
    if (!csv_) {
        std::time_t t = std::time(nullptr);
        std::tm tm{};
        localtime_s(&tm, &t);
        wchar_t name[64];
        wcsftime(name, 64, L"perf_%Y%m%d_%H%M%S.csv", &tm);
        csv_ = _wfopen((DataDir() / L"logs" / name).c_str(), L"wb");
        if (!csv_) return;
        fprintf(csv_, "tick_ms,avg_fps,fps_1pct_low,avg_frame_ms,max_frame_ms,narza_gpu_ms,preset,postfx_active\r\n");
    }
    auto s = stats.Snapshot();
    fprintf(csv_, "%llu,%.2f,%.2f,%.3f,%.3f,%.4f,%s,%d\r\n", now, s.avgFps, s.onePercentLowFps, s.avgMs, s.maxMs, status.gpuMs,
            activePreset.c_str(), status.postfxActive ? 1 : 0);
    fflush(csv_);
}

void Engine::OnPresent(IDXGISwapChain* scBase) {
    if (status.disabled || !initialised_) return;
    try {
        UpdateTiming();
        ComPtr<IDXGISwapChain3> sc;
        if (FAILED(scBase->QueryInterface(IID_PPV_ARGS(&sc)))) { status.state = "Swapchain lacks IDXGISwapChain3"; return; }

        DXGI_SWAP_CHAIN_DESC sd{};
        if (FAILED(sc->GetDesc(&sd)) || !sd.OutputWindow) return;
        PollToggleKey(sd.OutputWindow);
        if (IsIconic(sd.OutputWindow)) return;

        // ---- choose the one swapchain we process (ignore tiny/secondary ones; adopt a new one if primary went silent)
        void* canon = CanonicalPtr(scBase);
        const ULONGLONG now = GetTickCount64();
        if (primarySc_ && canon != primarySc_ && now - primaryTick_ < 2000) return;
        if (canon != primarySc_) {
            if (sd.BufferDesc.Width < 640 || sd.BufferDesc.Height < 360) return;
            LOGI("Adopting swapchain %p (%ux%u) as primary", canon, sd.BufferDesc.Width, sd.BufferDesc.Height);
            renderer_->Shutdown();
            primarySc_ = canon;
        }
        primaryTick_ = now;

        bool exact = false;
        ID3D12CommandQueue* q = QueueForSwapchain(scBase, &exact);
        status.queueFound = q != nullptr;
        status.queueSource = exact ? "swapchain-creation hook (exact)" : "heuristic (last direct queue)";
        if (!q) { status.state = "Waiting for D3D12 direct queue"; return; }
        if (!exact && !warnedHeuristic_) {
            warnedHeuristic_ = true;
            LOGI("WARNING: swapchain was created before NARZA hooked; queue chosen heuristically. Try HookDelayMs=0 or earlier loading.");
        }

        const bool sizeChanged = renderer_->IsInit() && (sd.BufferDesc.Width != renderer_->Width() || sd.BufferDesc.Height != renderer_->Height() ||
                                                          sd.BufferDesc.Format != renderer_->Format());
        if (sizeChanged) renderer_->Shutdown();
        if (!renderer_->IsInit()) {
            if (!renderer_->Init(sc.Get(), q)) { Disable("renderer initialisation failed (see NARZA.log)"); return; }
        }
        status.formatName = FormatText(sd.BufferDesc.Format);
        status.width = sd.BufferDesc.Width;
        status.height = sd.BufferDesc.Height;
        status.bufferCount = sd.BufferCount;
        if (!firstFrameLogged_) {
            firstFrameLogged_ = true;
            LOGI("First Present: swapchain %p queue %p (%s) fmt %s %ux%u buffers=%u", canon, static_cast<void*>(q), status.queueSource.c_str(),
                 status.formatName.c_str(), status.width, status.height, status.bufferCount);
        }

        std::string reason;
        bool fmtOk = FormatSupported(sd.BufferDesc.Format, reason);
        bool want = settings.enabled && settings.postfxEnabled;
        status.postfxActive = want && fmtOk;
        status.postfxReason = !settings.enabled ? "NARZA disabled" : !settings.postfxEnabled ? "Post-processing toggled off" : fmtOk ? "-" : reason;
        status.state = "Running";

        renderer_->Frame(sc.Get(), settings, status.postfxActive, uiVisible);
        status.gpuMs = renderer_->GpuMs();

        if (dirty_ && GetTickCount64() - dirtyAt_ > 2000) SaveConfig();
        WritePerfCsv();
    } catch (const std::exception& ex) {
        Disable(std::string("exception: ") + ex.what());
    } catch (...) {
        Disable("unknown C++ exception");
    }
}

}  // namespace narza
