#pragma once

#include "loom/sys/window_tracker.h"

#include <windows.h>

#include <vector>

namespace loom::sys {

/// Hides Explorer's primary taskbar while Loom runs (secondary monitors keep theirs, auto-hidden).
///
/// The taskbar is switched to auto-hide (so its work-area reservation goes away) and its
/// windows are hidden; both are undone by Restore(). The original auto-hide setting is
/// written to %LOCALAPPDATA%\LoomDesktop\taskbar-restore first, so it survives a crash:
/// the crash handler, loom-host, the next start, or `loom-shell --restore-taskbar`
/// put it back.
///
/// It keeps watching while Loom runs: if Explorer is not up yet (login), hiding starts as
/// soon as its taskbar appears; if auto-hide is switched off again (Explorer re-applying its
/// saved state at login, or the user in Windows Settings), the taskbar would stay invisible
/// but keep reserving its strip, so the new value becomes the one to restore and auto-hide
/// is put back.
class TaskbarHider {
public:
    TaskbarHider() = default;
    TaskbarHider(const TaskbarHider&) = delete;
    TaskbarHider& operator=(const TaskbarHider&) = delete;
    ~TaskbarHider();

    /// Call on the UI thread (the WinEvent hook is delivered through its message loop).
    bool Hide();
    void Restore();
    [[nodiscard]] bool IsHiding() const noexcept { return hiding_; }

    /// Restores a state left behind by a run that did not exit cleanly. Safe from any
    /// process (loom-host) and from a crash handler; does nothing when nothing is pending.
    static void RestorePending();

private:
    static LRESULT CALLBACK HelperProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static void CALLBACK OnShow(HWINEVENTHOOK, DWORD, HWND hwnd, LONG id_object, LONG, DWORD, DWORD);
    bool TryStart();  // saves the restore state and hides, once Explorer's taskbar exists
    void Check();     // re-applies auto-hide / hidden windows if something undid them
    void Apply();
    void Hook();
    void Unhook();

    bool hiding_ = false;   // Loom wants the taskbar hidden
    bool started_ = false;  // ...and it is (Explorer was there and the state is saved)
    int watch_ticks_ = 0;
    HWND helper_ = nullptr;           // hidden top-level window: receives "TaskbarCreated"
    HWINEVENTHOOK show_hook_ = nullptr;
};

/// The apps pinned to Windows' taskbar, in taskbar order: read from the pinned shortcuts
/// in "User Pinned\TaskBar", ordered as the Taskband "Favorites" value lists them.
std::vector<PinnedApp> ReadTaskbarPins();

/// Explorer's own "Shell_TrayWnd" (Loom's tray host uses that class too: never this process's).
HWND FindExplorerTrayWindow();

} // namespace loom::sys
