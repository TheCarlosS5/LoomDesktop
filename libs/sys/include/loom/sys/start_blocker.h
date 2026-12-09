#pragma once

#include <windows.h>

#include <atomic>
#include <thread>

namespace loom::sys {

/// Keeps Windows' Start menu closed while Loom runs, so Loom's own Start takes its place.
///
/// A low-level keyboard hook on its own thread (never blocked by rendering) watches the Win
/// key. A lone Win press-and-release is turned into Win+0x97, and Ctrl+Esc into Ctrl+0x97:
/// Windows sees a key combination, so Start stays closed, and Loom receives its registered
/// Win+0x97 / Ctrl+0x97 hotkeys, which carry the right to take the foreground. Every Win+key
/// combination (Win+E, Win+D, Win+S...) passes untouched. The hook dies with the process,
/// so Start comes back as soon as Loom exits or crashes.
///
/// Windows hides keys typed into elevated (admin) windows from a non-elevated hook; for that
/// case `Trigger()` lets Loom replace a Windows Start that opened anyway.
class StartBlocker {
public:
    /// 0x97: unassigned by Windows (F21-F24 are reserved with Win; 0xE8 is AutoHotkey's mask key).
    static constexpr UINT kTriggerVk = 0x97;
    /// 0x98: unassigned by Windows — fired when Alt+F4 is pressed while the Windows Desktop is focused.
    static constexpr UINT kPowerTriggerVk = 0x98;
    /// 0x99: unassigned by Windows — fired when Win+Q or Win+S is pressed (opens Loom Search instead of Windows Search).
    static constexpr UINT kSearchTriggerVk = 0x99;
    /// 0x9A: unassigned by Windows — fired on Alt+Tab commit to grant WM_HOTKEY foreground rights to AltTabSwitcher.
    static constexpr UINT kAltTabTriggerVk = 0x9A;
    /// 0x9B: unassigned by Windows — fired when Win+Space is pressed (cycles keyboard layout via Loom instead of Windows flyout).
    static constexpr UINT kLangTriggerVk = 0x9B;

    /// Direct non-blocking messages posted to the Alt+Tab switcher window (ordered in one Win32 queue, tagged by session seq).
    static constexpr UINT kWmAltTabOpen = WM_APP + 60;    // wParam: session seq, lParam: 1 = reverse, 0 = forward
    static constexpr UINT kWmAltTabStep = WM_APP + 61;    // wParam: session seq, lParam: 1 = reverse, 0 = forward
    static constexpr UINT kWmAltTabCommit = WM_APP + 62;  // wParam: session seq — Alt released: activate selected window
    static constexpr UINT kWmAltTabCancel = WM_APP + 63;  // wParam: session seq — Esc pressed: dismiss without switching

    StartBlocker() = default;
    ~StartBlocker();
    StartBlocker(const StartBlocker&) = delete;
    StartBlocker& operator=(const StartBlocker&) = delete;

    bool Start();
    void Stop();
    void SetReplaceStart(bool on) noexcept;
    void SetAltTabTarget(HWND hwnd) noexcept;
    /// Resets active Alt+Tab hook state when AltTabSwitcher closes/loses focus on the UI thread.
    static void ResetAltTab() noexcept;
    [[nodiscard]] bool running() const noexcept { return thread_id_ != 0; }

    /// The hook let a Win+key combination through in the last 2 s (Win+S opens search on purpose).
    [[nodiscard]] bool RecentWinCombo() const noexcept;

    /// Injects Win+0x97: opens Loom's Start through its hotkey (with foreground rights).
    static void Trigger();
    /// Closes an accidental Windows Start overlay without reopening Loom's Start.
    static void DismissWindowsStart();

private:
    static LRESULT CALLBACK Proc(int code, WPARAM wp, LPARAM lp);
    void Run(HANDLE ready);
    void EmitLoop();

    std::thread thread_;
    std::thread emitter_;
    std::atomic<DWORD> thread_id_{0};
};

} // namespace loom::sys
