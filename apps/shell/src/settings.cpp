#include "settings.h"

#include "loom/core/json.h"
#include "loom/core/log.h"
#include "loom/sys/secrets.h"

#include <windows.h>

#include <algorithm>
#include <string>

namespace loom::shell {

using loom::core::Json;

namespace {

const wchar_t* kFile = L"settings.json";

void ReadBool(const Json& j, const char* key, bool& out) {
    const Json& v = j[key];
    out = v.boolean(out);
}

void ReadInt(const Json& j, const char* key, int& out, int lo, int hi) {
    const Json& v = j[key];
    if (v.type() == Json::Type::Number) out = static_cast<int>(std::clamp(v.num(), double(lo), double(hi)));
}

std::string Bool(bool v) { return v ? "true" : "false"; }

} // namespace

bool LoomSettings::Christmas() const {
    if (season == "christmas") return true;
    if (season != "auto") return false;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    return now.wMonth == 12 || (now.wMonth == 1 && now.wDay <= 6);
}

LoomSettings LoadSettings() {
    return ParseSettings(core::ToUtf8(sys::ReadTextFile(sys::LoomDataPath(kFile))));
}

LoomSettings ParseSettings(std::string_view text) {
    LoomSettings s;
    const Json j = Json::Parse(text);
    if (!j.IsObject()) return s;
    if (!j["uiPreset"].IsNull()) s.ui_preset = j["uiPreset"].str("m3e");
    if (!j["layout"].IsNull()) s.layout = j["layout"].str("classic") == "flipped" ? "flipped" : "classic";
    // Settings written before the wizard existed belong to someone who already set Loom up.
    s.setup_done = true;
    ReadBool(j, "setupDone", s.setup_done);
    ReadBool(j, "dark", s.dark);
    ReadBool(j, "wallpaperColor", s.wallpaper_color);
    const double accent = j["accent"].num(-1);
    if (accent >= 0 && accent <= UINT32_MAX) s.accent = 0xFF000000u | static_cast<uint32_t>(accent);
    const double variant = j["variant"].num(-1);
    if (variant >= 0 && variant <= static_cast<int>(m3e::SchemeVariant::Rainbow))
        s.variant = static_cast<m3e::SchemeVariant>(static_cast<int>(variant));
    ReadInt(j, "contrast", s.contrast, 0, 2);
    if (!j["uiFont"].IsNull()) s.ui_font = j["uiFont"].str("Google Sans Flex");
    if (!j["wallpaperDir"].IsNull()) s.wallpaper_dir = j["wallpaperDir"].wstr();
    ReadInt(j, "uiScale", s.ui_scale, 70, 175);
    ReadInt(j, "leftPanel", s.left_panel, 70, 150);
    ReadInt(j, "rightPanel", s.right_panel, 70, 150);
    ReadInt(j, "dockSize", s.dock_size, 60, 160);
    ReadBool(j, "dockMagnify", s.dock_magnify);
    ReadInt(j, "dockIconShape", s.dock_icon_shape, 0, 3);
    if (!j["season"].IsNull()) s.season = j["season"].str("none");
    ReadBool(j, "snow", s.snow);
    ReadBool(j, "gameMode", s.game_mode);
    if (!j["windowFx"].IsNull()) s.window_fx = j["windowFx"].str("genie");
    ReadInt(j, "barStyle", s.bar_style, 0, 2);
    ReadInt(j, "barTransparency", s.bar_transparency, 0, 80);
    ReadInt(j, "barCenterMode", s.bar_center_mode, 0, 1);
    if (!j["barOrder"].IsNull()) s.bar_order = j["barOrder"].str(s.bar_order);
    if (!j["barHidden"].IsNull()) s.bar_hidden = j["barHidden"].str();
    ReadBool(j, "clock24h", s.clock_24h);
    ReadBool(j, "screenCorners", s.screen_corners);
    ReadBool(j, "utilityButtons", s.utility_buttons);
    ReadBool(j, "trayEnabled", s.tray_enabled);
    ReadBool(j, "trayMonochrome", s.tray_monochrome);
    ReadBool(j, "edgeSliders", s.edge_sliders);
    ReadBool(j, "lyrics", s.lyrics);
    ReadInt(j, "widgetShadow", s.widget_shadow, 0, 3);
    ReadBool(j, "clockDepth", s.clock_depth);
    ReadInt(j, "depthCover", s.depth_cover, 0, 80);
    ReadInt(j, "clockTone", s.clock_tone, 0, 2);
    ReadBool(j, "clockParallax", s.clock_parallax);
    ReadInt(j, "clockFont", s.clock_font, 0, kClockFontCount - 1);
    ReadBool(j, "widgetGrid", s.widget_grid);
    if (!j["leftTabs"].IsNull()) s.left_tabs = j["leftTabs"].str(s.left_tabs);
    ReadBool(j, "dockEnabled", s.dock_enabled);
    ReadBool(j, "dockMonochrome", s.dock_monochrome);
    ReadBool(j, "dockPinned", s.dock_pinned);
    ReadBool(j, "dockStartLeft", s.dock_start_left);
    if (!j["sticker"].IsNull()) s.sticker = j["sticker"].str();
    if (!j["notifySound"].IsNull()) s.notify_sound = j["notifySound"].str("windows");
    s.notify_sound_custom = j["notifySoundCustom"].wstr();
    s.notify_sound_original = j["notifySoundOriginal"].wstr();
    ReadBool(j, "notifySoundSaved", s.notify_sound_saved);
    if (!j["dockIcon"].IsNull()) s.dock_icon = j["dockIcon"].str("apps");
    ReadBool(j, "hideTaskbar", s.hide_taskbar);
    ReadBool(j, "launcherHotkey", s.launcher_hotkey);
    ReadBool(j, "replaceStart", s.replace_start);
    ReadBool(j, "replaceAltTab", s.replace_alt_tab);
    ReadBool(j, "winShellKeys", s.win_shell_keys);
    ReadBool(j, "cornerPill", s.corner_pill);
    ReadBool(j, "notificationsEnabled", s.notifications_enabled);
    ReadInt(j, "notificationsPos", s.notifications_pos, 0, 2);
    ReadBool(j, "fxOpenClose", s.fx_open_close);
    ReadBool(j, "fxMinimize", s.fx_minimize);
    ReadBool(j, "fxMaximize", s.fx_maximize);
    if (!j["fxExclude"].IsNull()) s.fx_exclude = j["fxExclude"].wstr();
    ReadBool(j, "updateAuto", s.update_auto);
    ReadBool(j, "updateAutoInstall", s.update_auto_install);
    ReadBool(j, "updateBeta", s.update_beta);
    if (!j["updateSkip"].IsNull()) s.update_skip = j["updateSkip"].wstr();
    return s;
}

std::string SerializeSettings(const LoomSettings& s) {
    std::string out = "{\n";
    out += "  \"uiPreset\": " + core::JsonQuote(std::string_view(s.ui_preset)) + ",\n";
    out += "  \"layout\": " + core::JsonQuote(std::string_view(s.layout)) + ",\n";
    out += "  \"setupDone\": " + Bool(s.setup_done) + ",\n";
    out += "  \"dark\": " + Bool(s.dark) + ",\n";
    out += "  \"wallpaperColor\": " + Bool(s.wallpaper_color) + ",\n";
    out += "  \"accent\": " + std::to_string(s.accent & 0xFFFFFFu) + ",\n";
    out += "  \"variant\": " + std::to_string(static_cast<int>(s.variant)) + ",\n";
    out += "  \"contrast\": " + std::to_string(s.contrast) + ",\n";
    out += "  \"uiFont\": " + core::JsonQuote(std::string_view(s.ui_font)) + ",\n";
    out += "  \"wallpaperDir\": " + core::JsonQuote(std::wstring_view(s.wallpaper_dir)) + ",\n";
    out += "  \"uiScale\": " + std::to_string(s.ui_scale) + ",\n";
    out += "  \"leftPanel\": " + std::to_string(s.left_panel) + ",\n";
    out += "  \"rightPanel\": " + std::to_string(s.right_panel) + ",\n";
    out += "  \"dockSize\": " + std::to_string(s.dock_size) + ",\n";
    out += "  \"dockMagnify\": " + Bool(s.dock_magnify) + ",\n";
    out += "  \"dockIconShape\": " + std::to_string(s.dock_icon_shape) + ",\n";
    out += "  \"season\": " + core::JsonQuote(std::string_view(s.season)) + ",\n";
    out += "  \"snow\": " + Bool(s.snow) + ",\n";
    out += "  \"gameMode\": " + Bool(s.game_mode) + ",\n";
    out += "  \"windowFx\": " + core::JsonQuote(std::string_view(s.window_fx)) + ",\n";
    out += "  \"barStyle\": " + std::to_string(s.bar_style) + ",\n";
    out += "  \"barTransparency\": " + std::to_string(s.bar_transparency) + ",\n";
    out += "  \"barCenterMode\": " + std::to_string(s.bar_center_mode) + ",\n";
    out += "  \"barOrder\": " + core::JsonQuote(std::string_view(s.bar_order)) + ",\n";
    out += "  \"barHidden\": " + core::JsonQuote(std::string_view(s.bar_hidden)) + ",\n";
    out += "  \"clock24h\": " + Bool(s.clock_24h) + ",\n";
    out += "  \"screenCorners\": " + Bool(s.screen_corners) + ",\n";
    out += "  \"utilityButtons\": " + Bool(s.utility_buttons) + ",\n";
    out += "  \"trayEnabled\": " + Bool(s.tray_enabled) + ",\n";
    out += "  \"trayMonochrome\": " + Bool(s.tray_monochrome) + ",\n";
    out += "  \"edgeSliders\": " + Bool(s.edge_sliders) + ",\n";
    out += "  \"lyrics\": " + Bool(s.lyrics) + ",\n";
    out += "  \"widgetShadow\": " + std::to_string(s.widget_shadow) + ",\n";
    out += "  \"clockDepth\": " + Bool(s.clock_depth) + ",\n";
    out += "  \"depthCover\": " + std::to_string(s.depth_cover) + ",\n";
    out += "  \"clockTone\": " + std::to_string(s.clock_tone) + ",\n";
    out += "  \"clockParallax\": " + Bool(s.clock_parallax) + ",\n";
    out += "  \"clockFont\": " + std::to_string(s.clock_font) + ",\n";
    out += "  \"widgetGrid\": " + Bool(s.widget_grid) + ",\n";
    out += "  \"leftTabs\": " + core::JsonQuote(std::string_view(s.left_tabs)) + ",\n";
    out += "  \"dockEnabled\": " + Bool(s.dock_enabled) + ",\n";
    out += "  \"dockMonochrome\": " + Bool(s.dock_monochrome) + ",\n";
    out += "  \"dockPinned\": " + Bool(s.dock_pinned) + ",\n";
    out += "  \"dockStartLeft\": " + Bool(s.dock_start_left) + ",\n";
    out += "  \"sticker\": " + core::JsonQuote(std::string_view(s.sticker)) + ",\n";
    out += "  \"notifySound\": " + core::JsonQuote(std::string_view(s.notify_sound)) + ",\n";
    out += "  \"notifySoundCustom\": " + core::JsonQuote(std::wstring_view(s.notify_sound_custom)) + ",\n";
    out += "  \"notifySoundOriginal\": " + core::JsonQuote(std::wstring_view(s.notify_sound_original)) + ",\n";
    out += "  \"notifySoundSaved\": " + Bool(s.notify_sound_saved) + ",\n";
    out += "  \"dockIcon\": " + core::JsonQuote(std::string_view(s.dock_icon)) + ",\n";
    out += "  \"hideTaskbar\": " + Bool(s.hide_taskbar) + ",\n";
    out += "  \"launcherHotkey\": " + Bool(s.launcher_hotkey) + ",\n";
    out += "  \"replaceStart\": " + Bool(s.replace_start) + ",\n";
    out += "  \"replaceAltTab\": " + Bool(s.replace_alt_tab) + ",\n";
    out += "  \"winShellKeys\": " + Bool(s.win_shell_keys) + ",\n";
    out += "  \"cornerPill\": " + Bool(s.corner_pill) + ",\n";
    out += "  \"notificationsEnabled\": " + Bool(s.notifications_enabled) + ",\n";
    out += "  \"notificationsPos\": " + std::to_string(s.notifications_pos) + ",\n";
    out += "  \"fxOpenClose\": " + Bool(s.fx_open_close) + ",\n";
    out += "  \"fxMinimize\": " + Bool(s.fx_minimize) + ",\n";
    out += "  \"fxMaximize\": " + Bool(s.fx_maximize) + ",\n";
    out += "  \"fxExclude\": " + core::JsonQuote(s.fx_exclude) + ",\n";
    out += "  \"updateAuto\": " + Bool(s.update_auto) + ",\n";
    out += "  \"updateAutoInstall\": " + Bool(s.update_auto_install) + ",\n";
    out += "  \"updateBeta\": " + Bool(s.update_beta) + ",\n";
    out += "  \"updateSkip\": " + core::JsonQuote(s.update_skip) + "\n";
    out += "}\n";
    return out;
}

void SaveSettings(const LoomSettings& s) {
    if (!sys::WriteTextFile(sys::LoomDataPath(kFile), core::FromUtf8(SerializeSettings(s))))
        core::LogWarn(L"Could not save settings.json");
}

} // namespace loom::shell
