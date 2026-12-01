// NARZA Visual Engine - settings model. Single source of truth: the field table drives
// INI load/save, clamping, preset scoping AND the in-game UI, so no UI control can exist
// without a real backing setting.
#pragma once
#include <cstddef>
#include <string>
#include <vector>

#include "ini.h"

namespace narza {

struct Settings {
    // ---- General (stored in NARZA.ini only) ----
    bool enabled = true;          // master switch for all rendering effects
    bool strictVersion = false;   // refuse to hook if game version != supported
    int toggleKey = 0x2D;         // VK_INSERT
    int logLevel = 1;             // 0 error, 1 info, 2 debug
    bool perfCsv = false;         // write per-second perf CSV
    float uiScale = 1.25f;
    bool allow10bit = false;      // allow post-fx on R10G10B10A2 backbuffers (may be HDR10!)
    int hookDelayMs = 0;          // wait before installing hooks (compat knob, needs restart)

    // ---- Post-processing (preset-scoped) ----
    bool postfxEnabled = true;
    float exposure = 0.0f;        // EV stops
    float contrast = 1.0f;
    float saturation = 1.0f;
    float temperature = 0.0f;     // -1 cool .. +1 warm
    float tint = 0.0f;            // -1 green .. +1 magenta
    int tonemapMode = 1;          // 0 off, 1 filmic (ACES fit), 2 soft S-curve
    float tonemapStrength = 0.4f;
    float vignette = 0.0f;
    float sharpen = 0.0f;
    bool bloomEnabled = true;
    float bloomIntensity = 0.12f;
    float bloomThreshold = 0.55f;
    int bloomDivisor = 4;         // 2 = half-res (quality), 4 = quarter-res (fast)
};

struct FieldDesc {
    enum class Type { Bool, Int, Float };
    const char* section;
    const char* key;
    const char* group;   // UI grouping
    const char* label;   // UI label
    Type type;
    size_t offset;
    float minV, maxV;
    bool presetScoped;
    const char* options; // for Int combos: items separated by '\0', double-terminated; nullptr if slider
};

const std::vector<FieldDesc>& SettingsFields();

float GetField(const Settings& s, const FieldDesc& f);           // bool/int/float as float
void SetField(Settings& s, const FieldDesc& f, float v);          // clamps
void ClampSettings(Settings& s);

void SettingsToIni(const Settings& s, IniFile& ini, bool presetScopedOnly);
void SettingsFromIni(Settings& s, const IniFile& ini, bool presetScopedOnly);  // missing keys keep current value
bool PresetFieldsEqual(const Settings& a, const Settings& b);

}  // namespace narza
