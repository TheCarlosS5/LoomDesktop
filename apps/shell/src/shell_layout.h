#pragma once
// Layout shared between the dock and the side panels.

#include <windows.h>

namespace loom::shell {

/// "Windows Glass" layout: Loom's bar (with the music) at the bottom of the screen and the dock at
/// the top. Read once at start from the settings (`layout`), before any window is created.
inline bool g_flipped = false;

/// While the dock is pinned: the band it reserves at the bottom of the screen (full width)
/// and the part of it the dock really covers (screen px). Empty when it is not pinned.
inline RECT g_dock_reserve{};
inline RECT g_dock_bar{};

/// The area a side panel covering screen columns [left, right) may use: the work area,
/// stretched down over the dock's reserved band when the dock is not under the panel.
inline RECT SidePanelArea(int left, int right) {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    RECT area = mi.rcWork;
    if (!IsRectEmpty(&g_dock_reserve) && g_dock_reserve.top >= area.bottom - 2 && g_dock_reserve.top <= area.bottom + 2 &&
        (right <= g_dock_bar.left || left >= g_dock_bar.right)) {
        area.bottom = g_dock_reserve.bottom;
    }
    return area;
}

} // namespace loom::shell
