#include "renderer.h"

#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include "engine.h"
#include "ui.h"

#include "imgui.h"
#include "backends/imgui_impl_dx12.h"
#include "backends/imgui_impl_win32.h"

#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

namespace narza {

namespace {
D3D12_RESOURCE_BARRIER Trans(ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    D3D12_RESOURCE_BARRIER x{};
    x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    x.Transition.pResource = r;
    x.Transition.StateBefore = a;
    x.Transition.StateAfter = b;
    x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    return x;
}
D3D12_HEAP_PROPERTIES HeapProps(D3D12_HEAP_TYPE t) {
    D3D12_HEAP_PROPERTIES h{};
    h.Type = t;
    h.CreationNodeMask = 1;
    h.VisibleNodeMask = 1;
    return h;
}
bool IsSrgb(DXGI_FORMAT f) { return f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB; }

std::string ReadFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}
}  // namespace

D3D12_GPU_DESCRIPTOR_HANDLE Renderer::SrvGpu(UINT slot) const {
    auto h = srvHeap_->GetGPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(slot) * srvInc_;
    return h;
}
D3D12_CPU_DESCRIPTOR_HANDLE Renderer::SrvCpu(UINT slot) const {
    auto h = srvHeap_->GetCPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(slot) * srvInc_;
    return h;
}
D3D12_CPU_DESCRIPTOR_HANDLE Renderer::RtvCpu(UINT slot) const {
    auto h = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(slot) * rtvInc_;
    return h;
}

// ------------------------------------------------------------------ shaders
bool Renderer::CompileShaders() {
    if (vs_ && psDown_ && psBlurH_ && psBlurV_ && psComp_) return true;
    fs::path path = DataDir() / L"shaders" / L"postfx.hlsl";
    std::string src = ReadFile(path);
    if (src.empty()) {
        LOGE("Shader source missing or empty: %s", Utf8(path.wstring()).c_str());
        return false;
    }
    auto compile = [&](const char* entry, const char* target, ComPtr<ID3DBlob>& out) {
        ComPtr<ID3DBlob> err;
        HRESULT hr = D3DCompile(src.data(), src.size(), "postfx.hlsl", nullptr, nullptr, entry, target,
                                D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &out, &err);
        if (FAILED(hr)) {
            LOGE("Shader compile failed (%s): 0x%08X %s", entry, static_cast<unsigned>(hr),
                 err ? static_cast<const char*>(err->GetBufferPointer()) : "");
            out.Reset();
            return false;
        }
        return true;
    };
    bool ok = compile("VSMain", "vs_5_0", vs_) && compile("PSDown", "ps_5_0", psDown_) &&
              compile("PSBlurH", "ps_5_0", psBlurH_) && compile("PSBlurV", "ps_5_0", psBlurV_) &&
              compile("PSComposite", "ps_5_0", psComp_);
    if (ok) LOGI("Shaders compiled from %s", Utf8(path.wstring()).c_str());
    return ok;
}

bool Renderer::CreatePipelines() {
    // root signature: 16 root constants (b0), SRV table t0, SRV table t1, static linear-clamp sampler s0
    D3D12_DESCRIPTOR_RANGE r0{}, r1{};
    r0.RangeType = r1.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    r0.NumDescriptors = r1.NumDescriptors = 1;
    r0.BaseShaderRegister = 0;
    r1.BaseShaderRegister = 1;
    r0.OffsetInDescriptorsFromTableStart = r1.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
    D3D12_ROOT_PARAMETER rp[3]{};
    rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rp[0].Constants.ShaderRegister = 0;
    rp[0].Constants.Num32BitValues = 16;
    rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rp[1].ParameterType = rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp[1].DescriptorTable.NumDescriptorRanges = rp[2].DescriptorTable.NumDescriptorRanges = 1;
    rp[1].DescriptorTable.pDescriptorRanges = &r0;
    rp[2].DescriptorTable.pDescriptorRanges = &r1;
    rp[1].ShaderVisibility = rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC ss{};
    ss.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    ss.AddressU = ss.AddressV = ss.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    ss.MaxLOD = D3D12_FLOAT32_MAX;
    ss.ShaderRegister = 0;
    ss.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rsd{};
    rsd.NumParameters = 3;
    rsd.pParameters = rp;
    rsd.NumStaticSamplers = 1;
    rsd.pStaticSamplers = &ss;
    rsd.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;
    ComPtr<ID3DBlob> blob, err;
    HRESULT hr = D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1_0, &blob, &err);
    if (FAILED(hr)) { LOGE("SerializeRootSignature failed 0x%08X", static_cast<unsigned>(hr)); return false; }
    hr = device_->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&rs_));
    if (FAILED(hr)) { LOGE("CreateRootSignature failed 0x%08X", static_cast<unsigned>(hr)); return false; }

    auto make = [&](ID3DBlob* ps, DXGI_FORMAT fmt, ComPtr<ID3D12PipelineState>& out) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
        p.pRootSignature = rs_.Get();
        p.VS = {vs_->GetBufferPointer(), vs_->GetBufferSize()};
        p.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
        p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        p.RasterizerState.DepthClipEnable = TRUE;
        p.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        p.SampleMask = UINT_MAX;
        p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.NumRenderTargets = 1;
        p.RTVFormats[0] = fmt;
        p.SampleDesc.Count = 1;
        HRESULT h = device_->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&out));
        if (FAILED(h)) LOGE("CreateGraphicsPipelineState failed 0x%08X", static_cast<unsigned>(h));
        return SUCCEEDED(h);
    };
    const DXGI_FORMAT bf = DXGI_FORMAT_R16G16B16A16_FLOAT;
    return make(psDown_.Get(), bf, psoDown_) && make(psBlurH_.Get(), bf, psoBlurH_) && make(psBlurV_.Get(), bf, psoBlurV_) &&
           make(psComp_.Get(), format_, psoComp_);
}

// ---------------------------------------------------------------- resources
bool Renderer::CreateResources() {
    scene_.Reset(); bloomA_.Reset(); bloomB_.Reset();
    bw_ = std::max<UINT>(1, w_ / bloomDiv_);
    bh_ = std::max<UINT>(1, h_ / bloomDiv_);
    auto hp = HeapProps(D3D12_HEAP_TYPE_DEFAULT);
    auto tex = [&](UINT w, UINT h, DXGI_FORMAT f, D3D12_RESOURCE_FLAGS flags, ComPtr<ID3D12Resource>& out) {
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1;
        d.Format = f; d.SampleDesc.Count = 1; d.Flags = flags;
        d.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        HRESULT hr = device_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                                      nullptr, IID_PPV_ARGS(&out));
        if (FAILED(hr)) LOGE("CreateCommittedResource(%ux%u fmt %d) failed 0x%08X", w, h, (int)f, static_cast<unsigned>(hr));
        return SUCCEEDED(hr);
    };
    const DXGI_FORMAT bf = DXGI_FORMAT_R16G16B16A16_FLOAT;
    if (!tex(w_, h_, format_, D3D12_RESOURCE_FLAG_NONE, scene_) ||
        !tex(bw_, bh_, bf, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, bloomA_) ||
        !tex(bw_, bh_, bf, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, bloomB_))
        return false;

    auto srv = [&](ID3D12Resource* r, DXGI_FORMAT f, UINT slot) {
        D3D12_SHADER_RESOURCE_VIEW_DESC d{};
        d.Format = f;
        d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        d.Texture2D.MipLevels = 1;
        device_->CreateShaderResourceView(r, &d, SrvCpu(slot));
    };
    srv(scene_.Get(), format_, 0);
    srv(bloomA_.Get(), bf, 1);
    srv(bloomB_.Get(), bf, 2);
    device_->CreateRenderTargetView(bloomA_.Get(), nullptr, RtvCpu(kMaxBackbuffers + 0));
    device_->CreateRenderTargetView(bloomB_.Get(), nullptr, RtvCpu(kMaxBackbuffers + 1));
    return true;
}

bool Renderer::Init(IDXGISwapChain3* sc, ID3D12CommandQueue* q) {
    Shutdown();
    DXGI_SWAP_CHAIN_DESC sd{};
    if (FAILED(sc->GetDesc(&sd))) return false;
    if (sd.BufferCount == 0 || sd.BufferCount > kMaxBackbuffers) { LOGE("Unsupported buffer count %u", sd.BufferCount); return false; }
    format_ = sd.BufferDesc.Format;
    w_ = sd.BufferDesc.Width;
    h_ = sd.BufferDesc.Height;
    bufferCount_ = sd.BufferCount;
    hwnd_ = sd.OutputWindow;
    bloomDiv_ = Engine::Get().settings.bloomDivisor == 2 ? 2 : 4;
    if (!w_ || !h_) return false;

    if (FAILED(sc->GetDevice(IID_PPV_ARGS(&device_)))) { LOGE("GetDevice failed"); return false; }
    queue_ = q;

    bool ok = true;
    for (UINT i = 0; i < kFrames && ok; ++i)
        ok = SUCCEEDED(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc_[i])));
    ok = ok && SUCCEEDED(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc_[0].Get(), nullptr, IID_PPV_ARGS(&cl_)));
    if (ok) cl_->Close();
    ok = ok && SUCCEEDED(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)));
    if (ok) { fenceEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr); ok = fenceEvent_ != nullptr; }
    if (!ok) { LOGE("Failed creating command objects"); Shutdown(); return false; }

    rtvInc_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    srvInc_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = kMaxBackbuffers + 2;
    if (FAILED(device_->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rtvHeap_)))) { Shutdown(); return false; }
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.NumDescriptors = 4;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(device_->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&srvHeap_)))) { Shutdown(); return false; }

    if (!CompileShaders() || !CreatePipelines() || !CreateResources()) { Shutdown(); return false; }

    // GPU timestamp queries (measures NARZA's own cost)
    D3D12_QUERY_HEAP_DESC qd{};
    qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    qd.Count = kFrames * 2;
    auto rb = HeapProps(D3D12_HEAP_TYPE_READBACK);
    D3D12_RESOURCE_DESC bd{};
    bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bd.Width = kFrames * 2 * sizeof(UINT64);
    bd.Height = bd.DepthOrArraySize = bd.MipLevels = 1;
    bd.SampleDesc.Count = 1;
    bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (SUCCEEDED(device_->CreateQueryHeap(&qd, IID_PPV_ARGS(&queryHeap_))) &&
        SUCCEEDED(device_->CreateCommittedResource(&rb, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                   IID_PPV_ARGS(&queryBuf_))) &&
        SUCCEEDED(queue_->GetTimestampFrequency(&tsFreq_))) {
    } else {
        queryHeap_.Reset(); queryBuf_.Reset(); tsFreq_ = 0;
        LOGI("GPU timestamp queries unavailable; NARZA GPU cost will not be reported");
    }

    // ImGui backends (context lives for the whole process; DX12 backend is per-device)
    UiCreate(hwnd_);
    if (!ImGui_ImplDX12_Init(device_.Get(), static_cast<int>(kFrames), format_, srvHeap_.Get(), SrvCpu(3), SrvGpu(3))) {
        LOGE("ImGui_ImplDX12_Init failed");
        Shutdown();
        return false;
    }
    imguiDx12_ = true;
    LOGI("Renderer initialised: %ux%u fmt=%d buffers=%u bloomDiv=%d", w_, h_, static_cast<int>(format_), bufferCount_, bloomDiv_);
    return true;
}

void Renderer::WaitIdle() {
    if (!queue_ || !fence_ || !fenceEvent_) return;
    UINT64 v = ++fenceValue_;
    if (SUCCEEDED(queue_->Signal(fence_.Get(), v)) && fence_->GetCompletedValue() < v) {
        fence_->SetEventOnCompletion(v, fenceEvent_);
        WaitForSingleObject(fenceEvent_, 3000);
    }
}

void Renderer::Shutdown() {
    if (!device_) return;
    WaitIdle();
    if (imguiDx12_) { ImGui_ImplDX12_Shutdown(); imguiDx12_ = false; }
    psoDown_.Reset(); psoBlurH_.Reset(); psoBlurV_.Reset(); psoComp_.Reset(); rs_.Reset();
    scene_.Reset(); bloomA_.Reset(); bloomB_.Reset();
    queryHeap_.Reset(); queryBuf_.Reset();
    rtvHeap_.Reset(); srvHeap_.Reset();
    cl_.Reset();
    for (auto& a : alloc_) a.Reset();
    fence_.Reset();
    if (fenceEvent_) { CloseHandle(fenceEvent_); fenceEvent_ = nullptr; }
    queue_.Reset();
    device_.Reset();
    for (auto& v : frameFence_) v = 0;
    for (auto& v : slotHasQuery_) v = false;
    fenceValue_ = 0;
    frameIdx_ = 0;
    LOGI("Renderer shut down");
}

// ------------------------------------------------------------------- frame
void Renderer::DrawPass(ID3D12PipelineState* pso, D3D12_CPU_DESCRIPTOR_HANDLE rtv, UINT w, UINT h, UINT slot0, UINT slot1,
                        const float* c) {
    D3D12_VIEWPORT vp{0, 0, static_cast<float>(w), static_cast<float>(h), 0.f, 1.f};
    D3D12_RECT sc{0, 0, static_cast<LONG>(w), static_cast<LONG>(h)};
    cl_->SetPipelineState(pso);
    cl_->RSSetViewports(1, &vp);
    cl_->RSSetScissorRects(1, &sc);
    cl_->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    cl_->SetGraphicsRoot32BitConstants(0, 16, c, 0);
    cl_->SetGraphicsRootDescriptorTable(1, SrvGpu(slot0));
    cl_->SetGraphicsRootDescriptorTable(2, SrvGpu(slot1));
    cl_->DrawInstanced(3, 1, 0, 0);
}

void Renderer::Frame(IDXGISwapChain3* sc, const Settings& s, bool postfx, bool ui) {
    if (!postfx && !ui) return;

    if (postfx && s.bloomEnabled && s.bloomDivisor != bloomDiv_) {  // bloom resolution changed: rebuild size-dependent textures
        WaitIdle();
        bloomDiv_ = s.bloomDivisor == 2 ? 2 : 4;
        if (!CreateResources()) { LOGE("Bloom resize failed"); return; }
    }

    const UINT slot = frameIdx_;
    if (fence_->GetCompletedValue() < frameFence_[slot]) {
        fence_->SetEventOnCompletion(frameFence_[slot], fenceEvent_);
        if (WaitForSingleObject(fenceEvent_, 1000) != WAIT_OBJECT_0) { LOGE("Frame fence wait timeout"); return; }
    }

    // read back NARZA GPU time recorded the last time this slot was used
    if (queryBuf_ && slotHasQuery_[slot]) {
        D3D12_RANGE rr{slot * 2 * sizeof(UINT64), (slot * 2 + 2) * sizeof(UINT64)};
        UINT64* data = nullptr;
        if (SUCCEEDED(queryBuf_->Map(0, &rr, reinterpret_cast<void**>(&data)))) {
            UINT64 t0 = data[slot * 2], t1 = data[slot * 2 + 1];
            D3D12_RANGE wr{0, 0};
            queryBuf_->Unmap(0, &wr);
            if (t1 > t0 && tsFreq_) {
                double ms = double(t1 - t0) * 1000.0 / double(tsFreq_);
                gpuMs_ = gpuMs_ == 0 ? ms : gpuMs_ * 0.95 + ms * 0.05;
            }
        }
        slotHasQuery_[slot] = false;
    }

    UINT idx = sc->GetCurrentBackBufferIndex();
    ComPtr<ID3D12Resource> bb;
    if (FAILED(sc->GetBuffer(idx, IID_PPV_ARGS(&bb))) || idx >= kMaxBackbuffers) return;
    device_->CreateRenderTargetView(bb.Get(), nullptr, RtvCpu(idx));
    auto bbRtv = RtvCpu(idx);

    // UI frame must be built before recording (font upload etc. happens in NewFrame)
    ImDrawData* drawData = nullptr;
    if (ui) {
        std::lock_guard<std::recursive_mutex> uiLock(UiMutex());
        ImGui_ImplDX12_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        UiBuild();
        ImGui::Render();
        drawData = ImGui::GetDrawData();
    }

    alloc_[slot]->Reset();
    cl_->Reset(alloc_[slot].Get(), nullptr);
    ID3D12DescriptorHeap* heaps[] = {srvHeap_.Get()};
    cl_->SetDescriptorHeaps(1, heaps);

    const bool useTs = queryHeap_ && postfx;
    if (postfx) {
        if (useTs) cl_->EndQuery(queryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * 2);

        D3D12_RESOURCE_BARRIER b[2] = {Trans(bb.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE),
                                       Trans(scene_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST)};
        cl_->ResourceBarrier(2, b);
        cl_->CopyResource(scene_.Get(), bb.Get());
        D3D12_RESOURCE_BARRIER b2[2] = {Trans(bb.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET),
                                        Trans(scene_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)};
        cl_->ResourceBarrier(2, b2);

        cl_->SetGraphicsRootSignature(rs_.Get());
        cl_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        const float aspect = static_cast<float>(w_) / static_cast<float>(h_);
        const float srgbFlag = IsSrgb(format_) ? 1.f : 0.f;
        float c[16] = {std::exp2(s.exposure), s.contrast, s.saturation, s.tonemapStrength,
                       s.temperature, s.tint, s.vignette, s.sharpen,
                       s.bloomIntensity, s.bloomThreshold, static_cast<float>(s.tonemapMode), 0.f,
                       1.f / w_, 1.f / h_, srgbFlag, aspect};

        if (s.bloomEnabled) {
            c[11] = static_cast<float>(bloomDiv_);  // PSDown reads divisor from C.w
            D3D12_RESOURCE_BARRIER t = Trans(bloomA_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            cl_->ResourceBarrier(1, &t);
            DrawPass(psoDown_.Get(), RtvCpu(kMaxBackbuffers + 0), bw_, bh_, 0, 0, c);
            D3D12_RESOURCE_BARRIER t2[2] = {Trans(bloomA_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE),
                                            Trans(bloomB_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET)};
            cl_->ResourceBarrier(2, t2);

            float cb[16];
            std::copy(c, c + 16, cb);
            cb[12] = 1.f / bw_; cb[13] = 1.f / bh_;
            DrawPass(psoBlurH_.Get(), RtvCpu(kMaxBackbuffers + 1), bw_, bh_, 1, 1, cb);
            D3D12_RESOURCE_BARRIER t3[2] = {Trans(bloomB_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE),
                                            Trans(bloomA_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET)};
            cl_->ResourceBarrier(2, t3);
            DrawPass(psoBlurV_.Get(), RtvCpu(kMaxBackbuffers + 0), bw_, bh_, 2, 2, cb);
            D3D12_RESOURCE_BARRIER t4 = Trans(bloomA_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            cl_->ResourceBarrier(1, &t4);
            c[11] = 1.f;  // composite: bloom enabled flag
        } else {
            c[11] = 0.f;
        }
        DrawPass(psoComp_.Get(), bbRtv, w_, h_, 0, 1, c);

        if (useTs) {
            cl_->EndQuery(queryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * 2 + 1);
            cl_->ResolveQueryData(queryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * 2, 2, queryBuf_.Get(), slot * 2 * sizeof(UINT64));
            slotHasQuery_[slot] = true;
        }
    } else {
        D3D12_RESOURCE_BARRIER b = Trans(bb.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
        cl_->ResourceBarrier(1, &b);
    }

    if (ui && drawData) {
        cl_->OMSetRenderTargets(1, &bbRtv, FALSE, nullptr);
        ImGui_ImplDX12_RenderDrawData(drawData, cl_.Get());
    }

    D3D12_RESOURCE_BARRIER back = Trans(bb.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    cl_->ResourceBarrier(1, &back);
    cl_->Close();

    ID3D12CommandList* lists[] = {cl_.Get()};
    queue_->ExecuteCommandLists(1, lists);
    frameFence_[slot] = ++fenceValue_;
    queue_->Signal(fence_.Get(), frameFence_[slot]);
    frameIdx_ = (frameIdx_ + 1) % kFrames;
}

}  // namespace narza
