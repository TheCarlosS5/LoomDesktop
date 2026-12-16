#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

namespace loom::shell {

/// Loom's shortcuts (ids for RegisterHotKey and the settings panel's list).
enum HotkeyId : int {
    kHotkeyLauncher = 1,   // Alt+Space
    kHotkeyLeftSidebar,    // Win+Alt+A (ii: Super+A)
    kHotkeyRightSidebar,   // Win+Alt+N (ii: Super+N)
    kHotkeySettings,       // Win+Alt+I (like Win+I for Windows' settings)
    kHotkeyWallpapers,     // Ctrl+Win+Shift+W (wallpaper carousel)
    kHotkeyDarkMode,       // Ctrl+Win+Shift+D (ii's shortcut)
    kHotkeyStartWin,       // 0x97: a lone Win press, turned into this by sys::StartBlocker
    kHotkeyStartRecovery,  // focus already requested by the native overlay watcher
    kHotkeyStartCtrlEsc,   // Ctrl+0x97: Ctrl+Esc, likewise
    kHotkeyPowerOverlay,   // 0x98: Desktop Alt+F4 (released Alt race fallback)
    kHotkeyPowerOverlayAlt,// Alt+0x98: Desktop Alt+F4 while Alt is held
    kHotkeySearchWin,      // 0x99: Win+Q / Win+S turned into Loom Search/Spotlight by StartBlocker
    kHotkeyAltTab,         // 0x9A: Alt+Tab (released Alt race fallback)
    kHotkeyAltTabAlt,      // Alt+0x9A: Alt+Tab while Alt is held
    kHotkeyAltTabShift,    // Shift+0x9A: Alt+Shift+Tab (released Alt race fallback)
    kHotkeyAltTabAltShift, // Alt+Shift+0x9A: Alt+Shift+Tab while Alt is held
    kHotkeyLangWin,        // 0x9B: Win+Space keyboard layout switcher (Loom OSD instead of Windows flyout)
    kHotkeyPanelWin,       // 0x9D: Win+A / Win+N -> Loom's right panel (quick settings, notifications)
    kHotkeyWidgetsWin,     // 0x9E: Win+W -> Loom's top dashboard
    kHotkeyAiWin,          // 0x9F: Win+C -> Loom's left panel (AI)
    kHotkeyRunWin,         // 0x3A: Win+R -> Loom's search in command mode ("$")
    kHotkeyQuickLinkWin,   // 0x3B: Win+X -> Loom's Quick Link menu
    kHotkeyClipboardWin,   // 0x3C: Win+V -> Loom's clipboard history (paste mode)
};

/// Loom's global shortcuts. Registered with RegisterHotKey, so they work over any app, and
/// released while a full-screen app or game (exclusive or borderless) is in front, so those
/// keys reach it. Windows keeps its own Win+letter shortcuts: Loom's use Win+Alt instead of
/// ii's Super. UI thread only.
class Hotkeys {
public:
    struct Binding {
        int id = 0;
        UINT mods = 0;
        UINT vk = 0;
        std::wstring keys;    // shown to the user, e.g. "Win+Alt+A"
        std::wstring action;  // what it does
        std::function<void()> run;
        bool enabled = true;     // user setting
        bool always = false;     // stays registered over full-screen apps (Start's replacement)
        bool registered = false;
        bool taken = false;      // another app owns the combination
    };

    Hotkeys() = default;
    ~Hotkeys();
    Hotkeys(const Hotkeys&) = delete;
    Hotkeys& operator=(const Hotkeys&) = delete;

    bool Init();
    void Add(int id, UINT mods, UINT vk, std::wstring keys, std::wstring action, std::function<void()> run, bool enabled = true,
             bool always = false);
    void SetEnabled(int id, bool enabled);
    /// A full-screen app is in front: release every shortcut until it leaves.
    void SetSuspended(bool suspended);
    /// Unregisters everything and drops the actions (before the objects they use go away).
    void Clear();

    [[nodiscard]] bool Taken(int id) const;
    [[nodiscard]] bool Registered(int id) const;
    [[nodiscard]] bool suspended() const noexcept { return suspended_; }
    [[nodiscard]] const std::vector<Binding>& bindings() const noexcept { return bindings_; }

private:
    void Apply(Binding& b);
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    HWND hwnd_ = nullptr;
    bool suspended_ = false;
    std::vector<Binding> bindings_;
};

} // namespace loom::shell
