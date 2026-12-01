// D3D12 post-processing renderer + ImGui overlay submission.
#pragma once
#include <d3d12.h>
#include <dxgi1_4.h>

#include "../core/settings.h"
#include "win_common.h"

namespace narza {

class Renderer {
public:
    static constexpr UINT kFrames = 3;
    static constexpr UINT kMaxBackbuffers = 8;

    ~Renderer() { Shutdown(); }
    bool Init(IDXGISwapChain3* sc, ID3D12CommandQueue* q);
    void Shutdown();                    // waits for GPU idle, releases everything incl. ImGui DX12 backend
    bool IsInit() const { return device_ != nullptr; }
    // Records and submits NARZA's work for this frame onto the game's queue.
    void Frame(IDXGISwapChain3* sc, const Settings& s, bool postfx, bool ui);
    DXGI_FORMAT Format() const { return format_; }
    UINT Width() const { return w_; }
    UINT Height() const { return h_; }
    HWND Hwnd() const { return hwnd_; }
    double GpuMs() const { return gpuMs_; }

private:
    bool CreateResources();
    bool CompileShaders();
    bool CreatePipelines();
    void WaitIdle();
    void DrawPass(ID3D12PipelineState* pso, D3D12_CPU_DESCRIPTOR_HANDLE rtv, UINT w, UINT h, UINT srvSlot0, UINT srvSlot1,
                  const float* constants16);
    D3D12_GPU_DESCRIPTOR_HANDLE SrvGpu(UINT slot) const;
    D3D12_CPU_DESCRIPTOR_HANDLE SrvCpu(UINT slot) const;
    D3D12_CPU_DESCRIPTOR_HANDLE RtvCpu(UINT slot) const;

    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<ID3D12CommandAllocator> alloc_[kFrames];
    ComPtr<ID3D12GraphicsCommandList> cl_;
    ComPtr<ID3D12Fence> fence_;
    HANDLE fenceEvent_ = nullptr;
    UINT64 fenceValue_ = 0, frameFence_[kFrames] = {};
    bool slotHasQuery_[kFrames] = {};
    UINT frameIdx_ = 0;

    ComPtr<ID3D12DescriptorHeap> rtvHeap_, srvHeap_;  // srv: 0 scene, 1 bloomA, 2 bloomB, 3 imgui font
    UINT rtvInc_ = 0, srvInc_ = 0;
    ComPtr<ID3D12Resource> scene_, bloomA_, bloomB_;
    ComPtr<ID3D12RootSignature> rs_;
    ComPtr<ID3D12PipelineState> psoDown_, psoBlurH_, psoBlurV_, psoComp_;
    ComPtr<ID3D12QueryHeap> queryHeap_;
    ComPtr<ID3D12Resource> queryBuf_;
    UINT64 tsFreq_ = 0;
    double gpuMs_ = 0;

    // compiled once, survive re-init (avoids recompilation stutter on resize)
    ComPtr<ID3DBlob> vs_, psDown_, psBlurH_, psBlurV_, psComp_;

    DXGI_FORMAT format_ = DXGI_FORMAT_UNKNOWN;
    UINT w_ = 0, h_ = 0, bw_ = 0, bh_ = 0, bufferCount_ = 0;
    int bloomDiv_ = 4;
    HWND hwnd_ = nullptr;
    bool imguiDx12_ = false;
};

}  // namespace narza
