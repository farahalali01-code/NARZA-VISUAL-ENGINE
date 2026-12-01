#include "settings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace narza {

#define F_BOOL(sec, key, grp, lbl, member, scoped) \
    {sec, key, grp, lbl, FieldDesc::Type::Bool, offsetof(Settings, member), 0.f, 1.f, scoped, nullptr}
#define F_INT(sec, key, grp, lbl, member, lo, hi, scoped, opts) \
    {sec, key, grp, lbl, FieldDesc::Type::Int, offsetof(Settings, member), (float)(lo), (float)(hi), scoped, opts}
#define F_FLT(sec, key, grp, lbl, member, lo, hi, scoped) \
    {sec, key, grp, lbl, FieldDesc::Type::Float, offsetof(Settings, member), lo, hi, scoped, nullptr}

const std::vector<FieldDesc>& SettingsFields() {
    static const std::vector<FieldDesc> kFields = {
        F_BOOL("General", "Enabled", "General", "Enable NARZA effects", enabled, false),
        F_BOOL("General", "StrictVersion", "General", "Strict game version check (needs restart)", strictVersion, false),
        F_INT("General", "ToggleKey", "Hidden", "Toggle key", toggleKey, 1, 254, false, nullptr),
        F_INT("General", "LogLevel", "General", "Log level", logLevel, 0, 2, false, "Error\0Info\0Debug\0\0"),
        F_BOOL("General", "PerfCsv", "General", "Write performance CSV log", perfCsv, false),
        F_FLT("General", "UiScale", "General", "UI scale", uiScale, 0.75f, 2.5f, false),
        F_INT("General", "HookDelayMs", "Hidden", "Hook delay (ms)", hookDelayMs, 0, 30000, false, nullptr),
        F_BOOL("General", "Allow10BitPostFx", "General", "Process 10-bit backbuffers (may be HDR10)", allow10bit, false),

        F_BOOL("PostFX", "Enabled", "Master", "Post-processing", postfxEnabled, true),
        F_FLT("PostFX", "Exposure", "Color", "Exposure (EV)", exposure, -3.f, 3.f, true),
        F_FLT("PostFX", "Contrast", "Color", "Contrast", contrast, 0.5f, 1.6f, true),
        F_FLT("PostFX", "Saturation", "Color", "Saturation", saturation, 0.0f, 2.0f, true),
        F_FLT("PostFX", "Temperature", "Color", "Temperature (cool..warm)", temperature, -1.f, 1.f, true),
        F_FLT("PostFX", "Tint", "Color", "Tint (green..magenta)", tint, -1.f, 1.f, true),
        F_INT("PostFX", "TonemapMode", "Tone", "Curve", tonemapMode, 0, 2, true, "Off\0Filmic (ACES fit)\0Soft S-curve\0\0"),
        F_FLT("PostFX", "TonemapStrength", "Tone", "Curve strength", tonemapStrength, 0.f, 1.f, true),
        F_FLT("PostFX", "Vignette", "Detail", "Vignette", vignette, 0.f, 1.f, true),
        F_FLT("PostFX", "Sharpen", "Detail", "Sharpen", sharpen, 0.f, 1.f, true),
        F_BOOL("PostFX", "BloomEnabled", "Bloom", "Bloom", bloomEnabled, true),
        F_FLT("PostFX", "BloomIntensity", "Bloom", "Bloom intensity", bloomIntensity, 0.f, 1.f, true),
        F_FLT("PostFX", "BloomThreshold", "Bloom", "Bloom threshold", bloomThreshold, 0.1f, 1.0f, true),
        F_INT("PostFX", "BloomDivisor", "Bloom", "Bloom resolution", bloomDivisor, 2, 4, true, nullptr),
    };
    return kFields;
}

static char* Ptr(Settings& s, const FieldDesc& f) { return reinterpret_cast<char*>(&s) + f.offset; }
static const char* Ptr(const Settings& s, const FieldDesc& f) { return reinterpret_cast<const char*>(&s) + f.offset; }

float GetField(const Settings& s, const FieldDesc& f) {
    switch (f.type) {
        case FieldDesc::Type::Bool: return *reinterpret_cast<const bool*>(Ptr(s, f)) ? 1.f : 0.f;
        case FieldDesc::Type::Int: return static_cast<float>(*reinterpret_cast<const int*>(Ptr(s, f)));
        default: return *reinterpret_cast<const float*>(Ptr(s, f));
    }
}

void SetField(Settings& s, const FieldDesc& f, float v) {
    if (!std::isfinite(v)) return;
    v = std::min(std::max(v, f.minV), f.maxV);
    switch (f.type) {
        case FieldDesc::Type::Bool: *reinterpret_cast<bool*>(Ptr(s, f)) = v >= 0.5f; break;
        case FieldDesc::Type::Int: *reinterpret_cast<int*>(Ptr(s, f)) = static_cast<int>(std::lround(v)); break;
        default: *reinterpret_cast<float*>(Ptr(s, f)) = v; break;
    }
}

void ClampSettings(Settings& s) {
    for (const auto& f : SettingsFields()) SetField(s, f, GetField(s, f));
    if (s.bloomDivisor != 2 && s.bloomDivisor != 4) s.bloomDivisor = 4;
}

static std::string ToStr(const Settings& s, const FieldDesc& f) {
    char buf[64];
    float v = GetField(s, f);
    if (f.type == FieldDesc::Type::Float) std::snprintf(buf, sizeof buf, "%.4f", v);
    else std::snprintf(buf, sizeof buf, "%d", static_cast<int>(std::lround(v)));
    return buf;
}

void SettingsToIni(const Settings& s, IniFile& ini, bool presetScopedOnly) {
    for (const auto& f : SettingsFields()) {
        if (presetScopedOnly && !f.presetScoped) continue;
        if (!presetScopedOnly && f.presetScoped) continue;  // NARZA.ini holds only general settings
        ini.Set(f.section, f.key, ToStr(s, f));
    }
}

void SettingsFromIni(Settings& s, const IniFile& ini, bool presetScopedOnly) {
    for (const auto& f : SettingsFields()) {
        if (presetScopedOnly != f.presetScoped) continue;
        auto v = ini.Get(f.section, f.key);
        if (!v) continue;
        char* end = nullptr;
        double d = std::strtod(v->c_str(), &end);
        if (end == v->c_str()) continue;  // not a number: keep current value
        SetField(s, f, static_cast<float>(d));
    }
}

bool PresetFieldsEqual(const Settings& a, const Settings& b) {
    for (const auto& f : SettingsFields()) {
        if (!f.presetScoped) continue;
        if (std::fabs(GetField(a, f) - GetField(b, f)) > 1e-4f) return false;
    }
    return true;
}

}  // namespace narza
