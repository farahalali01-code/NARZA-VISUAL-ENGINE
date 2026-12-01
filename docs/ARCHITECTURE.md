# Architecture
src/core (portable, tested): ini, settings (field table drives INI+UI), presets, perf_stats.
src/win: platform (paths/log/version) → engine (state, per-Present orchestration) → hooks (MinHook: Present/Present1/Resize/SetColorSpace1/ExecuteCommandLists) → renderer (D3D12: scene copy, bloom down/blurH/blurV, composite, ImGui, timestamps) → ui (ImGui + WndProc).
Frame flow: Present hook → Engine::OnPresent (SEH-guarded) → toggle key → Renderer::Frame records on its own allocator ring (3 frames) and submits to the game's direct queue before the real Present executes.
Design rule: every UI control maps to a Settings field consumed by the renderer.
AuraV: only publicly visible facts were used (file hashes, third-party notices, README text). No decompilation, no bank decryption, no code reuse.
