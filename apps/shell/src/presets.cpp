#include "presets.h"

namespace loom::shell {

void ApplyLookPreset(LoomSettings& s, LookPreset preset) {
    switch (preset) {
        case LookPreset::M3E:
            s.ui_preset = "m3e";
            s.layout = "classic";
            s.bar_style = 0;
            s.bar_transparency = 0;
            s.dock_enabled = true;
            s.dock_magnify = false;
            s.dock_icon = "apps";
            s.utility_buttons = true;
            s.corner_pill = true;
            if (s.window_fx == "macos" || s.window_fx == "genie") s.window_fx = "android";
            break;
        case LookPreset::MacOs:
            s.ui_preset = "macos";
            s.layout = "classic";
            s.bar_style = 0;
            s.bar_transparency = 38;
            s.dock_enabled = true;
            s.dock_magnify = true;
            s.dock_monochrome = false;
            s.dock_icon = "apple";
            s.utility_buttons = true;
            s.corner_pill = true;
            s.window_fx = "macos";
            break;
        case LookPreset::WindowsGlass:
            // Glass surfaces come from the macOS look; the layout is Windows' turned over: apps on
            // top, the bar (music, clock, tray) at the bottom where the taskbar was.
            s.ui_preset = "macos";
            s.layout = "flipped";
            s.bar_style = 2;
            s.bar_transparency = 50;
            s.dock_enabled = true;
            s.dock_magnify = false;
            s.dock_monochrome = false;
            s.dock_icon = "windows";
            s.dock_start_left = true;
            s.utility_buttons = true;
            s.corner_pill = true;
            s.notifications_pos = 0;
            s.window_fx = "m3e";
            break;
        case LookPreset::Minimal:
            s.ui_preset = "m3e";
            s.layout = "classic";
            s.bar_style = 1;
            s.bar_transparency = 30;
            s.dock_enabled = false;
            s.dock_magnify = false;
            s.dock_icon = "apps";
            s.utility_buttons = false;
            s.corner_pill = false;
            s.window_fx = "m3e";
            break;
    }
}

LookPreset DetectLookPreset(const LoomSettings& s) {
    if (s.layout == "flipped") return LookPreset::WindowsGlass;
    if (s.IsMacOs()) return LookPreset::MacOs;
    if (!s.dock_enabled && s.bar_style == 1) return LookPreset::Minimal;
    return LookPreset::M3E;
}

} // namespace loom::shell
