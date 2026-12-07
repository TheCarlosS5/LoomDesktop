#include "loom/core/log.h"

#include <windows.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>

namespace loom::core {
namespace {

std::mutex g_log_mutex;
std::wstring g_log_path;

const wchar_t* LevelTag(LogLevel level) {
    switch (level) {
        case LogLevel::Debug: return L"DBG";
        case LogLevel::Info:  return L"INF";
        case LogLevel::Warn:  return L"WRN";
        case LogLevel::Error: return L"ERR";
    }
    return L"INF";
}

std::wstring GetLocalAppDataDir() {
    wchar_t buf[MAX_PATH]{};
    DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return std::wstring(buf, len);
    }
    return L".";
}

} // namespace

void InitLogger(std::wstring_view app_name) {
    std::lock_guard lock(g_log_mutex);
    std::filesystem::path dir = std::filesystem::path(GetLocalAppDataDir()) / L"LoomDesktop" / L"logs";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);

    std::wstring filename(app_name);
    filename += L".log";
    g_log_path = (dir / filename).wstring();
}

void Log(LogLevel level, std::wstring_view message) {
    SYSTEMTIME st{};
    GetLocalTime(&st);

    wchar_t prefix[64]{};
    std::swprintf(
        prefix, 64,
        L"%04u-%02u-%02u %02u:%02u:%02u.%03u [%s] ",
        st.wYear, st.wMonth, st.wDay,
        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
        LevelTag(level));

    std::wstring line;
    line.reserve(64 + message.size() + 2);
    line.append(prefix);
    line.append(message);
    line.push_back(L'\n');

    OutputDebugStringW(line.c_str());

    std::lock_guard lock(g_log_mutex);
    if (!g_log_path.empty()) {
        // Convert to UTF-8 for clean cross-editor log files.
        int utf8_len = WideCharToMultiByte(
            CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), nullptr, 0, nullptr, nullptr);
        if (utf8_len > 0) {
            std::string utf8(static_cast<size_t>(utf8_len), '\0');
            WideCharToMultiByte(
                CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), utf8.data(), utf8_len, nullptr, nullptr);
            std::ofstream out(g_log_path, std::ios::app | std::ios::binary);
            if (out) {
                out.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
            }
        }
    }
}

} // namespace loom::core
