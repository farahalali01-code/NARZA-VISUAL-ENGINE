// NARZA Visual Engine - minimal INI reader/writer (portable, no Windows headers)
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace narza {

class IniFile {
public:
    bool LoadFromString(const std::string& text);
    bool LoadFromFile(const std::filesystem::path& path);
    std::string ToString() const;
    // Atomic-ish save: writes <path>.tmp then renames over the target.
    bool SaveToFile(const std::filesystem::path& path) const;

    std::optional<std::string> Get(const std::string& section, const std::string& key) const;
    void Set(const std::string& section, const std::string& key, const std::string& value);

private:
    struct Section {
        std::string name;
        std::vector<std::pair<std::string, std::string>> kv;
    };
    std::vector<Section> sections_;
    static bool IEquals(const std::string& a, const std::string& b);
};

}  // namespace narza
