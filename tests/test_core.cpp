#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>

#include "core/perf_stats.h"
#include "core/presets.h"
#include "core/settings.h"

using namespace narza;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static void TestIni() {
    IniFile a;
    a.LoadFromString("\xEF\xBB\xBF; comment\r\n[General]\r\nFoo = 1.5\r\nbar=x y\r\n[Other]\r\nk=v\r\n");
    CHECK(a.Get("general", "foo").value() == "1.5");
    CHECK(a.Get("General", "bar").value() == "x y");
    CHECK(!a.Get("General", "nope").has_value());
    IniFile b;
    b.LoadFromString(a.ToString());
    CHECK(b.Get("Other", "k").value() == "v");
}

static void TestSettings() {
    Settings s;
    s.exposure = 99.f; s.bloomDivisor = 3; s.contrast = -4.f;
    ClampSettings(s);
    CHECK(s.exposure == 3.f); CHECK(s.bloomDivisor == 4); CHECK(s.contrast == 0.5f);
    IniFile ini; ini.LoadFromString("[PostFX]\nExposure=abc\nSaturation=1.5\nBloomEnabled=0\n");
    Settings t; t.exposure = 0.7f;
    SettingsFromIni(t, ini, true);
    CHECK(t.exposure == 0.7f);               // garbage keeps value
    CHECK(std::fabs(t.saturation - 1.5f) < 1e-6f);
    CHECK(!t.bloomEnabled);
    // general vs preset scope
    IniFile g; SettingsToIni(t, g, false);
    CHECK(!g.Get("PostFX", "Exposure").has_value());
    CHECK(g.Get("General", "UiScale").has_value());
    // round trip preset scope
    IniFile p; SettingsToIni(t, p, true);
    Settings u; SettingsFromIni(u, p, true);
    CHECK(PresetFieldsEqual(t, u));
}

static void TestPresets() {
    auto dir = std::filesystem::temp_directory_path() / "narza_test_presets";
    std::filesystem::remove_all(dir);
    PresetManager pm(dir);
    pm.EnsureBuiltinsOnDisk();
    pm.Refresh();
    CHECK(pm.Names().size() == 6);
    // all six built-ins are distinct
    for (size_t i = 0; i < 6; ++i)
        for (size_t j = i + 1; j < 6; ++j) {
            Settings a, b; BuiltinPreset(pm.Names()[i], a); BuiltinPreset(pm.Names()[j], b);
            CHECK(!PresetFieldsEqual(a, b));
        }
    // disk edit overrides built-in; EnsureBuiltins does not clobber it
    Settings s; pm.Load("NARZA NATURAL", s); s.exposure = 1.25f;
    CHECK(pm.Save("NARZA NATURAL", s));
    pm.EnsureBuiltinsOnDisk();
    Settings r; pm.Load("NARZA NATURAL", r);
    CHECK(std::fabs(r.exposure - 1.25f) < 1e-4f);
    Settings bi; pm.LoadBuiltin("NARZA NATURAL", bi);
    CHECK(bi.exposure == 0.f);
    // user preset lifecycle + name sanitising
    CHECK(PresetManager::SanitizeName("../evil/na*me") == "evilname");
    CHECK(pm.Save("My Look", s)); CHECK(pm.Names().size() == 7);
    CHECK(!pm.Delete("NARZA ULTRA"));
    CHECK(pm.Delete("My Look")); CHECK(pm.Names().size() == 6);
    std::filesystem::remove_all(dir);
}

static void TestStats() {
    FrameStats st(1000);
    for (int i = 0; i < 99; ++i) st.Push(10.0);
    st.Push(50.0);
    auto s = st.Snapshot();
    CHECK(std::fabs(s.avgMs - 10.4) < 1e-9);
    CHECK(std::fabs(s.onePercentLowFps - 20.0) < 1e-9);
    CHECK(s.maxMs == 50.0);
    st.Push(-1); st.Push(99999);
    CHECK(st.Count() == 100);
}

int main() {
    TestIni(); TestSettings(); TestPresets(); TestStats();
    std::printf(g_fail ? "%d FAILED\n" : "ALL PASSED\n", g_fail);
    return g_fail ? 1 : 0;
}
