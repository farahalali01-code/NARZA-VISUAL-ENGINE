#pragma once
#include <d3d12.h>
#include "win_common.h"
namespace narza {
bool InstallHooks();          // creates a throw-away D3D12 device/swapchain to read vtables, then hooks via MinHook
void RemoveHooks();
void* CanonicalPtr(IUnknown* p);                 // identity pointer (QueryInterface<IUnknown>) for comparing COM objects
ID3D12CommandQueue* QueueForSwapchain(IDXGISwapChain* sc, bool* exact);   // exact (creation hook) or heuristic
void ForgetQueue();   // called on swapchain resize: the queue pointer may become stale
ID3D12CommandQueue* LastDirectQueue();   // most recent DIRECT queue seen in ExecuteCommandLists (heuristic)
}  // namespace narza
