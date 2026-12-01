#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <filesystem>
#include <string>

#define NARZA_VERSION_STRING "0.2.1"
#define NARZA_SUPPORTED_GAME_VERSION "1.0.1158.16"

namespace narza {
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

// ---- paths (long-path safe: no MAX_PATH buffers) ----
void SetModuleHandle(HMODULE h);
HMODULE GetThisModule();
fs::path ModuleDir();     // directory containing NARZA.asi
fs::path DataDir();       // <ModuleDir>/NARZA  (config, presets, shaders, logs)
fs::path ExePath();       // host executable

// ---- logging ----
enum class LogLevel { Error = 0, Info = 1, Debug = 2 };
void LogInit(const fs::path& logDir, LogLevel level);
void LogSetLevel(LogLevel level);
void LogShutdown();
void LogWrite(LogLevel level, const char* fmt, ...);
#define LOGE(...) ::narza::LogWrite(::narza::LogLevel::Error, __VA_ARGS__)
#define LOGI(...) ::narza::LogWrite(::narza::LogLevel::Info, __VA_ARGS__)
#define LOGD(...) ::narza::LogWrite(::narza::LogLevel::Debug, __VA_ARGS__)

// ---- game version ----
struct GameVersion {
    bool valid = false;
    unsigned major = 0, minor = 0, build = 0, revision = 0;
    std::string text;      // "a.b.c.d"
    std::string exeName;   // lowercase file name
};
GameVersion DetectGameVersion();
bool IsGtaProcess(const GameVersion& v);
bool IsSupportedVersion(const GameVersion& v);

std::string Utf8(const std::wstring& w);
}  // namespace narza
