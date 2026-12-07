#include "loom/core/crash.h"
#include "loom/core/log.h"

#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
#include <filesystem>
#include <string>

namespace loom::core {
namespace {

wchar_t g_app_name[64] = L"loom";
void (*g_cleanup)() = nullptr;

std::wstring GetCrashDir() {
    wchar_t buf[MAX_PATH]{};
    DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    std::filesystem::path base = (len > 0 && len < MAX_PATH) ? std::filesystem::path(buf) : std::filesystem::path(L".");
    std::filesystem::path dir = base / L"LoomDesktop" / L"crashes";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir.wstring();
}

LONG WINAPI UnhandledFilter(EXCEPTION_POINTERS* exc_info) {
    if (auto cleanup = g_cleanup) {
        g_cleanup = nullptr;
        cleanup();
    }
    SYSTEMTIME st{};
    GetLocalTime(&st);

    wchar_t name[128]{};
    std::swprintf(
        name, 128,
        L"%s-%04u%02u%02u-%02u%02u%02u-%lu.dmp",
        g_app_name,
        st.wYear, st.wMonth, st.wDay,
        st.wHour, st.wMinute, st.wSecond,
        GetCurrentProcessId());

    std::filesystem::path path = std::filesystem::path(GetCrashDir()) / name;
    HANDLE file = CreateFileW(
        path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mei{};
        mei.ThreadId = GetCurrentThreadId();
        mei.ExceptionPointers = exc_info;
        mei.ClientPointers = FALSE;

        const MINIDUMP_TYPE dump_type = static_cast<MINIDUMP_TYPE>(
            MiniDumpNormal | MiniDumpWithIndirectlyReferencedMemory | MiniDumpScanMemory);
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, dump_type, &mei, nullptr, nullptr);
        CloseHandle(file);
    }

    wchar_t msg[256]{};
    DWORD code = (exc_info && exc_info->ExceptionRecord) ? exc_info->ExceptionRecord->ExceptionCode : 0;
    std::swprintf(msg, 256, L"Unhandled exception 0x%08lX; minidump written to %s", code, path.c_str());
    LogError(msg);

    return EXCEPTION_EXECUTE_HANDLER;
}

} // namespace

void SetCrashCleanup(void (*cleanup)()) {
    g_cleanup = cleanup;
}

void InstallCrashHandler(const wchar_t* app_name) {
    if (app_name && app_name[0] != L'\0') {
        wcsncpy_s(g_app_name, app_name, _TRUNCATE);
    }
    SetUnhandledExceptionFilter(UnhandledFilter);
}

} // namespace loom::core
