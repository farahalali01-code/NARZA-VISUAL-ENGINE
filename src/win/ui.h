#pragma once
#include <mutex>
#include "win_common.h"
namespace narza {
void UiCreate(HWND hwnd);   // creates ImGui context, Win32 backend, theme, hooks WndProc (idempotent per hwnd)
void UiDestroy();           // restores WndProc, shuts down backends and context
std::recursive_mutex& UiMutex();   // guards every ImGui call (WndProc thread vs render thread)
void UiBuild();             // builds the NARZA window for this frame (only called when visible)
}  // namespace narza
