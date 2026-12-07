#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace loom::sys {

struct MonitorInfo {
    HMONITOR handle = nullptr;
    RECT bounds{};
    RECT work_area{};
    UINT dpi = 96;
    bool is_primary = false;
    std::wstring device_name;

    [[nodiscard]] float ScaleFactor() const noexcept {
        return static_cast<float>(dpi) / 96.0f;
    }
};

/// Enumerates all active monitors with bounds, work area, and Per-Monitor DPI.
std::vector<MonitorInfo> EnumerateMonitors();

/// Returns the primary monitor, or a fallback 1920x1080@96dpi struct if enumeration fails.
MonitorInfo GetPrimaryMonitor();

} // namespace loom::sys
