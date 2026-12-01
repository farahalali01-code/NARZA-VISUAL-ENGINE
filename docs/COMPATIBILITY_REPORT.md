# Compatibility report (assumptions, NOT verified in-game)
- Target: GTA V Enhanced 1.0.1158.16, process name must contain "gta5". Version mismatch only warns unless StrictVersion=1.
- Loading: relies on an existing ASI loader. Not verified which of xinput1_4.dll / dinput8.dll / ScriptHookV loads ASIs in Enhanced; NARZA adds no loader.
- Hooking: vtables read from a throw-away D3D12 device/swapchain. Risk: if the game uses a wrapped swapchain (e.g. Streamline/other interposer), hooks may never fire; log will show hooks created but no "First Present" line.
- Queue selection: the last DIRECT queue seen in ExecuteCommandLists. If the swapchain uses another queue, ordering/barriers may be wrong. Unverified.
- Backbuffer: SDR 8-bit formats supported; 10-bit opt-in; float/HDR disabled automatically.
- Input: WndProc subclass swallows mouse/keyboard while the UI is open; if the game reads input via other APIs the camera may still move. Unverified.
- Other overlays/mods (ReShade, RTSS, Steam overlay, AuraV): untested; may conflict. Do not run together with AuraV.
- GTA Online / BattlEye: unsupported; use offline only.
