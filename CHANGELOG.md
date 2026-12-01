# Changelog
## 0.2.1 (phase 1/2 review fixes; still untested in-game)
- ImGui mutex, exact swapchain->queue mapping via DXGI factory hooks, primary-swapchain selection, HookDelayMs, MinHook v1.3.3.
- CI now validates the produced NARZA.asi (x64 DLL, static CRT, dependency whitelist, imports resolve, inert outside GTA) and compiles shaders with fxc.
- See docs/REVIEW_PHASE1.md.

## 0.2.0 (alpha, untested in-game)
- Rewrite from scratch (clean-room). Replaces 0.1.0 bootstrap; its known defects (GetDetectedGameVersion declaration, `_refresh`, NARZA_VERSION define, DllMain thread lifecycle, MAX_PATH) no longer exist because that code was not reused.
- DllMain starts a single init thread, does no heavy work; process-termination detach is a no-op.
- D3D12/DXGI Present hook (MinHook) with Present1/ResizeBuffers/SetColorSpace1 tracking, SEH + C++ exception self-disable.
- Post-FX pass: exposure, white balance, contrast, filmic/S-curve, saturation, vignette, sharpen, bloom.
- ImGui overlay (dark/gold), 6 presets, user presets, INI persistence, perf stats + CSV, GPU timestamp for NARZA passes.
- Portable-core unit tests (ini, settings, presets, frame stats): passing on Linux/g++.
- GitHub Actions Windows x64 build + packaging.
