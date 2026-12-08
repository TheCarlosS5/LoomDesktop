#pragma once

#include <windows.h>

namespace loom::sys {

/// The documented way to reserve a screen edge (SHAppBarMessage): maximized windows
/// stop below the bar and Explorer's own taskbar is left untouched. If the shell dies
/// without unregistering, Explorer drops the reservation once the HWND is gone.
class AppBar {
public:
    /// Sent to the bar window with an ABN_* code in wParam.
    static constexpr UINT kCallbackMessage = WM_APP + 20;

    ~AppBar();

    bool Register(HWND hwnd);
    void Unregister();
    [[nodiscard]] bool IsRegistered() const noexcept { return registered_; }

    /// Reserves `thickness_px` along the top of `monitor_rect`; returns the granted rect.
    RECT ReserveTop(const RECT& monitor_rect, int thickness_px);

    /// Reserves `thickness_px` along the bottom of `area` (stacking above the taskbar if it
    /// is there); returns the granted rect.
    RECT ReserveBottom(const RECT& area, int thickness_px);

    /// Must be forwarded from WM_WINDOWPOSCHANGED.
    void OnWindowPosChanged();

    /// Edge (ABE_*) of Explorer's taskbar and whether it auto-hides.
    static UINT TaskbarEdge(bool* auto_hide = nullptr);

private:
    void EnsureRegistered();

    HWND hwnd_ = nullptr;
    HWND explorer_tray_ = nullptr;
    bool registered_ = false;
    bool want_registered_ = false;
};

} // namespace loom::sys
