#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <thread>

namespace loom::sys {

/// Keeps Windows' Start menu closed while Loom runs, so Loom's own Start takes its place.
///
/// The hook holds both Win edges until a shortcut is known. Bare taps and Ctrl+Esc
/// use registered hotkeys to grant foreground rights. Only real shortcuts are
/// replayed to Windows. No registry changes survive stopping the shell.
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

    static constexpr UINT kRecoverVk = 0x9C;  // foreground grant for recovery, never a toggle
    /// 0x9D: Win+A (quick settings) or Win+N (notification center) -> Loom's right panel.
    static constexpr UINT kPanelTriggerVk = 0x9D;
    /// 0x9E: Win+W (Widgets) -> Loom's top dashboard (weather, calendar, music).
    static constexpr UINT kWidgetsTriggerVk = 0x9E;
    /// 0x9F: Win+C (Copilot) -> Loom's left panel (AI chat).
    static constexpr UINT kAiTriggerVk = 0x9F;
    /// 0x3A and 0x3B (undefined by Windows; 0xA0+ are the left/right modifiers): Win+R (Run) ->
    /// Loom's search in command mode, and Win+X (Quick Link menu) -> Loom's own menu.
    static constexpr UINT kRunTriggerVk = 0x3A;
    static constexpr UINT kQuickLinkTriggerVk = 0x3B;
    /// 0x3C (undefined): Win+V (clipboard history) -> Loom's clipboard history (left panel).
    static constexpr UINT kClipboardTriggerVk = 0x3C;

    /// Direct non-blocking messages posted to the Alt+Tab switcher window (ordered in one Win32 queue, tagged by session seq).
    static constexpr UINT kWmAltTabOpen = WM_APP + 60;    // wParam: session seq, lParam: 1 = reverse, 0 = forward
    static constexpr UINT kWmAltTabStep = WM_APP + 61;    // wParam: session seq, lParam: 1 = reverse, 0 = forward
    static constexpr UINT kWmAltTabCommit = WM_APP + 62;  // wParam: session seq — Alt released: activate selected window
    static constexpr UINT kWmAltTabCancel = WM_APP + 63;  // wParam: session seq — Esc pressed: dismiss without switching
    /// Passive notification to OSD when Caps/Num/Scroll Lock is toggled (avoids keyboard Raw Input conflict with WH_KEYBOARD_LL).
    static constexpr UINT kWmLockKey = WM_APP + 65;

    StartBlocker() = default;
    ~StartBlocker();
    StartBlocker(const StartBlocker&) = delete;
    StartBlocker& operator=(const StartBlocker&) = delete;

    bool Start();
    void Stop();
    void SetReplaceStart(bool on, bool ctrl_esc, bool search, bool language) noexcept;
    /// Win+A/N, Win+W, Win+C, Win+R and Win+X open Loom's panels instead of Windows' (only while
    /// Start is replaced).
    void SetShellKeys(bool panel, bool widgets, bool ai, bool run = false, bool quick_link = false, bool clipboard = false) noexcept;
    [[nodiscard]] bool ReplacesStart() const noexcept;
    void SetAltTabTarget(HWND hwnd) noexcept;
    void SetLockKeyTarget(HWND hwnd) noexcept;
    /// A delayed UI close must never reset a newer session on the keyboard thread.
    static void ResetAltTab(uint32_t seq) noexcept;
    [[nodiscard]] bool running() const noexcept { return thread_id_ != 0; }

    /// The hook let a Win+key combination through in the last 2 s (Win+S opens search on purpose).
    [[nodiscard]] bool RecentWinCombo() const noexcept;

    /// Re-arm the hook after an unexpected native overlay and request a separate focus grant.
    void RecoverStart();
    /// Detect a new user gesture while a foreground recovery is in flight.
    [[nodiscard]] static uint32_t TapSequence() noexcept;

private:
    friend struct AltTabHookTest;
    static bool HandleAltTab(WPARAM wp, const KBDLLHOOKSTRUCT& key);
    static LRESULT CALLBACK Proc(int code, WPARAM wp, LPARAM lp);
    void Run(HANDLE ready);
    void EmitLoop();

    std::thread thread_;
    std::thread emitter_;
    std::atomic<DWORD> thread_id_{0};
};

} // namespace loom::sys
