#pragma once

#include "loom/m3e/tokens/palette.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace loom::shell {

/// Loom's own personalization, saved to %LOCALAPPDATA%\LoomDesktop\settings.json.
/// Every field has a default, so an old or partial file still loads.
/// Kinds of digits for the HyperOS clocks (settings `clockFont`).
inline constexpr int kClockFontCount = 9;

struct LoomSettings {
    // Style
    std::string ui_preset = "m3e";    // "m3e" (Material 3 Expressive) or "macos" (macOS / iOS glass)
    std::string layout = "classic";   // "classic" (bar top, dock bottom) or "flipped" (Windows Glass: bar bottom, dock top); restart
    bool setup_done = false;          // the welcome wizard ran (an existing settings file without the key counts as done)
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
    bool game_mode = false;           // reduce motion / pause decorative animations for gaming
    std::string window_fx = "android";  // window open/close/min/max effects: "android", "macos", "m3e", "hypr", "none"
    bool fx_open_close = true;        // animate windows opening and closing
    bool fx_minimize = true;          // animate minimize / restore from the dock
    bool fx_maximize = true;          // animate maximize / restore down
    std::wstring fx_exclude;          // comma-separated .exe names never animated (e.g. "brave.exe, game.exe")

    // Bar
    int bar_style = 0;                // 0 continuous (hug), 1 floating pill, 2 split islands (pills)
    int bar_transparency = 0;         // 0..80 (%)
    int bar_center_mode = 0;          // 0 quick actions (search/wallpapers/settings/desktop), 1 virtual desktops
    std::string bar_order = "left,media,workspaces,clock,right";
    std::string bar_hidden;           // comma-separated hidden module ids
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
    bool dock_magnify = false;        // macOS-style zoom under the pointer (opt-in)
    int dock_icon_shape = 0;          // 0 the apps' own, 1 circle, 2 squircle, 3 rounded square
    std::string sticker;              // right sidebar sticker: gallery id, "custom" or "" (none)
    std::string notify_sound = "windows";  // Windows' notification sound: "windows", a Loom tone id or "custom"
    std::wstring notify_sound_custom;      // the WAV chosen for "custom"
    std::wstring notify_sound_original;    // Windows' own sound, saved before Loom first changed it
    bool notify_sound_saved = false;
    std::string dock_icon = "apps";   // start button look (start_icons.h)

    // Desktop widgets / media
    bool lyrics = false;              // synced lyrics from lrclib.net (sends the song's title and artist)
    bool clock_depth = true;          // depth effect: desktop clocks behind the wallpaper's scene (HyperOS)
    int depth_cover = 30;             // how much of a clock the scene may hide, percent (0..80)
    bool clock_parallax = true;       // depth clocks drift against the pointer (HyperOS 3D wallpapers)
    int clock_tone = 0;               // HyperOS clocks' colors: 0 two tones, 1 white, 2 accent
    int clock_font = 0;               // HyperOS clocks' digits, 0..kClockFontCount-1 (see ClockFace in widget_draw.cpp)
    int widget_shadow = 2;            // 0 none, 1 soft, 2 medium, 3 deep
    bool widget_grid = true;          // snap-to-grid + visible alignment grid while editing widgets
    std::string left_tabs = "ai,images,notes,calc,clips,timer";  // Left sidebar tool order (comma-separated ids)

    // System
    bool hide_taskbar = true;         // applies at the next start
    bool launcher_hotkey = true;      // Alt+Space
    bool replace_start = true;        // Win / Ctrl+Esc / Win+Q / Win+S open Loom instead of Windows
    bool win_shell_keys = true;       // Win+A/N, Win+W, Win+C open Loom's panels (with replace_start)
    bool replace_alt_tab = true;      // Alt+Tab opens Loom's live DWM window switcher
    bool corner_pill = true;          // Bottom-right floating Show Desktop + Keyboard Language pill
    bool notifications_enabled = true;// Pixel / M3E & macOS Glass floating notification toasts
    int notifications_pos = 1;        // 0 Top-Right, 1 Top-Center (Pixel Heads-Up), 2 Bottom-Right

    // Updates (GitHub releases, verified with SHA-256)
    bool update_auto = true;          // check every few hours and download new versions in the background
    bool update_auto_install = true;  // install a downloaded update at Loom's next start or while the PC is idle
    bool update_beta = false;         // also offer pre-releases
    std::wstring update_skip;         // a version the user chose to skip

    /// The Christmas look is on (hats on the logos, lights).
    [[nodiscard]] bool Christmas() const;
    [[nodiscard]] bool IsMacOs() const noexcept { return ui_preset == "macos"; }
    [[nodiscard]] double ContrastLevel() const noexcept { return contrast == 2 ? 1.0 : contrast == 1 ? 0.5 : 0.0; }
};

LoomSettings ParseSettings(std::string_view text);
std::string SerializeSettings(const LoomSettings& s);
LoomSettings LoadSettings();
void SaveSettings(const LoomSettings& s);

} // namespace loom::shell
