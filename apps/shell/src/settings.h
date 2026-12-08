#pragma once

#include "loom/m3e/tokens/palette.h"

#include <cstdint>
#include <string>

namespace loom::shell {

/// Loom's own personalization, saved to %LOCALAPPDATA%\LoomDesktop\settings.json.
/// Every field has a default, so an old or partial file still loads.
struct LoomSettings {
    // Style
    bool dark = true;
    bool wallpaper_color = true;      // seed from the wallpaper; otherwise `accent`
    uint32_t accent = 0xFF6750A4;
    m3e::SchemeVariant variant = m3e::SchemeVariant::TonalSpot;
    int contrast = 0;                 // 0 standard, 1 medium, 2 high
    std::string ui_font = "Google Sans Flex";  // crDroid-style UI font family
    std::wstring wallpaper_dir;                // user folder for the wallpaper carousel
    int ui_scale = 100;               // Loom's size on top of Windows' scaling, % (applies on restart)
    int left_panel = 100;             // side panels' width, % of ii's 460 DIP
    int right_panel = 100;
    std::string season = "none";      // "auto" (Christmas in December), "christmas" or "none"
    bool snow = false;                // snow falling onto the windows

    // Bar
    bool clock_24h = true;
    bool screen_corners = true;
    bool utility_buttons = true;
    bool tray_enabled = true;         // Loom's own notification area in the bar
    bool tray_monochrome = true;      // ii: tray.monochromeIcons
    bool edge_sliders = true;         // Caelestia: volume/mic/brightness from the middle of the side edges

    // Dock
    bool dock_enabled = true;
    bool dock_monochrome = true;
    bool dock_pinned = false;
    bool dock_start_left = true;      // Start button first, as Windows' taskbar
    int dock_size = 100;              // %, 70..150
    bool dock_magnify = true;         // macOS-style zoom under the pointer
    std::string sticker;              // right sidebar sticker: gallery id, "custom" or "" (none)
    std::string notify_sound = "windows";  // Windows' notification sound: "windows", a Loom tone id or "custom"
    std::wstring notify_sound_custom;      // the WAV chosen for "custom"
    std::wstring notify_sound_original;    // Windows' own sound, saved before Loom first changed it
    bool notify_sound_saved = false;
    std::string dock_icon = "apps";   // start button look (start_icons.h)

    // Desktop widgets / media
    bool lyrics = false;              // synced lyrics from lrclib.net (sends the song's title and artist)

    // System
    bool hide_taskbar = true;         // applies at the next start
    bool launcher_hotkey = true;      // Alt+Space
    bool replace_start = true;        // Win / Ctrl+Esc open Loom's Start instead of Windows'

    /// The Christmas look is on (hats on the logos, lights).
    [[nodiscard]] bool Christmas() const;
    [[nodiscard]] double ContrastLevel() const noexcept { return contrast == 2 ? 1.0 : contrast == 1 ? 0.5 : 0.0; }
};

LoomSettings LoadSettings();
void SaveSettings(const LoomSettings& s);

} // namespace loom::shell
