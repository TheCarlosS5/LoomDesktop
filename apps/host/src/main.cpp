#include "loom/core/crash.h"
#include "loom/core/json.h"
#include "loom/core/log.h"
#include "loom/sys/secrets.h"
#include "loom/sys/taskbar.h"
#include "loom/sys/updater.h"
#include "loom/sys/window_utils.h"

#include <windows.h>
#include <chrono>
#include <deque>
#include <filesystem>
#include <string>
#include <thread>

namespace {

namespace upd = loom::sys::update;

constexpr int kPanicHotkeyId = 1;
constexpr DWORD kWatchdogPeriodMs = 5000;
constexpr int kHungChecksBeforeRestart = 7;  // ~35 s without answering: restart the shell

std::wstring GetSiblingPath(const wchar_t* name) {
    return (std::filesystem::path(upd::ExeDirectory()) / name).wstring();
}

/// On Windows cold logon, explorer.exe may still be initializing its taskbar for a few seconds.
/// Waiting briefly avoids AppBar / TaskbarHider races on any PC.
void WaitForExplorerReady(DWORD max_wait_ms) {
    const ULONGLONG deadline = GetTickCount64() + max_wait_ms;
    while (GetTickCount64() < deadline) {
        if (loom::sys::FindExplorerTrayWindow() != nullptr) {
            Sleep(350);  // let Explorer finish initial AppBar / tray setup
            return;
        }
        Sleep(200);
    }
}

/// The shell's bar window, used by the watchdog to see whether its UI thread still answers.
HWND FindShellBar(DWORD pid) {
    HWND found = nullptr;
    HWND hwnd = nullptr;
    while ((hwnd = FindWindowExW(nullptr, hwnd, nullptr, L"LoomDesktop Bar")) != nullptr) {
        DWORD owner = 0;
        GetWindowThreadProcessId(hwnd, &owner);
        if (owner == pid) {
            found = hwnd;
            break;
        }
    }
    return found;
}

bool AutoUpdateEnabled() {
    const auto j = loom::core::Json::Parse(loom::core::ToUtf8(loom::sys::ReadTextFile(loom::sys::LoomDataPath(L"settings.json"))));
    return j["updateAuto"].boolean(true);
}

enum class ApplyOutcome { None, Exit, Failed };

/// Applies the verified pending update, if there is one newer than this build.
/// Exit: an installer or a new loom-host took over and this process must leave now.
ApplyOutcome ApplyPendingUpdate(HANDLE& single, const std::wstring& relaunch_args) {
    auto pending = upd::LoadPending();
    if (!pending) return ApplyOutcome::None;
    const upd::Version target = upd::ParseVersion(pending->version);
    if (upd::CompareVersions(target, upd::CurrentVersion()) <= 0) {
        // Already running that version (or newer): the update went through.
        loom::core::LogInfo(L"Update to " + pending->version + L" is installed");
        upd::SaveLastResult({pending->from, upd::CurrentVersionText(), true, L""});
        upd::ClearPending();
        upd::CleanupAfterUpdate(upd::ExeDirectory());
        return ApplyOutcome::None;
    }
    if (pending->attempts >= 3) {
        loom::core::LogError(L"Giving up on update " + pending->version + L" after 3 attempts");
        upd::SaveLastResult({upd::CurrentVersionText(), pending->version, false, L"the update could not be applied 3 times"});
        upd::ClearPending();
        return ApplyOutcome::Failed;
    }
    ++pending->attempts;
    upd::SavePending(*pending);

    std::wstring error;
    const std::wstring exe_dir = upd::ExeDirectory();
    loom::core::LogInfo(L"Applying update " + pending->version + L" (attempt " + std::to_wstring(pending->attempts) + L")");
    if (pending->kind == upd::InstallKind::Installer && upd::DetectInstallKind(exe_dir) == upd::InstallKind::Installer) {
        if (upd::LaunchInstaller(*pending, error)) {
            // The installer stops anything left of Loom, installs and starts loom-host again.
            if (single) CloseHandle(single);
            single = nullptr;
            return ApplyOutcome::Exit;
        }
    } else if (pending->kind == upd::InstallKind::Portable) {
        if (upd::ApplyPortable(*pending, exe_dir, error)) {
            // Start the new loom-host (this file is now loom-host.exe.old) and leave.
            if (single) CloseHandle(single);
            single = nullptr;
            const std::wstring host = GetSiblingPath(L"loom-host.exe");
            std::wstring cmd = L"\"" + host + L"\" --after-update" + relaunch_args;
            STARTUPINFOW si{sizeof(si)};
            PROCESS_INFORMATION pi{};
            if (CreateProcessW(host.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_BREAKAWAY_FROM_JOB, nullptr, nullptr, &si, &pi) ||
                CreateProcessW(host.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
                return ApplyOutcome::Exit;
            }
            error = L"could not start the updated loom-host";
            single = CreateMutexW(nullptr, TRUE, L"Local\\LoomDesktop.Host");
        }
    } else {
        error = L"the download does not match how Loom is installed";
        upd::ClearPending();
    }
    loom::core::LogError(L"Update failed: " + error);
    upd::SaveLastResult({upd::CurrentVersionText(), pending->version, false, error});
    return ApplyOutcome::Failed;
}

/// Last resort when the shell keeps crashing: a newer release may already fix it.
bool RescueUpdate() {
    if (!AutoUpdateEnabled()) return false;
    const auto kind = upd::DetectInstallKind(upd::ExeDirectory());
    const auto check = upd::CheckForUpdate(false, kind);
    if (!check.ok || !check.newer) return false;
    loom::core::LogWarn(L"Shell crash loop: downloading update " + check.release.version);
    const auto download = upd::DownloadRelease(check.release, nullptr);
    if (!download.ok) {
        loom::core::LogError(L"Rescue download failed: " + download.error);
        return false;
    }
    upd::Pending pending;
    pending.version = check.release.version;
    pending.kind = kind;
    pending.file = download.path;
    pending.sha256 = check.release.sha256;
    return upd::SavePending(pending);
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmdline, int) {
    HANDLE single = CreateMutexW(nullptr, TRUE, L"Local\\LoomDesktop.Host");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // A host that just handed over to its updated copy may still be closing: wait for it.
        const std::wstring args = cmdline ? cmdline : L"";
        bool owned = false;
        if (single && args.find(L"--after-update") != std::wstring::npos) {
            const DWORD w = WaitForSingleObject(single, 10000);
            owned = (w == WAIT_OBJECT_0 || w == WAIT_ABANDONED);
        }
        if (!owned) {
            if (single) CloseHandle(single);
            return 0;
        }
    }

    // Elevated priority keeps M3E spring motion and OSD notifications responsive under load
    // while keeping 0.0% idle CPU.
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);

    loom::core::InitLogger(L"loom-host");
    loom::core::InstallCrashHandler(L"loom-host");
    loom::core::LogInfo(std::wstring(L"loom-host ") + upd::CurrentVersionText() + L" starting (high priority)");

    const std::wstring raw_args = cmdline ? cmdline : L"";
    const bool is_startup = raw_args.find(L"--startup") != std::wstring::npos;

    // Args a relaunched host keeps (one-shot UI flags are not repeated).
    std::wstring keep_args;
    if (raw_args.find(L"--keep-taskbar") != std::wstring::npos) keep_args += L" --keep-taskbar";

    // A verified update waiting from the last session (or an update that just finished).
    if (ApplyPendingUpdate(single, keep_args) == ApplyOutcome::Exit) return 0;
    // Leftover downloads and *.old files: right after an update the installer that started this
    // host is still running (its .exe is locked), so tidy up a little later, off the main thread.
    std::thread([] {
        Sleep(15000);  // the installer is gone by then; the shell's first check (and download) starts at 40 s
        if (!upd::LoadPending()) upd::CleanupAfterUpdate(upd::ExeDirectory());
    }).detach();

    if (is_startup) {
        loom::core::LogInfo(L"Startup mode: waiting for Explorer shell");
        WaitForExplorerReady(15000);
    }

    // Forward supported shell flags (drop host-only --startup).
    std::wstring forward_args = keep_args;
    if (raw_args.find(L"--open-settings") != std::wstring::npos) forward_args += L" --open-settings";
    if (raw_args.find(L"--customize") != std::wstring::npos) forward_args += L" --customize";

    // Job Object guarantees loom-shell.exe never outlives loom-host.exe. Silent breakaway keeps
    // everything the shell starts (apps opened from the dock, Start or search; the updater's
    // installer) out of the job, so closing or updating Loom never closes the user's apps.
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
        jeli.BasicLimitInformation.LimitFlags =
            JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_BREAKAWAY_OK | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
    }

    // Global panic hotkey: Ctrl+Alt+Shift+R
    RegisterHotKey(nullptr, kPanicHotkeyId, MOD_CONTROL | MOD_ALT | MOD_SHIFT, 'R');

    const std::wstring shell_exe = GetSiblingPath(L"loom-shell.exe");
    std::deque<std::chrono::steady_clock::time_point> crash_times;
    bool rescue_tried = false;
    bool exit_for_update = false;

    while (true) {
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};

        std::wstring cmd = L"\"" + shell_exe + L"\"" + forward_args;
        // Forward one-shot UI flags only on the first launch.
        forward_args = keep_args;

        if (!CreateProcessW(
                shell_exe.c_str(),
                cmd.data(),
                nullptr, nullptr, FALSE,
                CREATE_BREAKAWAY_FROM_JOB | HIGH_PRIORITY_CLASS,
                nullptr, nullptr, &si, &pi)) {
            if (!CreateProcessW(
                    shell_exe.c_str(),
                    cmd.data(),
                    nullptr, nullptr, FALSE,
                    HIGH_PRIORITY_CLASS,
                    nullptr, nullptr, &si, &pi)) {
                loom::core::LogError(L"Failed to launch loom-shell.exe");
                break;
            }
        }

        if (job) {
            AssignProcessToJobObject(job, pi.hProcess);
        }

        bool panic_triggered = false;
        bool hang_killed = false;
        int hung_checks = 0;
        while (true) {
            DWORD wait = MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, kWatchdogPeriodMs, QS_ALLINPUT);
            if (wait == WAIT_OBJECT_0) {
                break;
            }
            if (wait == WAIT_TIMEOUT) {
                // Watchdog: a shell whose UI thread stopped answering would leave a frozen bar and
                // Windows' "not responding" ghost. Restart it instead (counted like a crash).
                HWND bar = FindShellBar(pi.dwProcessId);
                DWORD_PTR ignored = 0;
                if (bar && !SendMessageTimeoutW(bar, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 3000, &ignored)) {
                    if (GetLastError() == ERROR_TIMEOUT || IsHungAppWindow(bar)) ++hung_checks;
                } else {
                    hung_checks = 0;
                }
                if (hung_checks >= kHungChecksBeforeRestart) {
                    loom::core::LogError(L"loom-shell stopped responding for ~35 s; restarting it");
                    TerminateProcess(pi.hProcess, 0xDEAD0001);
                    hang_killed = true;
                    hung_checks = 0;
                }
                continue;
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
        // ...and the windows it had hidden for a window effect, if it died mid-animation.
        loom::sys::RestoreFxGuard();
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);

        if (exit_code == static_cast<DWORD>(upd::kApplyExitCode) && !panic_triggered) {
            loom::core::LogInfo(L"loom-shell asked to apply the downloaded update");
            if (ApplyPendingUpdate(single, keep_args) == ApplyOutcome::Exit) {
                exit_for_update = true;
                break;
            }
            Sleep(300);
            continue;  // update failed: the shell comes back and tells the user why
        }

        if (exit_code == static_cast<DWORD>(upd::kRestartExitCode) && !panic_triggered) {
            loom::core::LogInfo(L"loom-shell asked for a restart (new interface scale)");
            forward_args = keep_args + L" --open-settings";
            continue;
        }

        if (panic_triggered || (exit_code == 0 && !hang_killed)) {
            loom::core::LogInfo(L"loom-shell exited cleanly");
            break;
        }

        const auto now = std::chrono::steady_clock::now();
        crash_times.push_back(now);
        while (!crash_times.empty() && (now - crash_times.front()) > std::chrono::seconds(60)) {
            crash_times.pop_front();
        }

        if (crash_times.size() >= 3) {
            if (!rescue_tried) {
                rescue_tried = true;
                loom::core::LogError(L"loom-shell crashed 3 times within 60s; looking for a fixed release");
                if (RescueUpdate() && ApplyPendingUpdate(single, keep_args) == ApplyOutcome::Exit) {
                    exit_for_update = true;
                    break;
                }
            }
            loom::core::LogError(L"loom-shell crashed 3 times within 60s; aborting supervisor");
            break;
        }

        loom::core::LogWarn(L"loom-shell crashed; restarting in 1000ms");
        Sleep(1000);
    }

    UnregisterHotKey(nullptr, kPanicHotkeyId);
    if (job) CloseHandle(job);
    if (single) CloseHandle(single);
    if (exit_for_update) loom::core::LogInfo(L"loom-host handed over to the update");
    return 0;
}
