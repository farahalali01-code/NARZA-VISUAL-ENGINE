// Paths, logging, game version detection.
#include <cstdarg>
#include <cwctype>
#include <cstdio>
#include <mutex>

#include "win_common.h"

#pragma comment(lib, "version.lib")

namespace narza {

// ------------------------------------------------------------------ paths
static HMODULE g_module = nullptr;
void SetModuleHandle(HMODULE h) { g_module = h; }
HMODULE GetThisModule() { return g_module; }

static fs::path ModulePathOf(HMODULE h) {
    std::wstring buf(512, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(h, buf.data(), static_cast<DWORD>(buf.size()));
        if (n == 0) return {};
        if (n < buf.size() - 1) { buf.resize(n); return fs::path(buf); }
        if (buf.size() >= 32768) return {};
        buf.resize(buf.size() * 2);
    }
}
fs::path ExePath() { return ModulePathOf(nullptr); }
fs::path ModuleDir() { return ModulePathOf(g_module).parent_path(); }
fs::path DataDir() { return ModuleDir() / L"NARZA"; }

std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// ---------------------------------------------------------------- logging
static std::mutex g_logMutex;
static FILE* g_log = nullptr;
static LogLevel g_level = LogLevel::Info;

void LogSetLevel(LogLevel l) { g_level = l; }

void LogInit(const fs::path& dir, LogLevel level) {
    std::lock_guard<std::mutex> lk(g_logMutex);
    g_level = level;
    if (g_log) return;
    std::error_code ec;
    fs::create_directories(dir, ec);
    fs::path cur = dir / L"NARZA.log", prev = dir / L"NARZA.prev.log";
    fs::remove(prev, ec);
    fs::rename(cur, prev, ec);  // keep one previous session
    g_log = _wfopen(cur.c_str(), L"wb");
}

void LogShutdown() {
    std::lock_guard<std::mutex> lk(g_logMutex);
    if (g_log) { fclose(g_log); g_log = nullptr; }
}

void LogWrite(LogLevel level, const char* fmt, ...) {
    if (level > g_level) return;
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    SYSTEMTIME t;
    GetLocalTime(&t);
    static const char* tag[] = {"ERR", "INF", "DBG"};
    std::lock_guard<std::mutex> lk(g_logMutex);
    if (!g_log) return;
    fprintf(g_log, "%02d:%02d:%02d.%03d [%s] [t%lu] %s\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
            tag[static_cast<int>(level)], GetCurrentThreadId(), msg);
    fflush(g_log);
}

// ----------------------------------------------------------- game version
GameVersion DetectGameVersion() {
    GameVersion v;
    fs::path exe = ExePath();
    std::wstring name = exe.filename().wstring();
    for (auto& c : name) c = static_cast<wchar_t>(towlower(c));
    v.exeName = Utf8(name);

    DWORD dummy = 0;
    DWORD size = GetFileVersionInfoSizeW(exe.c_str(), &dummy);
    if (!size) return v;
    std::string data(size, '\0');
    if (!GetFileVersionInfoW(exe.c_str(), 0, size, data.data())) return v;
    VS_FIXEDFILEINFO* ffi = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<LPVOID*>(&ffi), &len) || !ffi) return v;
    v.major = HIWORD(ffi->dwFileVersionMS);
    v.minor = LOWORD(ffi->dwFileVersionMS);
    v.build = HIWORD(ffi->dwFileVersionLS);
    v.revision = LOWORD(ffi->dwFileVersionLS);
    char b[64];
    snprintf(b, sizeof b, "%u.%u.%u.%u", v.major, v.minor, v.build, v.revision);
    v.text = b;
    v.valid = true;
    return v;
}

bool IsGtaProcess(const GameVersion& v) { return v.exeName.find("gta5") != std::string::npos; }
bool IsSupportedVersion(const GameVersion& v) { return v.valid && v.text == NARZA_SUPPORTED_GAME_VERSION; }

}  // namespace narza
