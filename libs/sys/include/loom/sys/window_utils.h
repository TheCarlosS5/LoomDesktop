#pragma once

#include <windows.h>

#include <string>
#include <utility>
#include <vector>

namespace loom::sys {

/// A window the user would see in a taskbar: visible, unowned, titled, not a tool window,
/// not Loom's own. Windows cloaked by the shell (on another virtual desktop) count;
/// anything cloaked otherwise (suspended UWP frames) does not.
/// Alt+Tab also includes owned windows explicitly marked WS_EX_APPWINDOW.
bool IsAppWindow(HWND hwnd, bool include_owned_apps = false);

std::wstring ClassNameOf(HWND hwnd);
/// Caption without sending WM_GETTEXT to another process (cannot hang).
std::wstring TitleOf(HWND hwnd);
/// For UWP frames (ApplicationFrameHost) the process that owns the app's CoreWindow.
DWORD RealPidOf(HWND hwnd);
std::wstring ImagePathOf(DWORD pid);
/// FileDescription from the version resource ("Firefox"), or empty.
std::wstring FileDescriptionOf(const std::wstring& path);

/// Identity used to group a window with its app and pins, as Windows' taskbar does:
/// the window's explicit AppUserModelID, else the packaged app's AUMID, else the exe path.
struct AppIdentity {
    std::wstring id;          // grouping key (AUMID, or lower-cased exe path)
    std::wstring launch;      // what ShellExecute opens to start a new instance
    std::wstring exe_path;
    bool packaged = false;
};
AppIdentity IdentityOf(HWND hwnd);

/// Brings a window to the front (restoring it if minimized). Works right after the user
/// clicked one of our windows, which is when Windows lets a process do this.
void ActivateWindow(HWND hwnd);
/// Minimizes a window, elevated apps' included (ShowWindow is refused for those).
void MinimizeWindow(HWND hwnd);
/// Asks the window to close, as the taskbar's "Close window" does.
void RequestClose(HWND hwnd);

/// Window effects hide other apps' windows for a few frames (layered alpha 0). If the shell
/// dies in between, those windows would stay invisible: the shell records what it changed
/// (fx-guard.txt) and loom-host / the next start undo it with RestoreFxGuard().
/// `cloaked`: windows and whether Loom added WS_EX_LAYERED; `min_animate`: Windows' own
/// minimize animation to restore, or -1 when Loom did not change it.
void SaveFxGuard(const std::vector<std::pair<HWND, bool>>& cloaked, int min_animate);
void RestoreFxGuard();

} // namespace loom::sys
