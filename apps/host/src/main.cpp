#include "loom/core/crash.h"
#include "loom/core/log.h"
#include "loom/sys/taskbar.h"

#include <windows.h>
#include <chrono>
#include <deque>
#include <filesystem>
#include <string>

namespace {

constexpr int kPanicHotkeyId = 1;

std::wstring GetSiblingShellPath() {
    wchar_t exe_path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe_path, MAX_PATH);
    std::filesystem::path dir = std::filesystem::path(exe_path).parent_path();
    return (dir / L"loom-shell.exe").wstring();
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    loom::core::InitLogger(L"loom-host");
    loom::core::InstallCrashHandler(L"loom-host");
    loom::core::LogInfo(L"loom-host starting");

    // Job Object guarantees loom-shell.exe never outlives loom-host.exe.
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
    }

    // Global panic hotkey: Ctrl+Alt+Shift+R
    RegisterHotKey(nullptr, kPanicHotkeyId, MOD_CONTROL | MOD_ALT | MOD_SHIFT, 'R');

    const std::wstring shell_exe = GetSiblingShellPath();
    std::deque<std::chrono::steady_clock::time_point> crash_times;

    while (true) {
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};

        std::wstring cmd = L"\"" + shell_exe + L"\"";
        if (!CreateProcessW(
                shell_exe.c_str(),
                cmd.data(),
                nullptr, nullptr, FALSE,
                CREATE_BREAKAWAY_FROM_JOB,
                nullptr, nullptr, &si, &pi)) {
            if (!CreateProcessW(
                    shell_exe.c_str(),
                    cmd.data(),
                    nullptr, nullptr, FALSE,
                    0,
                    nullptr, nullptr, &si, &pi)) {
                loom::core::LogError(L"Failed to launch loom-shell.exe");
                break;
            }
        }

        if (job) {
            AssignProcessToJobObject(job, pi.hProcess);
        }

        bool panic_triggered = false;
        while (true) {
            DWORD wait = MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, INFINITE, QS_ALLINPUT);
            if (wait == WAIT_OBJECT_0) {
                break;
            }
            MSG msg{};
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_HOTKEY && msg.wParam == kPanicHotkeyId) {
                    loom::core::LogWarn(L"Panic hotkey Ctrl+Alt+Shift+R triggered; terminating shell");
                    TerminateProcess(pi.hProcess, 0);
                    panic_triggered = true;
                }
            }
        }

        DWORD exit_code = 0;
        GetExitCodeProcess(pi.hProcess, &exit_code);
        // A shell that was killed (panic hotkey) or crashed cannot restore the taskbar itself.
        loom::sys::TaskbarHider::RestorePending();
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);

        if (panic_triggered || exit_code == 0) {
            loom::core::LogInfo(L"loom-shell exited cleanly");
            break;
        }

        const auto now = std::chrono::steady_clock::now();
        crash_times.push_back(now);
        while (!crash_times.empty() && (now - crash_times.front()) > std::chrono::seconds(60)) {
            crash_times.pop_front();
        }

        if (crash_times.size() >= 3) {
            loom::core::LogError(L"loom-shell crashed 3 times within 60s; aborting supervisor");
            break;
        }

        loom::core::LogWarn(L"loom-shell crashed; restarting in 1000ms");
        Sleep(1000);
    }

    UnregisterHotKey(nullptr, kPanicHotkeyId);
    if (job) {
        CloseHandle(job);
    }
    return 0;
}
