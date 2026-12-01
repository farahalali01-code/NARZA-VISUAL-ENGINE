# Test report
## Executed
- tests/test_core.cpp (ini parsing/BOM/CRLF, clamping, preset scoping, six distinct presets, disk overrides, name sanitising, user preset lifecycle, 1% low maths): ALL PASSED, g++ 13.3 Linux, `-Wall -Wextra` clean.
## Not executed (no Windows toolchain, no game, no GPU in the authoring environment)
- Windows compilation; initialisation; shutdown; loader compatibility; version detection; UI rendering; preset switching in-game; shader compilation; GPU resource lifetime; crash handling; installation; uninstallation; any performance measurement.
## Benchmarks
None. No FPS/VRAM/CPU figures exist; none are claimed. Use Performance tab CSV on the RTX 2060 and send results.
## Preset values
Initial guesses, never viewed in-game. Expect tuning.
