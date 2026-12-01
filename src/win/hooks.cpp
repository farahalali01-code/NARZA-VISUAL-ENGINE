#include "hooks.h"

#include <dxgi1_4.h>

#include <atomic>
#include <mutex>
#include <vector>
#include <cstdio>

#include "MinHook.h"
#include "engine.h"

namespace narza {

namespace {
using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
using ResizeFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
using Resize1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT, UINT, DXGI_FORMAT, UINT, const UINT*, IUnknown* const*);
using SetCsFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, DXGI_COLOR_SPACE_TYPE);
using CreateScHwndFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, HWND, const DXGI_SWAP_CHAIN_DESC1*,
                                                   const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*, IDXGISwapChain1**);
using CreateScFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
using ExecFn = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);

PresentFn oPresent = nullptr;
Present1Fn oPresent1 = nullptr;
ResizeFn oResize = nullptr;
Resize1Fn oResize1 = nullptr;
SetCsFn oSetCs = nullptr;
ExecFn oExec = nullptr;
CreateScHwndFn oCreateHwnd = nullptr;
CreateScFn oCreate = nullptr;

struct ScQueue { void* key; ComPtr<ID3D12CommandQueue> q; };
std::mutex g_mapMutex;
std::vector<ScQueue> g_map;

void RecordSwapchain(IUnknown* device, IUnknown* sc) {
    if (!device || !sc) return;
    ComPtr<ID3D12CommandQueue> q;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&q)))) return;   // D3D11 device etc.
    void* key = CanonicalPtr(sc);
    std::lock_guard<std::mutex> lk(g_mapMutex);
    for (auto& e : g_map) if (e.key == key) { e.q = q; return; }
    if (g_map.size() >= 8) g_map.erase(g_map.begin());
    g_map.push_back({key, q});
    LOGI("Swapchain %p created with D3D12 queue %p (type %d)", key, static_cast<void*>(q.Get()), static_cast<int>(q->GetDesc().Type));
}
HRESULT STDMETHODCALLTYPE hkCreateHwnd(IDXGIFactory2* f, IUnknown* dev, HWND hwnd, const DXGI_SWAP_CHAIN_DESC1* d,
                                       const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fd, IDXGIOutput* o, IDXGISwapChain1** out) {
    HRESULT hr = oCreateHwnd(f, dev, hwnd, d, fd, o, out);
    if (SUCCEEDED(hr) && out && *out) RecordSwapchain(dev, *out);
    return hr;
}
HRESULT STDMETHODCALLTYPE hkCreate(IDXGIFactory* f, IUnknown* dev, DXGI_SWAP_CHAIN_DESC* d, IDXGISwapChain** out) {
    HRESULT hr = oCreate(f, dev, d, out);
    if (SUCCEEDED(hr) && out && *out) RecordSwapchain(dev, *out);
    return hr;
}

std::atomic<ID3D12CommandQueue*> g_queue{nullptr};
thread_local bool t_inPresent = false;
thread_local bool t_inNarza = false;   // true while NARZA itself submits work (ignore our own / ImGui's queues)
std::atomic<bool> g_installed{false};
std::atomic<bool> g_unloading{false};

unsigned long g_exCode = 0;
void* g_exAddr = nullptr;
LONG ExFilter(EXCEPTION_POINTERS* ep) {
    g_exCode = ep->ExceptionRecord->ExceptionCode;
    g_exAddr = ep->ExceptionRecord->ExceptionAddress;
    return EXCEPTION_EXECUTE_HANDLER;
}
// Contains no C++ objects with destructors so __try is legal here.
bool RunOnPresentSeh(IDXGISwapChain* sc) {
    __try {
        Engine::Get().OnPresent(sc);
        return true;
    } __except (ExFilter(GetExceptionInformation())) {
        return false;
    }
}
void DoPresent(IDXGISwapChain* sc) {
    if (g_unloading || t_inPresent) return;
    t_inNarza = true;
    const bool ok = RunOnPresentSeh(sc);
    t_inNarza = false;
    if (!ok) {
        char buf[96];
        snprintf(buf, sizeof buf, "SEH exception 0x%08lX at %p in Present hook", g_exCode, g_exAddr);
        Engine::Get().Disable(buf);
    }
}

HRESULT STDMETHODCALLTYPE hkPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    if (flags & DXGI_PRESENT_TEST) return oPresent(sc, sync, flags);
    bool outer = !t_inPresent;
    DoPresent(sc);
    if (outer) t_inPresent = true;  // block re-entry via Present -> Present1 inside the original
    HRESULT hr = oPresent(sc, sync, flags);
    if (outer) t_inPresent = false;
    return hr;
}
HRESULT STDMETHODCALLTYPE hkPresent1(IDXGISwapChain1* sc, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* pp) {
    if (flags & DXGI_PRESENT_TEST) return oPresent1(sc, sync, flags, pp);
    bool outer = !t_inPresent;
    DoPresent(sc);
    if (outer) t_inPresent = true;
    HRESULT hr = oPresent1(sc, sync, flags, pp);
    if (outer) t_inPresent = false;
    return hr;
}
HRESULT STDMETHODCALLTYPE hkResize(IDXGISwapChain* sc, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl) {
    if (!g_unloading) Engine::Get().OnResizeBegin(sc);
    return oResize(sc, n, w, h, f, fl);
}
HRESULT STDMETHODCALLTYPE hkResize1(IDXGISwapChain3* sc, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl, const UINT* mask,
                                    IUnknown* const* q) {
    if (!g_unloading) Engine::Get().OnResizeBegin(sc);
    return oResize1(sc, n, w, h, f, fl, mask, q);
}
HRESULT STDMETHODCALLTYPE hkSetCs(IDXGISwapChain3* sc, DXGI_COLOR_SPACE_TYPE cs) {
    HRESULT hr = oSetCs(sc, cs);
    if (SUCCEEDED(hr)) { Engine::Get().SetColorSpace(static_cast<int>(cs)); LOGI("SetColorSpace1(%d)", static_cast<int>(cs)); }
    return hr;
}
void STDMETHODCALLTYPE hkExec(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists) {
    if (!t_inNarza && q->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT) g_queue.store(q, std::memory_order_relaxed);
    oExec(q, n, lists);
}

struct Dummy {
    HWND hwnd = nullptr;
    ATOM cls = 0;
    ~Dummy() {
        if (hwnd) DestroyWindow(hwnd);
        if (cls) UnregisterClassW(L"NarzaDummyWnd", GetModuleHandleW(nullptr));
    }
};

bool ReadVtables(void** swapVt, size_t nSwap, void** queueVt, size_t nQueue, void** facVt, size_t nFac) {
    Dummy d;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"NarzaDummyWnd";
    d.cls = RegisterClassExW(&wc);
    d.hwnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPED, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    if (!d.hwnd) { LOGE("Dummy window creation failed"); return false; }

    HMODULE d3d12 = LoadLibraryW(L"d3d12.dll");
    HMODULE dxgi = LoadLibraryW(L"dxgi.dll");
    if (!d3d12 || !dxgi) { LOGE("d3d12.dll/dxgi.dll not loadable"); return false; }
    auto createDevice = reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(d3d12, "D3D12CreateDevice"));
    auto createFactory = reinterpret_cast<HRESULT(WINAPI*)(REFIID, void**)>(GetProcAddress(dxgi, "CreateDXGIFactory1"));
    if (!createDevice || !createFactory) return false;

    ComPtr<ID3D12Device> dev;
    if (FAILED(createDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev)))) { LOGE("Dummy D3D12 device failed"); return false; }
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> q;
    if (FAILED(dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q)))) return false;
    ComPtr<IDXGIFactory2> fac;
    if (FAILED(createFactory(IID_PPV_ARGS(&fac)))) return false;
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = sd.Height = 64;
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> sc1;
    if (FAILED(fac->CreateSwapChainForHwnd(q.Get(), d.hwnd, &sd, nullptr, nullptr, &sc1))) { LOGE("Dummy swapchain failed"); return false; }
    ComPtr<IDXGISwapChain3> sc3;
    if (FAILED(sc1.As(&sc3))) { LOGE("Dummy swapchain lacks IDXGISwapChain3"); return false; }

    void** sv = *reinterpret_cast<void***>(sc3.Get());
    void** qv = *reinterpret_cast<void***>(q.Get());
    void** fv = *reinterpret_cast<void***>(fac.Get());
    for (size_t i = 0; i < nFac; ++i) facVt[i] = fv[i];
    for (size_t i = 0; i < nSwap; ++i) swapVt[i] = sv[i];
    for (size_t i = 0; i < nQueue; ++i) queueVt[i] = qv[i];
    return true;
}

template <typename Fn>
bool Hook(const char* name, void* target, void* detour, Fn* original, bool required) {
    MH_STATUS st = MH_CreateHook(target, detour, reinterpret_cast<void**>(original));
    if (st != MH_OK) {
        if (required) LOGE("Hook %s failed: %s", name, MH_StatusToString(st));
        else LOGI("Optional hook %s not installed: %s", name, MH_StatusToString(st));
        return false;
    }
    LOGI("Hook %s created at %p", name, target);
    return true;
}
}  // namespace

void* CanonicalPtr(IUnknown* p) {
    if (!p) return nullptr;
    ComPtr<IUnknown> u;
    if (FAILED(p->QueryInterface(IID_PPV_ARGS(&u)))) return p;
    return u.Get();
}
ID3D12CommandQueue* QueueForSwapchain(IDXGISwapChain* sc, bool* exact) {
    void* key = CanonicalPtr(sc);
    {
        std::lock_guard<std::mutex> lk(g_mapMutex);
        for (auto& e : g_map)
            if (e.key == key) { if (exact) *exact = true; return e.q.Get(); }
    }
    if (exact) *exact = false;
    return g_queue.load(std::memory_order_relaxed);
}
void ForgetQueue() { g_queue.store(nullptr); }
ID3D12CommandQueue* LastDirectQueue() { return g_queue.load(std::memory_order_relaxed); }

bool InstallHooks() {
    if (g_installed) return true;
    void* sv[40] = {};
    void* qv[19] = {};
    void* fv[18] = {};
    if (!ReadVtables(sv, 40, qv, 19, fv, 18)) return false;
    if (MH_Initialize() != MH_OK) { LOGE("MH_Initialize failed"); return false; }

    bool ok = Hook("IDXGISwapChain::Present", sv[8], reinterpret_cast<void*>(&hkPresent), &oPresent, true);
    Hook("IDXGISwapChain1::Present1", sv[22], reinterpret_cast<void*>(&hkPresent1), &oPresent1, false);
    Hook("IDXGISwapChain::ResizeBuffers", sv[13], reinterpret_cast<void*>(&hkResize), &oResize, false);
    Hook("IDXGISwapChain3::ResizeBuffers1", sv[39], reinterpret_cast<void*>(&hkResize1), &oResize1, false);
    Hook("IDXGISwapChain3::SetColorSpace1", sv[38], reinterpret_cast<void*>(&hkSetCs), &oSetCs, false);
    Hook("IDXGIFactory::CreateSwapChain", fv[10], reinterpret_cast<void*>(&hkCreate), &oCreate, false);
    Hook("IDXGIFactory2::CreateSwapChainForHwnd", fv[15], reinterpret_cast<void*>(&hkCreateHwnd), &oCreateHwnd, false);
    ok = Hook("ID3D12CommandQueue::ExecuteCommandLists", qv[10], reinterpret_cast<void*>(&hkExec), &oExec, true) && ok;
    if (!ok) { MH_Uninitialize(); return false; }
    if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK) { LOGE("MH_EnableHook failed"); MH_Uninitialize(); return false; }
    g_installed = true;
    LOGI("All hooks enabled");
    return true;
}

void RemoveHooks() {
    if (!g_installed) return;
    g_unloading = true;
    MH_DisableHook(MH_ALL_HOOKS);
    Sleep(100);  // let in-flight calls leave the detours
    MH_Uninitialize();
    g_installed = false;
}

}  // namespace narza
