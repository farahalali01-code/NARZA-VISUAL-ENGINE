# Feature status (honest)
| Feature | Status |
|---|---|
| Config load/save, clamping, preset scoping | Implemented & Tested (unit tests, Linux g++) |
| Preset manager (6 built-ins, user presets, sanitising) | Implemented & Tested (unit tests) |
| Frame-time stats / 1% low | Implemented & Tested (unit tests) |
| Logging, paths (long-path safe), version detection | Implemented, not compiled/tested |
| ASI/DllMain lifecycle | Implemented, not compiled/tested |
| D3D12/DXGI hooks (Present, Resize, ExecuteCommandLists) | Implemented, not compiled/tested |
| Post-FX renderer (copy → bloom chain → composite) | Implemented, not compiled/tested |
| HLSL shaders (SM5, runtime compiled) | Implemented, not compiled/tested |
| ImGui overlay + input capture | Implemented, not compiled/tested |
| Perf CSV, GPU timestamps | Implemented, not compiled/tested |
| Install / uninstall scripts | Implemented, not tested |
| Lighting, Sky, Clouds, Weather, Fog, Volumetrics | Not Implemented |
| Reflections, Ambient Occlusion, GI, Path Tracing | Not Implemented (need depth/GBuffer access) |
| Time control, Weather control | Not Implemented |
| HDR backbuffer support | Not Implemented (auto-disabled) |
| DLSS / NGX | Not Implemented (excluded by decision) |
