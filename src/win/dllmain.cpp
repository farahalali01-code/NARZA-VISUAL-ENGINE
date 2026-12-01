// NARZA.asi entry point. DllMain does no real work (loader-lock safe): it only starts one init thread.
#include <atomic>

#include "engine.h"
#include "hooks.h"
#include "win_common.h"

using namespace narza;

static HANDLE g_thread = nullptr;
static std::atomic<bool> g_started{false};

static DWORD WINAPI InitThread(LPVOID) {
    GameVersion v = DetectGameVersion();
    if (!IsGtaProcess(v)) return 0;  // loaded by some helper process: do nothing, not even log

    Engine& e = Engine::Get();
    if (!e.Init()) return 0;
    LOGI("Host exe: %s, version %s", v.exeName.c_str(), v.valid ? v.text.c_str() : "unknown");
    if (!IsSupportedVersion(v)) {
        LOGI("Game version differs from supported %s", NARZA_SUPPORTED_GAME_VERSION);
        if (e.settings.strictVersion) {
            e.status.state = "Disabled: unsupported game version (StrictVersion=1)";
            LOGE("StrictVersion enabled: not installing hooks");
            return 0;
        }
    }
    if (e.settings.hookDelayMs > 0) Sleep(static_cast<DWORD>(e.settings.hookDelayMs));  // compat knob; 0 = hook immediately so the swapchain creation is seen
    if (!InstallHooks()) {
        e.status.state = "Disabled: hook installation failed";
        e.status.disabled = true;
        LOGE("Hook installation failed; NARZA inactive");
        return 0;
    }
    e.status.state = "Hooks installed; waiting for first Present";
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID reserved) {
    switch (reason) {
        case DLL_PROCESS_ATTACH:
            DisableThreadLibraryCalls(h);
            SetModuleHandle(h);
            if (!g_started.exchange(true)) g_thread = CreateThread(nullptr, 0, InitThread, nullptr, 0, nullptr);
            break;
        case DLL_PROCESS_DETACH:
            // reserved != nullptr => process is terminating: the OS reclaims everything, touching D3D now is unsafe.
            if (!reserved) {
                // FreeLibrary path (rare for ASIs): best-effort orderly shutdown.
                if (g_thread) { WaitForSingleObject(g_thread, 3000); CloseHandle(g_thread); g_thread = nullptr; }
                RemoveHooks();
                Engine::Get().Shutdown();
            }
            break;
    }
    return TRUE;
}
