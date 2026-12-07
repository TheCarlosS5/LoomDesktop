#pragma once
#include <string_view>

namespace loom::core {

enum class LogLevel { Debug, Info, Warn, Error };

/// Initializes the file logger under %LOCALAPPDATA%\LoomDesktop\logs\.
void InitLogger(std::wstring_view app_name);

/// Writes a thread-safe timestamped log line to disk and OutputDebugStringW.
void Log(LogLevel level, std::wstring_view message);

inline void LogDebug(std::wstring_view msg) { Log(LogLevel::Debug, msg); }
inline void LogInfo(std::wstring_view msg) { Log(LogLevel::Info, msg); }
inline void LogWarn(std::wstring_view msg) { Log(LogLevel::Warn, msg); }
inline void LogError(std::wstring_view msg) { Log(LogLevel::Error, msg); }

} // namespace loom::core
