#include "settings.h"
#include "loom/core/json.h"
#include "loom/sys/secrets.h"

#include <windows.h>
#include <cstdio>
#include <filesystem>

using namespace loom;

int main() {
    shell::LoomSettings s;
    s.fx_open_close = s.fx_minimize = s.fx_maximize = false;
    s.fx_exclude = L"Prueba ñ.exe, \"video.exe\"";
    s.update_auto = s.update_auto_install = false;
    s.update_beta = true;
    s.update_skip = L"2.0.1-beta.2";
    s.wallpaper_dir = L"C:\\Fotos\\🌄";
    s.replace_start = false;
    s.replace_alt_tab = true;
    const std::string text = shell::SerializeSettings(s);
    const auto loaded = shell::ParseSettings(text);
    if (loaded.fx_open_close || loaded.fx_minimize || loaded.fx_maximize || loaded.fx_exclude != s.fx_exclude ||
        loaded.update_auto || loaded.update_auto_install || !loaded.update_beta || loaded.update_skip != s.update_skip ||
        loaded.wallpaper_dir != s.wallpaper_dir || loaded.replace_start || !loaded.replace_alt_tab) return 1;
    if (shell::SerializeSettings(loaded) != text) return 2;

    auto legacy = shell::ParseSettings(R"({"uiScale":999,"dockSize":-2,"dark":123,"gameMode":true})");
    if (!legacy.dark || legacy.ui_scale != 175 || legacy.dock_size != 60 || !legacy.game_mode || !legacy.update_auto) return 3;

    // Welcome wizard: a new install runs it; an existing settings file (an update) does not.
    if (shell::LoomSettings{}.setup_done || shell::ParseSettings("").setup_done || !legacy.setup_done) return 12;
    if (shell::ParseSettings(R"({"setupDone":false})").setup_done) return 13;
    // Layout: only "flipped" (Windows Glass) or "classic"; it survives a round trip.
    if (legacy.layout != "classic" || shell::ParseSettings(R"({"layout":"sideways"})").layout != "classic") return 14;
    shell::LoomSettings glass;
    glass.layout = "flipped";
    glass.setup_done = true;
    const auto glass_back = shell::ParseSettings(shell::SerializeSettings(glass));
    if (glass_back.layout != "flipped" || !glass_back.setup_done) return 15;
    // HyperOS clock digits: every kind round-trips; out-of-range values are clamped.
    if (shell::ParseSettings(R"({"clockFont":99})").clock_font != shell::kClockFontCount - 1 ||
        shell::ParseSettings(R"({"clockFont":-4})").clock_font != 0) return 16;
    for (int f = 0; f < shell::kClockFontCount; ++f) {
        shell::LoomSettings clock;
        clock.clock_font = f;
        if (shell::ParseSettings(shell::SerializeSettings(clock)).clock_font != f) return 17;
    }
    // Dock icon shapes: 0..3, clamped.
    if (shell::ParseSettings(R"({"dockIconShape":7})").dock_icon_shape != 3 || shell::LoomSettings{}.dock_icon_shape != 0) return 18;
    shell::LoomSettings shaped;
    shaped.dock_icon_shape = 2;
    if (shell::ParseSettings(shell::SerializeSettings(shaped)).dock_icon_shape != 2) return 19;
    for (const auto* bad : {"{}x", "1e", "1.2.3", "01", "1.", ".5", "1+2", "1e-","[1,]", "\"a\nb\"",
                           R"("\uD800")", R"("\uDC00")", R"("\uD800\u0041")"}) {
        if (!core::Json::Parse(bad).IsNull()) return 4;
    }
    if (core::Json::Parse(R"("\uD83C\uDF04")").wstr() != L"🌄" ||
        core::Json::Parse("\xef\xbb\xbf-1.25e+2 \r\n").num() != -125) return 5;

    // Use a new disposable directory. A locked destination must retain the previous contents.
    const auto dir = std::filesystem::temp_directory_path() / (L"LoomPrefs-" + std::to_wstring(GetCurrentProcessId()));
    if (!std::filesystem::create_directory(dir)) return 6;
    const auto path = (dir / L"settings.json").wstring();
    const auto original = core::FromUtf8(text);
    if (!sys::WriteTextFile(path, original)) return 7;
    HANDLE lock = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (lock == INVALID_HANDLE_VALUE) return 8;
    const bool changed = sys::WriteTextFile(path, L"partial");
    CloseHandle(lock);
    if (changed || sys::ReadTextFile(path) != original) return 9;
    for (int i = 0; i < 100; ++i) {
        const auto value = std::to_wstring(i) + original;
        if (!sys::WriteTextFile(path, value) || sys::ReadTextFile(path) != value) return 10;
    }
    if (!DeleteFileW(path.c_str()) || !RemoveDirectoryW(dir.c_str())) return 11;
    std::puts("Settings, JSON, locked file and 100 replacements passed");
}
