#include "loom/sys/display.h"

#include <shellscalingapi.h>

namespace loom::sys {
namespace {

BOOL CALLBACK MonitorEnumProc(HMONITOR hmon, HDC, LPRECT, LPARAM lparam) {
    auto* out = reinterpret_cast<std::vector<MonitorInfo>*>(lparam);

    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hmon, &mi)) {
        return TRUE;
    }

    UINT dpi_x = 96;
    UINT dpi_y = 96;
    if (FAILED(GetDpiForMonitor(hmon, MDT_EFFECTIVE_DPI, &dpi_x, &dpi_y))) {
        dpi_x = 96;
    }

    MonitorInfo info;
    info.handle = hmon;
    info.bounds = mi.rcMonitor;
    info.work_area = mi.rcWork;
    info.dpi = dpi_x;
    info.is_primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    info.device_name = mi.szDevice;
    out->push_back(std::move(info));
    return TRUE;
}

} // namespace

std::vector<MonitorInfo> EnumerateMonitors() {
    std::vector<MonitorInfo> monitors;
    EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, reinterpret_cast<LPARAM>(&monitors));
    return monitors;
}

MonitorInfo GetPrimaryMonitor() {
    auto monitors = EnumerateMonitors();
    for (const auto& m : monitors) {
        if (m.is_primary) {
            return m;
        }
    }
    if (!monitors.empty()) {
        return monitors.front();
    }
    MonitorInfo fallback;
    fallback.bounds = { 0, 0, 1920, 1080 };
    fallback.work_area = { 0, 0, 1920, 1040 };
    fallback.dpi = 96;
    fallback.is_primary = true;
    return fallback;
}

} // namespace loom::sys
