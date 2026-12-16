#pragma once

#include "settings.h"

#include <string>
#include <string_view>

namespace loom::shell {

/// Loom profiles (.loomprofile): a whole look to save, share and load. A profile holds the
/// appearance settings and the desktop widgets as JSON:
///   {"loomProfile": 1, "name": "...", "screen": [w, h], "settings": {...}, "widgets": [...]}
/// Personal or machine-specific values never travel: folders and files, update choices, which
/// Windows parts Loom takes over (Start, Alt+Tab, notifications...), the notification sound (a Windows
/// setting), the UI scale (it fits one screen) and the setup state.
inline constexpr int kProfileVersion = 1;

/// Whether a settings.json key belongs in a profile.
[[nodiscard]] bool IsProfileKey(std::string_view key);

/// The profile text for `settings` and the widgets file (`widgets_json`, as widgets.json holds
/// it; photo paths are dropped), made on a `screen_w` x `screen_h` primary screen.
[[nodiscard]] std::string ExportProfile(const LoomSettings& settings, std::string_view widgets_json, const std::wstring& name,
                                        int screen_w, int screen_h);

struct ImportedProfile {
    LoomSettings settings;     // `current` with the profile's keys applied
    std::string widgets_json;  // widgets.json text, positions scaled to this screen; empty if none
    std::wstring name;
};

/// Reads a profile over `current`. Only keys a profile may carry change; the rest of `current`
/// stays. Widget positions are scaled from the profile's screen to `screen_w` x `screen_h`.
/// False when `text` is not a Loom profile (or a newer version).
bool ImportProfile(std::string_view text, const LoomSettings& current, int screen_w, int screen_h, ImportedProfile& out);

} // namespace loom::shell
