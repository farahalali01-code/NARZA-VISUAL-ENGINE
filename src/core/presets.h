// NARZA Visual Engine - preset manager (portable)
#pragma once
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "settings.h"

namespace narza {

// The six built-in presets. Values are INITIAL, UNVALIDATED starting points (see docs/TEST_REPORT.md).
const std::vector<std::string>& BuiltinPresetNames();
bool BuiltinPreset(const std::string& name, Settings& out);  // applies preset-scoped fields over `out`

class PresetManager {
public:
    explicit PresetManager(std::filesystem::path dir) : dir_(std::move(dir)) {}

    void EnsureBuiltinsOnDisk();            // writes missing built-in preset files, never overwrites edits
    void Refresh();                         // rescans directory
    const std::vector<std::string>& Names() const { return names_; }

    bool Load(const std::string& name, Settings& s) const;      // disk first, built-in fallback
    bool LoadBuiltin(const std::string& name, Settings& s) const;
    bool Save(const std::string& name, const Settings& s);
    bool Delete(const std::string& name);                        // user presets only
    static bool IsBuiltin(const std::string& name);
    static std::string SanitizeName(const std::string& name);

private:
    std::filesystem::path PathFor(const std::string& name) const;
    std::filesystem::path dir_;
    std::vector<std::string> names_;
};

}  // namespace narza
