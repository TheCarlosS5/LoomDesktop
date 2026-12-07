#include "dock.h"
#include "ii_bar.h"
#include "sidebar_left.h"
#include "sidebar_right.h"
#include "hotkeys.h"
#include "launcher.h"
#include "osd.h"
#include "settings.h"
#include "settings_window.h"

#include "loom/core/crash.h"
#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/m3e/text/type_engine.h"
#include "loom/sys/taskbar.h"
#include "loom/sys/wallpaper.h"

#include <windows.h>
#include <objbase.h>

#include <filesystem>
#include <string>

namespace {

std::wstring ExeDirectory() {
    wchar_t path[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    return std::filesystem::path(path).parent_path().wstring();
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmdline, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    const std::wstring args = cmdline ? cmdline : L"";
    if (args.find(L"--restore-taskbar") != std::wstring::npos) {
        // Recovery: put the Windows taskbar back as it was before Loom hid it.
        loom::sys::TaskbarHider::RestorePending();
        CoUninitialize();
        return 0;
    }

    // One shell per session.
    HANDLE single = CreateMutexW(nullptr, TRUE, L"Local\\LoomDesktop.Shell");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        return 0;
    }

    loom::core::InitLogger(L"loom-shell");
    loom::core::InstallCrashHandler(L"loom-shell");
    loom::core::LogInfo(L"loom-shell starting (ii bar)");

    if (!loom::m3e::GpuContext::Get().EnsureCreated()) {
        loom::core::LogError(L"No GPU device; exiting");
        return 1;
    }
    loom::m3e::TypeEngine::Get().LoadFontsFrom(ExeDirectory() + L"\\assets\\fonts");

    const uint32_t seed = loom::sys::ExtractWallpaperSeedArgb(loom::sys::GetCurrentWallpaperPath(), 0xFF6750A4);

    // Explorer's taskbar hides while Loom runs (--keep-taskbar to keep it); every exit path
    // restores it: normal exit, crash handler, loom-host, or the next start.
    loom::shell::LoomSettings settings = loom::shell::LoadSettings();
    loom::sys::TaskbarHider taskbar;
    if (args.find(L"--keep-taskbar") == std::wstring::npos && settings.hide_taskbar) {
        taskbar.Hide();
        loom::core::SetCrashCleanup([] { loom::sys::TaskbarHider::RestorePending(); });
    } else {
        loom::sys::TaskbarHider::RestorePending();
    }

    loom::shell::Services services;
    services.thread.Start();

    int code = 1;
    {
        loom::shell::IiBar bar(services, seed);
        if (bar.Init()) {
            bar.ApplySettings(settings, false);
            // The dock follows the bar's theme, focus and full-screen state.
            loom::shell::SidebarLeft left;
            const bool left_ok = left.Init(bar.CurrentColors());
            if (left_ok) bar.on_left_sidebar = [&left] { left.Toggle(); };
            // Loom's own quick settings: Windows' flyouts stay stuck open without the real taskbar.
            loom::shell::SidebarRight right(services, bar);
            // ii's OSD under the bar for volume/brightness changed with the bar's wheel.
            loom::shell::Osd osd;
            const bool osd_ok = osd.Init(bar.CurrentColors());
            const bool right_ok = right.Init(bar.CurrentColors());
            if (right_ok) {
                bar.on_right_sidebar = [&right] { right.Toggle(); };
                bar.on_audio = [&right, &osd, osd_ok](const loom::sys::AudioState& a) {
                    right.SetAudio(a);
                    if (osd_ok) osd.OnVolume(a.volume, a.muted);
                };
                bar.on_network = [&right](const loom::sys::NetworkState& n) { right.SetNetwork(n); };
                bar.on_brightness_step = [&right, &osd, osd_ok](float d) {
                    if (osd_ok) osd.ExpectBrightness();
                    right.StepBrightness(d);
                };
                bar.on_volume_wheel = [&osd, osd_ok] {
                    if (osd_ok) osd.ExpectVolume();
                };
                right.on_brightness = [&osd, osd_ok](float v) {
                    if (osd_ok) osd.OnBrightness(v);
                };
            }
            // Alt+Space search (ii's overview search); the Win key stays with Start.
            loom::shell::Launcher launcher(bar);
            const bool launcher_ok = launcher.Init(bar.CurrentColors());
            if (launcher_ok) launcher.on_right_sidebar = [&right] { right.OpenTodo(); };
            // Global shortcuts: work over any app, released while a full-screen app is in front.
            loom::shell::Hotkeys hotkeys;
            const bool hotkeys_ok = hotkeys.Init();
            loom::sys::WindowTracker tracker;
            loom::shell::Dock dock(tracker, services.thread);
            const bool dock_ok = dock.Init(bar.CurrentColors(), taskbar.IsHiding());
            // Loom's own settings panel (personalization): every change applies live and is saved.
            loom::shell::SettingsWindow settings_window(bar);
            const bool settings_ok = settings_window.Init(bar.CurrentColors(), settings);
            if (settings_ok) {
                right.on_loom_settings = [&settings_window] { settings_window.Open(); };
                launcher.on_settings = [&settings_window] { settings_window.Open(); };
                settings_window.shortcut_taken = [&hotkeys](int id) { return hotkeys.Taken(id); };
                settings_window.on_change = [&](const loom::shell::LoomSettings& s) {
                    settings = s;
                    loom::shell::SaveSettings(settings);
                    bar.ApplySettings(settings, true);
                    if (dock_ok) {
                        dock.SetEnabled(settings.dock_enabled);
                        dock.SetMonochrome(settings.dock_monochrome);
                        dock.SetPinned(settings.dock_pinned);
                    }
                    hotkeys.SetEnabled(loom::shell::kHotkeyLauncher, settings.launcher_hotkey);
                };
            }
            bar.on_dark_changed = [&](bool dark) {
                settings.dark = dark;
                loom::shell::SaveSettings(settings);
                if (settings_ok) settings_window.Sync(settings);
            };
            bar.on_wallpaper_seed = [&](uint32_t seed) {
                if (settings_ok) settings_window.SetWallpaperSeed(seed);
            };
            bar.on_theme = [&dock, &left, &right, &launcher, &settings_window, &osd, dock_ok](const loom::m3e::ii::Colors& c) {
                if (dock_ok) dock.SetColors(c);
                left.SetColors(c);
                right.SetColors(c);
                launcher.SetColors(c);
                settings_window.SetColors(c);
                osd.SetColors(c);
            };
            if (dock_ok) {
                if (launcher_ok) dock.on_apps = [&launcher] { launcher.Toggle(); };
                dock.SetEnabled(settings.dock_enabled);
                dock.SetMonochrome(settings.dock_monochrome);
                dock.SetPinned(settings.dock_pinned);
                dock.on_pinned = [&](bool pinned) {
                    settings.dock_pinned = pinned;
                    loom::shell::SaveSettings(settings);
                    if (settings_ok) settings_window.Sync(settings);
                };
                bar.on_foreground = [&dock](const loom::sys::ActiveWindowInfo& info) { dock.SetForeground(info); };
                dock.SetForeground(bar.ActiveWindow());
            } else {
                loom::core::LogError(L"Dock creation failed; continuing with the bar only");
            }
            if (hotkeys_ok) {
                using namespace loom::shell;
                if (launcher_ok) {
                    hotkeys.Add(kHotkeyLauncher, MOD_ALT, VK_SPACE, L"Alt+Space", L"search", [&launcher] { launcher.Toggle(); },
                                settings.launcher_hotkey);
                }
                if (left_ok) hotkeys.Add(kHotkeyLeftSidebar, MOD_WIN | MOD_ALT, 'A', L"Win+Alt+A", L"left sidebar", [&left] { left.Toggle(); });
                if (right_ok) {
                    hotkeys.Add(kHotkeyRightSidebar, MOD_WIN | MOD_ALT, 'N', L"Win+Alt+N", L"right sidebar", [&right] { right.Toggle(); });
                }
                if (settings_ok) {
                    hotkeys.Add(kHotkeySettings, MOD_WIN | MOD_ALT, 'I', L"Win+Alt+I", L"Loom settings",
                                [&settings_window] { settings_window.Toggle(); });
                }
                hotkeys.Add(kHotkeyDarkMode, MOD_CONTROL | MOD_WIN | MOD_SHIFT, 'D', L"Ctrl+Win+Shift+D", L"dark mode",
                            [&bar] { bar.ToggleDark(); });
            }
            bar.on_fullscreen = [&dock, &hotkeys, dock_ok](bool hidden) {
                if (dock_ok) dock.SetFullscreenHidden(hidden);
                hotkeys.SetSuspended(hidden);
            };
            code = loom::m3e::DCompWindow::RunMessageLoop();
            hotkeys.Clear();
            // Service tasks point into the tracker: stop them before it goes out of scope.
            bar.on_theme = nullptr;
            bar.on_fullscreen = nullptr;
            bar.on_foreground = nullptr;
            bar.on_left_sidebar = nullptr;
            bar.on_right_sidebar = nullptr;
            bar.on_audio = nullptr;
            bar.on_network = nullptr;
            bar.on_brightness_step = nullptr;
            bar.on_dark_changed = nullptr;
            bar.on_volume_wheel = nullptr;
            bar.on_wallpaper_seed = nullptr;
            services.thread.Stop();
        } else {
            loom::core::LogError(L"Failed to create the bar");
        }
    }

    services.thread.Stop();
    taskbar.Restore();
    loom::core::LogInfo(L"loom-shell exiting");
    if (single) CloseHandle(single);
    CoUninitialize();
    return code;
}
