// NARZA core engine: owns settings, presets, stats, renderer. All render-thread access except Init/Shutdown.
#pragma once
#include <dxgi1_4.h>

#include <cstdio>
#include <memory>
#include <string>

#include "../core/perf_stats.h"
#include "../core/presets.h"
#include "../core/settings.h"
#include "win_common.h"

namespace narza {

class Renderer;

struct EngineStatus {
    std::string state = "Starting";   // human readable
    std::string formatName = "-";
    unsigned width = 0, height = 0, bufferCount = 0;
    bool queueFound = false;
    std::string queueSource = "-";    // "swapchain-creation hook" (exact) or "heuristic (last direct queue)"
    bool postfxActive = false;
    std::string postfxReason = "Waiting for first frame";
    double gpuMs = 0;                 // NARZA's own GPU cost (timestamp queries)
    int colorSpace = 0;               // last SetColorSpace1 value seen (0 = sRGB/G22)
    bool disabled = false;            // self-disabled after an error
};

class Engine {
public:
    static Engine& Get();
    bool Init();       // config + presets (no D3D)
    void Shutdown();

    // render thread
    void OnPresent(IDXGISwapChain* sc);
    void OnResizeBegin(IDXGISwapChain* sc);
    void SetColorSpace(int cs) { status.colorSpace = cs; }
    void Disable(const std::string& reason);

    // settings API (used by UI)
    void MarkDirty();
    void SaveConfig();
    void ApplyPreset(const std::string& name);
    void ResetPresetToBuiltin();
    void SavePresetAs(const std::string& name);
    void RefreshPresets() { presets->Refresh(); }

    Settings settings;
    Settings baseline;            // state of the active preset when loaded/saved (for "modified" marker)
    std::string activePreset;
    std::unique_ptr<PresetManager> presets;
    FrameStats stats;
    EngineStatus status;
    bool uiVisible = false;
    std::string uiMessage;        // last action feedback

private:
    Engine();
    ~Engine();
    void UpdateTiming();
    void PollToggleKey(HWND hwnd);
    void WritePerfCsv();
    bool FormatSupported(DXGI_FORMAT f, std::string& reason) const;

    std::unique_ptr<Renderer> renderer_;
    void* primarySc_ = nullptr;        // canonical pointer of the swapchain we process
    ULONGLONG primaryTick_ = 0;
    bool warnedHeuristic_ = false;
    LARGE_INTEGER qpcFreq_{}, lastQpc_{};
    bool dirty_ = false;
    ULONGLONG dirtyAt_ = 0;
    bool keyWasDown_ = false;
    bool firstFrameLogged_ = false;
    ULONGLONG lastCsv_ = 0;
    FILE* csv_ = nullptr;
    bool initialised_ = false;
};

}  // namespace narza
