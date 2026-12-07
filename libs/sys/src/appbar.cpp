#include "loom/sys/appbar.h"
#include "loom/core/log.h"

#include <shellapi.h>

namespace loom::sys {

AppBar::~AppBar() {
    Unregister();
}

bool AppBar::Register(HWND hwnd) {
    if (registered_) return true;
    hwnd_ = hwnd;
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = hwnd_;
    abd.uCallbackMessage = kCallbackMessage;
    registered_ = SHAppBarMessage(ABM_NEW, &abd) != FALSE;
    if (!registered_) loom::core::LogWarn(L"ABM_NEW refused; the bar will overlap windows");
    return registered_;
}

void AppBar::Unregister() {
    if (!registered_) return;
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = hwnd_;
    SHAppBarMessage(ABM_REMOVE, &abd);
    registered_ = false;
}

RECT AppBar::ReserveTop(const RECT& monitor_rect, int thickness_px) {
    RECT wanted = monitor_rect;
    wanted.bottom = wanted.top + thickness_px;
    if (!registered_) return wanted;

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
    RECT wanted = area;
    wanted.top = wanted.bottom - thickness_px;
    if (!registered_) return wanted;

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
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    if (auto_hide) *auto_hide = (SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) != 0;
    if (!SHAppBarMessage(ABM_GETTASKBARPOS, &abd)) return ABE_BOTTOM;
    return abd.uEdge;
}

void AppBar::OnWindowPosChanged() {
    if (!registered_) return;
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = hwnd_;
    SHAppBarMessage(ABM_WINDOWPOSCHANGED, &abd);
}

} // namespace loom::sys
