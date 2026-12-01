#include "presets.h"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace narza {

namespace {
struct P {
    const char* name;
    float exposure, contrast, saturation, temperature, tint;
    int tmMode;
    float tmStrength, vignette, sharpen;
    bool bloom;
    float bloomI, bloomT;
    int bloomDiv;
};
const P kBuiltins[] = {
    //  name                     exp    con    sat    temp   tint  tm  tmS   vig   shp   bloom bI    bT    div
    {"NARZA NATURAL",           0.00f, 1.03f, 1.05f, 0.00f, 0.0f, 1, 0.35f, 0.08f, 0.25f, true, 0.12f, 0.55f, 4},
    {"NARZA CINEMATIC",        -0.10f, 1.12f, 0.92f, 0.12f, -0.03f, 1, 0.60f, 0.25f, 0.20f, true, 0.22f, 0.50f, 4},
    {"NARZA REALISTIC NIGHT",   0.25f, 1.08f, 0.95f, -0.08f, 0.0f, 2, 0.50f, 0.20f, 0.20f, true, 0.28f, 0.40f, 4},
    {"NARZA OVERCAST",          0.05f, 0.97f, 0.85f, -0.05f, 0.0f, 2, 0.30f, 0.10f, 0.30f, true, 0.10f, 0.65f, 4},
    {"NARZA PERFORMANCE",       0.00f, 1.02f, 1.03f, 0.00f, 0.0f, 1, 0.30f, 0.00f, 0.15f, false, 0.00f, 0.55f, 4},
    {"NARZA ULTRA",             0.00f, 1.05f, 1.05f, 0.03f, 0.0f, 1, 0.45f, 0.12f, 0.30f, true, 0.18f, 0.50f, 2},
};
}  // namespace

const std::vector<std::string>& BuiltinPresetNames() {
    static const std::vector<std::string> v = [] {
        std::vector<std::string> r;
        for (const auto& p : kBuiltins) r.emplace_back(p.name);
        return r;
    }();
    return v;
}

bool BuiltinPreset(const std::string& name, Settings& s) {
    for (const auto& p : kBuiltins) {
        if (name != p.name) continue;
        s.postfxEnabled = true;
        s.exposure = p.exposure; s.contrast = p.contrast; s.saturation = p.saturation;
        s.temperature = p.temperature; s.tint = p.tint;
        s.tonemapMode = p.tmMode; s.tonemapStrength = p.tmStrength;
        s.vignette = p.vignette; s.sharpen = p.sharpen;
        s.bloomEnabled = p.bloom; s.bloomIntensity = p.bloomI; s.bloomThreshold = p.bloomT; s.bloomDivisor = p.bloomDiv;
        ClampSettings(s);
        return true;
    }
    return false;
}

bool PresetManager::IsBuiltin(const std::string& name) {
    const auto& n = BuiltinPresetNames();
    return std::find(n.begin(), n.end(), name) != n.end();
}

std::string PresetManager::SanitizeName(const std::string& in) {
    std::string out;
    for (unsigned char c : in) {
        if (std::isalnum(c) || c == ' ' || c == '_' || c == '-') out.push_back(static_cast<char>(c));
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    if (out.size() > 48) out.resize(48);
    return out;
}

std::filesystem::path PresetManager::PathFor(const std::string& name) const {
    return dir_ / (SanitizeName(name) + ".ini");
}

void PresetManager::EnsureBuiltinsOnDisk() {
    std::error_code ec;
    std::filesystem::create_directories(dir_, ec);
    for (const auto& n : BuiltinPresetNames()) {
        auto p = PathFor(n);
        if (std::filesystem::exists(p, ec)) continue;
        Settings s;
        BuiltinPreset(n, s);
        IniFile ini;
        SettingsToIni(s, ini, true);
        ini.SaveToFile(p);
    }
}

void PresetManager::Refresh() {
    names_.clear();
    // Built-ins always first, in fixed order.
    for (const auto& n : BuiltinPresetNames()) names_.push_back(n);
    std::error_code ec;
    std::vector<std::string> user;
    for (const auto& e : std::filesystem::directory_iterator(dir_, ec)) {
        if (!e.is_regular_file(ec) || e.path().extension() != ".ini") continue;
        std::string stem = e.path().stem().string();
        if (stem.empty() || IsBuiltin(stem)) continue;
        user.push_back(stem);
    }
    std::sort(user.begin(), user.end());
    names_.insert(names_.end(), user.begin(), user.end());
}

bool PresetManager::Load(const std::string& name, Settings& s) const {
    IniFile ini;
    if (ini.LoadFromFile(PathFor(name))) {
        SettingsFromIni(s, ini, true);
        ClampSettings(s);
        return true;
    }
    return LoadBuiltin(name, s);
}

bool PresetManager::LoadBuiltin(const std::string& name, Settings& s) const { return BuiltinPreset(name, s); }

bool PresetManager::Save(const std::string& name, const Settings& s) {
    std::string clean = SanitizeName(name);
    if (clean.empty()) return false;
    IniFile ini;
    SettingsToIni(s, ini, true);
    bool ok = ini.SaveToFile(PathFor(clean));
    Refresh();
    return ok;
}

bool PresetManager::Delete(const std::string& name) {
    if (IsBuiltin(name)) return false;
    std::error_code ec;
    bool ok = std::filesystem::remove(PathFor(name), ec);
    Refresh();
    return ok && !ec;
}

}  // namespace narza
