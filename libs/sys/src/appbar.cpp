#include "loom/sys/appbar.h"
#include "loom/sys/taskbar.h"
#include "loom/sys/tray_host.h"
#include "loom/core/log.h"

#include <shellapi.h>

namespace loom::sys {

AppBar::~AppBar() {
    Unregister();
}

bool AppBar::Register(HWND hwnd) {
    hwnd_ = hwnd;
    want_registered_ = true;
    const HWND explorer = FindExplorerTrayWindow();
    if (registered_ && explorer == explorer_tray_) return true;
    registered_ = false;
    TrayHost::ScopedYield yield;
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = hwnd_;
    abd.uCallbackMessage = kCallbackMessage;
    registered_ = SHAppBarMessage(ABM_NEW, &abd) != FALSE;
    if (registered_) {
        explorer_tray_ = explorer;
    } else {
        loom::core::LogWarn(L"ABM_NEW refused; the bar will overlap windows");
    }
    return registered_;
}

void AppBar::EnsureRegistered() {
    if (!want_registered_ || !hwnd_) return;
    const HWND explorer = FindExplorerTrayWindow();
    if (!registered_ || (explorer && explorer != explorer_tray_)) {
        Register(hwnd_);
    }
}

void AppBar::Unregister() {
    want_registered_ = false;
    explorer_tray_ = nullptr;
    if (!registered_) return;
    TrayHost::ScopedYield yield;
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = hwnd_;
    SHAppBarMessage(ABM_REMOVE, &abd);
    registered_ = false;
}

RECT AppBar::ReserveTop(const RECT& monitor_rect, int thickness_px) {
    EnsureRegistered();
    RECT wanted = monitor_rect;
    wanted.bottom = wanted.top + thickness_px;
    if (!registered_) return wanted;

    TrayHost::ScopedYield yield;
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = hwnd_;
    abd.uEdge = ABE_TOP;
    abd.rc = wanted;
    // Explorer may move the proposed rect (e.g. another app bar already sits there);
    // keep the edge it grants and restore our thickness from it.
    SHAppBarMessage(ABM_QUERYPOS, &abd);
    abd.rc.bottom = abd.rc.top + thickness_px;
    SHAppBarMessage(ABM_SETPOS, &abd);
    return abd.rc;
}

RECT AppBar::ReserveBottom(const RECT& area, int thickness_px) {
    EnsureRegistered();
    RECT wanted = area;
    wanted.top = wanted.bottom - thickness_px;
    if (!registered_) return wanted;

    TrayHost::ScopedYield yield;
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = hwnd_;
    abd.uEdge = ABE_BOTTOM;
    abd.rc = wanted;
    SHAppBarMessage(ABM_QUERYPOS, &abd);
    abd.rc.top = abd.rc.bottom - thickness_px;
    SHAppBarMessage(ABM_SETPOS, &abd);
    return abd.rc;
}

UINT AppBar::TaskbarEdge(bool* auto_hide) {
    TrayHost::ScopedYield yield;
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    if (auto_hide) *auto_hide = (SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) != 0;
    if (!SHAppBarMessage(ABM_GETTASKBARPOS, &abd)) return ABE_BOTTOM;
    return abd.uEdge;
}

void AppBar::OnWindowPosChanged() {
    if (!registered_) return;
    TrayHost::ScopedYield yield;
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = hwnd_;
    SHAppBarMessage(ABM_WINDOWPOSCHANGED, &abd);
}

} // namespace loom::sys
