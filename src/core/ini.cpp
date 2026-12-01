#include "ini.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <system_error>

namespace narza {

static std::string Trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

bool IniFile::IEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

bool IniFile::LoadFromString(const std::string& textIn) {
    sections_.clear();
    std::string text = textIn;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF)
        text.erase(0, 3);  // UTF-8 BOM
    std::istringstream in(text);
    std::string line, current;
    while (std::getline(in, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[') {
            auto close = line.find(']');
            if (close == std::string::npos) continue;
            current = Trim(line.substr(1, close - 1));
            continue;
        }
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        Set(current, Trim(line.substr(0, eq)), Trim(line.substr(eq + 1)));
    }
    return true;
}

bool IniFile::LoadFromFile(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    return LoadFromString(ss.str());
}

std::string IniFile::ToString() const {
    std::string out;
    for (const auto& s : sections_) {
        out += "[" + s.name + "]\n";
        for (const auto& kv : s.kv) out += kv.first + "=" + kv.second + "\n";
        out += "\n";
    }
    return out;
}

bool IniFile::SaveToFile(const std::filesystem::path& path) const {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::filesystem::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        const std::string s = ToString();
        f.write(s.data(), static_cast<std::streamsize>(s.size()));
        if (!f) return false;
    }
    std::filesystem::rename(tmp, path, ec);  // replaces existing on both POSIX and Windows (std::filesystem)
    if (ec) {
        std::filesystem::remove(path, ec);
        ec.clear();
        std::filesystem::rename(tmp, path, ec);
    }
    return !ec;
}

std::optional<std::string> IniFile::Get(const std::string& section, const std::string& key) const {
    for (const auto& s : sections_) {
        if (!IEquals(s.name, section)) continue;
        for (const auto& kv : s.kv)
            if (IEquals(kv.first, key)) return kv.second;
    }
    return std::nullopt;
}

void IniFile::Set(const std::string& section, const std::string& key, const std::string& value) {
    for (auto& s : sections_) {
        if (!IEquals(s.name, section)) continue;
        for (auto& kv : s.kv)
            if (IEquals(kv.first, key)) {
                kv.second = value;
                return;
            }
        s.kv.emplace_back(key, value);
        return;
    }
    sections_.push_back({section, {{key, value}}});
}

}  // namespace narza
