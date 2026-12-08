#include "dock.h"
#include "edge_sliders.h"
#include "widgets.h"
#include "ii_bar.h"
#include "sidebar_left.h"
#include "sidebar_right.h"
#include "color_picker.h"
#include "snow.h"
#include "hotkeys.h"
#include "launcher.h"
#include "start_menu.h"
#include "osd.h"
#include "settings.h"
#include "settings_window.h"

#include "loom/core/crash.h"
#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/m3e/text/type_engine.h"
#include "loom/sys/start_blocker.h"
#include "loom/sys/tray_host.h"
#include "loom/sys/taskbar.h"
#include "loom/sys/wallpaper.h"

#include <windows.h>
#include <objbase.h>

#include <filesystem>
#include <cmath>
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

    // One shell per session. "--customize" (the desktop's "Personalizar Loom") opens the widget
    // editor of the running shell, or starts one that opens it.
    const bool customize = args.find(L"--customize") != std::wstring::npos;
    HANDLE single = CreateMutexW(nullptr, TRUE, L"Local\\LoomDesktop.Shell");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (customize) {
            if (HWND editor = FindWindowW(nullptr, loom::shell::DesktopWidgets::kEditorTitle)) {
                DWORD pid = 0;
                GetWindowThreadProcessId(editor, &pid);
                AllowSetForegroundWindow(pid);  // this process got the click: let Loom take the focus
                PostMessageW(editor, RegisterWindowMessageW(L"LoomDesktop.Customize"), 0, 0);
            }
        }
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
    // Loom's own size on top of Windows' scaling: every window takes its DPI from it.
    loom::m3e::SetUiScale(static_cast<float>(settings.ui_scale) / 100.0f);
    const bool open_settings = args.find(L"--open-settings") != std::wstring::npos;
    bool restart = false;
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
            // The right panel's color picker tile.
            loom::shell::ColorPicker picker;
            const bool picker_ok = picker.Init(bar.CurrentColors());
            if (right_ok) {
                bar.on_right_sidebar = [&right] { right.Toggle(); };
                if (picker_ok) right.on_color_picker = [&picker] { picker.Start(); };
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
            }
            // Caelestia's edge sliders: volume, mic and brightness from the middle of the side edges.
            loom::shell::EdgeSliders edge(services, right);
            const bool edge_ok = right_ok && edge.Init(bar.CurrentColors(), bar.Audio());
            if (right_ok) {
                right.on_brightness = [&osd, &edge, osd_ok, edge_ok](float v) {
                    if (osd_ok) osd.OnBrightness(v);
                    if (edge_ok) edge.OnBrightness(v);
                };
                bar.on_audio = [&right, &osd, &edge, osd_ok, edge_ok](const loom::sys::AudioState& a) {
                    right.SetAudio(a);
                    if (osd_ok) osd.OnVolume(a.volume, a.muted);
                    if (edge_ok) edge.SetAudio(a);
                };
            }
            if (edge_ok) edge.SetEnabled(settings.edge_sliders);
            // Alt+Space search (ii's overview search).
            loom::shell::Launcher launcher(bar);
            const bool launcher_ok = launcher.Init(bar.CurrentColors());
            if (launcher_ok) launcher.on_right_sidebar = [&right] { right.OpenTodo(); };
            // Loom's own Start, opened by Win / Ctrl+Esc instead of Windows' (user's choice; off in settings).
            loom::shell::StartMenu start(launcher);
            const bool start_ok = launcher_ok && start.Init(bar.CurrentColors());
            if (start_ok) start.on_search = [&launcher](const std::wstring& text) { launcher.OpenWithText(text); };
            loom::sys::StartBlocker start_blocker;
            // Global shortcuts: work over any app, released while a full-screen app is in front.
            loom::shell::Hotkeys hotkeys;
            const bool hotkeys_ok = hotkeys.Init();
            const auto apply_start = [&](bool on) {
                using namespace loom::shell;
                hotkeys.SetEnabled(kHotkeyStartWin, on && start_ok);
                hotkeys.SetEnabled(kHotkeyStartCtrlEsc, on && start_ok);
                // Never block Windows' Start without a working replacement: the hook runs only
                // while Win+0x97 is registered to Loom.
                if (on && start_ok && hotkeys.Registered(kHotkeyStartWin)) start_blocker.Start();
                else start_blocker.Stop();
            };
            // Loom's own notification area: apps' background icons in the bar (everything is also
            // forwarded to Explorer's, so nothing is lost when Loom exits).
            loom::sys::TrayHost tray;
            const auto apply_tray = [&](bool on) {
                if (on && !tray.running()) {
                    tray.Start(static_cast<int>(std::lround(20.0f * bar.DpiScale())), [&bar] { bar.OnTrayChanged(); });
                } else if (!on && tray.running()) {
                    tray.Stop();
                }
                bar.OnTrayChanged();
            };
            bar.SetTrayHost(&tray);
            apply_tray(settings.tray_enabled);
            // Desktop widgets (clock, photo, CPU/RAM, music) and their editor.
            loom::shell::DesktopWidgets widgets(services);
            const bool widgets_ok = widgets.Init(bar.CurrentColors(), bar.IsDark());
            if (widgets_ok) {
                widgets.SetClock24h(settings.clock_24h);
                widgets.SetLyricsEnabled(settings.lyrics);
                widgets.SetMedia(bar.Media());
                bar.on_media = [&widgets](const loom::sys::MediaState& m) { widgets.SetMedia(m); };
                bar.on_resources = [&widgets](const loom::sys::ResourceState& r) { widgets.SetResources(r); };
                loom::shell::DesktopWidgets::RegisterDesktopMenu();
                if (customize) widgets.OpenEditor();
            }
            loom::sys::WindowTracker tracker;
            loom::shell::Dock dock(tracker, services.thread);
            dock.SetSize(settings.dock_size);  // before Init: the window is created at this size
            const bool dock_ok = dock.Init(bar.CurrentColors(), taskbar.IsHiding());
            // The snow easter egg (Extras, or /nieve in the search).
            loom::shell::Snowfall snow;
            const bool snow_ok = snow.Init();
            // Sizes and seasonal looks that several windows share.
            auto apply_look = [&] {
                const bool xmas = settings.Christmas();
                if (dock_ok) {
                    dock.SetSize(settings.dock_size);
                    dock.SetMagnify(settings.dock_magnify);
                    dock.SetChristmas(xmas);
                }
                if (left_ok) left.SetWidthPercent(settings.left_panel);
                if (right_ok) right.SetWidthPercent(settings.right_panel);
                if (start_ok) start.SetChristmas(xmas);
                if (widgets_ok) widgets.SetChristmas(xmas);
                if (snow_ok) snow.SetEnabled(settings.snow);
            };
            apply_look();
            // Loom's own settings panel (personalization): every change applies live and is saved.
            loom::shell::SettingsWindow settings_window(bar);
            const bool settings_ok = settings_window.Init(bar.CurrentColors(), settings);
            if (settings_ok) {
                right.on_loom_settings = [&settings_window] { settings_window.Open(); };
                start.on_loom_settings = [&settings_window] { settings_window.Open(); };
                launcher.on_settings = [&settings_window] { settings_window.Open(); };
                settings_window.shortcut_taken = [&hotkeys](int id) { return hotkeys.Taken(id); };
                settings_window.on_sticker_changed = [&right, right_ok] {
                    if (right_ok) right.ReloadSticker();
                };
                settings_window.on_open_widgets = [&widgets, widgets_ok] {
                    if (widgets_ok) widgets.OpenEditor();
                };
                settings_window.on_change = [&](const loom::shell::LoomSettings& s) {
                    settings = s;
                    loom::shell::SaveSettings(settings);
                    bar.ApplySettings(settings, true);
                    if (dock_ok) {
                        dock.SetEnabled(settings.dock_enabled);
                        dock.SetMonochrome(settings.dock_monochrome);
                        dock.SetPinned(settings.dock_pinned);
                        dock.SetStartIcon(settings.dock_icon);
                        dock.SetStartLeft(settings.dock_start_left);
                    }
                    hotkeys.SetEnabled(loom::shell::kHotkeyLauncher, settings.launcher_hotkey);
                    apply_start(settings.replace_start);
                    apply_tray(settings.tray_enabled);
                    if (edge_ok) edge.SetEnabled(settings.edge_sliders);
                    if (widgets_ok) {
                        widgets.SetClock24h(settings.clock_24h);
                        widgets.SetLyricsEnabled(settings.lyrics);
                    }
                    apply_look();
                };
                settings_window.on_restart = [&restart] {
                    restart = true;
                    PostQuitMessage(0);
                };
                if (launcher_ok) {
                    launcher.on_snow = [&] {
                        settings.snow = !settings.snow;
                        loom::shell::SaveSettings(settings);
                        settings_window.Sync(settings);
                        apply_look();
                    };
                }
                if (open_settings) settings_window.Open();
            }
            bar.on_dark_changed = [&](bool dark) {
                settings.dark = dark;
                loom::shell::SaveSettings(settings);
                if (settings_ok) settings_window.Sync(settings);
            };
            bar.on_wallpaper_seed = [&](uint32_t seed) {
                if (settings_ok) settings_window.SetWallpaperSeed(seed);
            };
            bar.on_theme = [&dock, &left, &right, &picker, &launcher, &settings_window, &osd, &start, &edge, &widgets, &bar, widgets_ok, dock_ok](const loom::m3e::ii::Colors& c) {
                edge.SetColors(c);
                if (widgets_ok) widgets.SetColors(c, bar.IsDark());
                if (dock_ok) dock.SetColors(c);
                left.SetColors(c);
                right.SetColors(c);
                picker.SetColors(c);
                launcher.SetColors(c);
                settings_window.SetColors(c);
                osd.SetColors(c);
                start.SetColors(c);
            };
            if (dock_ok) {
                // The dock's start button opens Loom's Start (the search when Start is unavailable).
                if (start_ok) {
                    dock.on_apps = [&start] { start.Toggle(); };
                    start.on_open_changed = [&dock](bool open) { dock.SetStartOpen(open); };
                }
                else if (launcher_ok) dock.on_apps = [&launcher] { launcher.Toggle(); };
                dock.SetEnabled(settings.dock_enabled);
                dock.SetMonochrome(settings.dock_monochrome);
                dock.SetPinned(settings.dock_pinned);
                dock.SetStartIcon(settings.dock_icon);
                dock.SetStartLeft(settings.dock_start_left);
                dock.on_pinned = [&](bool pinned) {
                    settings.dock_pinned = pinned;
                    loom::shell::SaveSettings(settings);
                    if (settings_ok) settings_window.Sync(settings);
                };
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
                if (start_ok) {
                    // The hook turns a lone Win into Win+0x97 and Ctrl+Esc into Ctrl+0x97 (see StartBlocker);
                    // these stay registered over full-screen apps, as Start does.
                    hotkeys.Add(kHotkeyStartWin, MOD_WIN, loom::sys::StartBlocker::kTriggerVk, L"Win+0x97", L"Loom Start",
                                [&start] { start.Toggle(); }, false, true);
                    hotkeys.Add(kHotkeyStartCtrlEsc, MOD_CONTROL, loom::sys::StartBlocker::kTriggerVk, L"Ctrl+0x97", L"Loom Start",
                                [&start] { start.Toggle(); }, false, true);
                }
            }
            apply_start(settings.replace_start);
            // If Windows' Start opens anyway (keys typed into an admin window never reach the hook),
            // replace it: Loom's Start takes the foreground and Windows' closes on its own.
            ULONGLONG last_replace = 0;
            bar.on_foreground = [&dock, &start, &start_blocker, &last_replace, &widgets, dock_ok, start_ok,
                                 widgets_ok](const loom::sys::ActiveWindowInfo& info) {
                if (dock_ok) dock.SetForeground(info);
                if (widgets_ok) widgets.OnForeground(info);
                if (start_ok && info.start_overlay && start_blocker.running() && !start_blocker.RecentWinCombo() && !start.IsOpen() &&
                    GetTickCount64() - last_replace > 1500) {
                    last_replace = GetTickCount64();
                    loom::core::LogInfo(L"Windows Start opened past the hook (admin window in front?); replacing it");
                    loom::sys::StartBlocker::Trigger();
                }
            };
            bar.on_fullscreen = [&dock, &hotkeys, &edge, &snow, dock_ok, edge_ok, snow_ok](bool hidden) {
                if (snow_ok) snow.SetSuspended(hidden);
                if (dock_ok) dock.SetFullscreenHidden(hidden);
                if (edge_ok) edge.SetSuspended(hidden);
                hotkeys.SetSuspended(hidden);
            };
            code = loom::m3e::DCompWindow::RunMessageLoop();
            start_blocker.Stop();
            hotkeys.Clear();
            tray.Stop();
            bar.SetTrayHost(nullptr);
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
            bar.on_media = nullptr;
            bar.on_resources = nullptr;
            start.on_open_changed = nullptr;
            loom::shell::DesktopWidgets::UnregisterDesktopMenu();
            services.thread.Stop();
        } else {
            loom::core::LogError(L"Failed to create the bar");
        }
    }

    services.thread.Stop();
    taskbar.Restore();
    loom::core::LogInfo(L"loom-shell exiting");
    if (single) CloseHandle(single);
    if (restart) {
        // A new shell with the new size; it reopens the settings where the user was.
        wchar_t exe[MAX_PATH * 2]{};
        GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));
        std::wstring command = L"\"" + std::wstring(exe) + L"\" --open-settings";
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(exe, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }
    CoUninitialize();
    return code;
}
