#include "dock.h"
#include "alt_tab.h"
#include "corner_pill.h"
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
#include "notification_toasts.h"
#include "osd.h"
#include "profile_files.h"
#include "profiles.h"
#include "quick_link_menu.h"
#include "power_overlay.h"
#include "shell_layout.h"
#include "welcome_wizard.h"
#include "settings.h"
#include "settings_window.h"
#include "top_hub.h"
#include "wallpaper_carousel.h"
#include "window_fx.h"
#include "update_manager.h"

#include "loom/core/crash.h"
#include "loom/core/json.h"
#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/m3e/text/type_engine.h"
#include "loom/sys/start_blocker.h"
#include "loom/sys/tray_host.h"
#include "loom/sys/taskbar.h"
#include "loom/sys/updater.h"
#include "loom/sys/window_utils.h"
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

bool DetectStartAllBack() {
    HKEY k = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\StartIsBack", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        RegCloseKey(k);
        return true;
    }
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\StartIsBack", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        RegCloseKey(k);
        return true;
    }
    wchar_t buf[MAX_PATH * 2]{};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", buf, static_cast<DWORD>(std::size(buf)))) {
        const std::wstring p = std::wstring(buf) + L"\\StartAllBack\\StartAllBackX64.dll";
        if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    }
    if (GetEnvironmentVariableW(L"ProgramFiles", buf, static_cast<DWORD>(std::size(buf)))) {
        const std::wstring p = std::wstring(buf) + L"\\StartAllBack\\StartAllBackX64.dll";
        if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    }
    return false;
}

/// loom-host supervises this shell (its single-instance mutex exists).
bool HostRunning() {
    HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\LoomDesktop.Host");
    if (!m) return false;
    CloseHandle(m);
    return true;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmdline, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    const std::wstring args = cmdline ? cmdline : L"";
    if (args.find(L"--restore-taskbar") != std::wstring::npos) {
        // Recovery: put the Windows taskbar back as it was before Loom hid it.
        loom::sys::TaskbarHider::RestorePending();
        CoUninitialize();
        return 0;
    }
    if (args.find(L"--quit") != std::wstring::npos) {
        // Graceful exit for installer upgrades/uninstall: closes the bar so the taskbar restores cleanly.
        if (HWND bar_hwnd = FindWindowW(nullptr, L"LoomDesktop Bar")) {
            DWORD pid = 0;
            GetWindowThreadProcessId(bar_hwnd, &pid);
            HANDLE proc = pid ? OpenProcess(SYNCHRONIZE, FALSE, pid) : nullptr;
            PostMessageW(bar_hwnd, WM_CLOSE, 0, 0);
            if (proc) {
                WaitForSingleObject(proc, 3000);
                CloseHandle(proc);
            }
        }
        loom::sys::TaskbarHider::RestorePending();
        CoUninitialize();
        return 0;
    }

    // One shell per session. "--customize" opens the widget editor of the running shell;
    // "--open-settings" opens the settings window of the running shell.
    const bool customize = args.find(L"--customize") != std::wstring::npos;
    const bool open_settings = args.find(L"--open-settings") != std::wstring::npos;
    // "--welcome": the setup wizard (the installer runs it after a new install; also from Settings).
    const bool open_welcome = args.find(L"--welcome") != std::wstring::npos;
    HANDLE single = CreateMutexW(nullptr, TRUE, L"Local\\LoomDesktop.Shell");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (customize) {
            if (HWND editor = FindWindowW(nullptr, loom::shell::DesktopWidgets::kEditorTitle)) {
                DWORD pid = 0;
                GetWindowThreadProcessId(editor, &pid);
                AllowSetForegroundWindow(pid);  // this process got the click: let Loom take the focus
                PostMessageW(editor, RegisterWindowMessageW(L"LoomDesktop.Customize"), 0, 0);
            }
        } else if (open_settings || open_welcome) {
            if (HWND bar_hwnd = FindWindowW(nullptr, L"LoomDesktop Bar")) {
                DWORD pid = 0;
                GetWindowThreadProcessId(bar_hwnd, &pid);
                AllowSetForegroundWindow(pid);
                PostMessageW(bar_hwnd, RegisterWindowMessageW(L"LoomDesktop.OpenSettings"), open_welcome ? 1 : 0, 0);
            }
        }
        CoUninitialize();
        return 0;
    }

    loom::core::InitLogger(L"loom-shell");
    loom::core::InstallCrashHandler(L"loom-shell");
    loom::core::LogInfo(L"loom-shell starting (ii bar)");
    if (DetectStartAllBack()) {
        loom::core::LogWarn(L"StartAllBack detected: disable or uninstall StartAllBack to avoid taskbar/shell conflicts with LoomDesktop");
    }

    if (!loom::m3e::GpuContext::Get().EnsureCreated()) {
        loom::core::LogError(L"No GPU device; exiting");
        return 1;
    }
    loom::m3e::TypeEngine::Get().LoadFontsFrom(ExeDirectory() + L"\\assets\\fonts");

    const uint32_t seed = loom::sys::ExtractWallpaperSeedArgb(loom::sys::GetCurrentWallpaperPath(), 0xFF6750A4);

    // Explorer's taskbar hides while Loom runs (--keep-taskbar to keep it); every exit path
    // restores it: normal exit, crash handler, loom-host, or the next start.
    // Windows a crashed shell left hidden by a window effect come back (loom-host does this
    // too; this covers a shell started on its own).
    loom::sys::RestoreFxGuard();
    loom::shell::LoomSettings settings = loom::shell::LoadSettings();
    loom::shell::g_flipped = settings.layout == "flipped";
    loom::m3e::TypeEngine::Get().SetMainFamily(loom::core::FromUtf8(settings.ui_font));
    // Loom's own size on top of Windows' scaling: every window takes its DPI from it.
    loom::m3e::SetUiScale(static_cast<float>(settings.ui_scale) / 100.0f);
    bool restart = false;
    loom::sys::TaskbarHider taskbar;
    if (args.find(L"--keep-taskbar") == std::wstring::npos && settings.hide_taskbar) {
        taskbar.Hide();
        loom::core::SetCrashCleanup([] {
            loom::sys::RestoreFxGuard();
            loom::sys::TaskbarHider::RestorePending();
        });
    } else {
        loom::sys::TaskbarHider::RestorePending();
        loom::core::SetCrashCleanup([] { loom::sys::RestoreFxGuard(); });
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
            if (osd_ok) {
                osd.SeedState(bar.Battery(), bar.Network(), bar.Audio());
                bar.on_battery = [&osd](const loom::sys::BatteryState& b) { osd.OnBattery(b); };
            }
            const bool right_ok = right.Init(bar.CurrentColors());
            // The right panel's color picker tile.
            loom::shell::ColorPicker picker;
            const bool picker_ok = picker.Init(bar.CurrentColors());
            if (right_ok) {
                bar.on_right_sidebar = [&right] { right.Toggle(); };
                if (picker_ok) right.on_color_picker = [&picker] { picker.Start(); };
                if (osd_ok) {
                    right.on_radio = [&osd](const loom::sys::RadioState& r) { osd.OnRadio(r); };
                }
                bar.on_audio = [&right, &osd, osd_ok](const loom::sys::AudioState& a) {
                    right.SetAudio(a);
                    if (osd_ok) osd.OnAudio(a);
                };
                bar.on_network = [&right, &osd, osd_ok](const loom::sys::NetworkState& n) {
                    right.SetNetwork(n);
                    if (osd_ok) osd.OnNetwork(n);
                };
                bar.on_brightness_step = [&right, &osd, osd_ok](float d) {
                    if (osd_ok) osd.ExpectBrightness();
                    right.StepBrightness(d);
                };
                bar.on_volume_wheel = [&osd, osd_ok] {
                    if (osd_ok) osd.ExpectVolume();
                };
            } else if (osd_ok) {
                bar.on_network = [&osd](const loom::sys::NetworkState& n) { osd.OnNetwork(n); };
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
                    if (osd_ok) osd.OnAudio(a);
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
            // Centered GNOME / M3E power overlay (Start power button + Desktop Alt+F4).
            loom::shell::PowerOverlay power_overlay;
            const bool power_ok = power_overlay.Init(bar.CurrentColors());
            if (start_ok && power_ok) {
                start.on_power_overlay = [&power_overlay] { power_overlay.Open(); };
            }
            // Win+X: Loom's Quick Link menu instead of Windows'.
            loom::shell::QuickLinkMenu quick_menu;
            const bool quick_ok = quick_menu.Init(bar.CurrentColors());
            if (quick_ok) {
                if (launcher_ok) {
                    quick_menu.on_search = [&launcher] { launcher.Open(); };
                    quick_menu.on_run = [&launcher] { launcher.OpenWithText(L"$"); };
                }
                if (power_ok) quick_menu.on_power = [&power_overlay] { power_overlay.Open(); };
                quick_menu.on_desktop = [] { loom::shell::CornerPill::ToggleShowDesktop(); };
            }
            // Native Alt+Tab window switcher with live GPU DWM thumbnails.
            loom::shell::AltTabSwitcher alt_tab;
            const bool alt_tab_ok = alt_tab.Init(bar.CurrentColors());
            // Floating bottom-right CornerPill (keyboard layout + Show Desktop corner trigger).
            loom::shell::CornerPill corner_pill;
            const bool corner_ok = corner_pill.Init(bar.CurrentColors());
            // Pixel / M3E & macOS Glass floating notification toasts (live Windows notification stream).
            loom::shell::NotificationToasts toasts;
            const bool toasts_ok = toasts.Init(bar.CurrentColors(), bar.IsDark());
            if (toasts_ok) {
                toasts.on_native_toast = [&services] { services.notifications.TriggerPoll(); };
            }
            bar.on_notifications = [&toasts, &right, toasts_ok, right_ok](const loom::sys::NotificationUpdate& u) {
                if (toasts_ok) {
                    for (const auto& item : u.incoming) toasts.Push(item);
                }
                if (right_ok) right.SetNotifications(u.history);
            };
            // Set again once the settings window exists (update notifications open it).
            if (toasts_ok && right_ok) {
                toasts.on_activate = [&right](const std::wstring&) { right.Open(); };
            }
            loom::sys::StartBlocker start_blocker;
            // Global shortcuts: work over any app, released while a full-screen app is in front.
            loom::shell::Hotkeys hotkeys;
            const bool hotkeys_ok = hotkeys.Init();
            HWND pending_overlay = nullptr;
            uint32_t recovery_seq = 0;
            const auto apply_start = [&](bool replace_start, bool replace_alt_tab) {
                using namespace loom::shell;
                hotkeys.SetEnabled(kHotkeyStartWin, replace_start && start_ok);
                pending_overlay = nullptr;
                hotkeys.SetEnabled(kHotkeyStartRecovery, replace_start && start_ok);
                hotkeys.SetEnabled(kHotkeyStartCtrlEsc, replace_start && start_ok);
                hotkeys.SetEnabled(kHotkeySearchWin, replace_start && launcher_ok);
                hotkeys.SetEnabled(kHotkeyLangWin, replace_start && corner_ok);
                // Win+A/N, Win+W, Win+C (only bound when their panel exists).
                hotkeys.SetEnabled(kHotkeyPanelWin, replace_start && settings.win_shell_keys);
                hotkeys.SetEnabled(kHotkeyWidgetsWin, replace_start && settings.win_shell_keys);
                hotkeys.SetEnabled(kHotkeyAiWin, replace_start && settings.win_shell_keys);
                hotkeys.SetEnabled(kHotkeyRunWin, replace_start && settings.win_shell_keys);
                hotkeys.SetEnabled(kHotkeyQuickLinkWin, replace_start && settings.win_shell_keys);
                hotkeys.SetEnabled(kHotkeyClipboardWin, replace_start && settings.win_shell_keys);
                hotkeys.SetEnabled(kHotkeyAltTab, replace_alt_tab && alt_tab_ok);
                hotkeys.SetEnabled(kHotkeyAltTabAlt, replace_alt_tab && alt_tab_ok);
                hotkeys.SetEnabled(kHotkeyAltTabShift, replace_alt_tab && alt_tab_ok);
                hotkeys.SetEnabled(kHotkeyAltTabAltShift, replace_alt_tab && alt_tab_ok);
                // Never block Windows' Start without a working replacement: the hook runs only
                // while 0x97 is registered to Loom (or while Loom's Alt+Tab switcher is enabled).
                const bool start_ready = replace_start && start_ok && hotkeys.Registered(kHotkeyStartWin);
                const bool alt_tab_ready = replace_alt_tab && alt_tab_ok;
                start_blocker.SetReplaceStart(start_ready, hotkeys.Registered(kHotkeyStartCtrlEsc),
                                              hotkeys.Registered(kHotkeySearchWin), hotkeys.Registered(kHotkeyLangWin));
                start_blocker.SetShellKeys(hotkeys.Registered(kHotkeyPanelWin), hotkeys.Registered(kHotkeyWidgetsWin),
                                           hotkeys.Registered(kHotkeyAiWin), hotkeys.Registered(kHotkeyRunWin),
                                           hotkeys.Registered(kHotkeyQuickLinkWin), hotkeys.Registered(kHotkeyClipboardWin));
                start_blocker.SetAltTabTarget(alt_tab_ready ? alt_tab.Hwnd() : nullptr);
                if (!alt_tab_ready && alt_tab_ok) alt_tab.CancelSession(0);
                if (start_ready || alt_tab_ready) {
                    // Keyboard Raw Input in the same process causes Windows to skip this process's
                    // WH_KEYBOARD_LL hook whenever a Loom window is foreground; route lock keys via the hook instead.
                    if (osd_ok) osd.SetRawKeyboardWatch(false);
                    start_blocker.SetLockKeyTarget(osd_ok ? osd.Hwnd() : nullptr);
                    if (!start_blocker.Start() && osd_ok) {
                        start_blocker.SetLockKeyTarget(nullptr);
                        osd.SetRawKeyboardWatch(true);
                    }
                } else {
                    start_blocker.SetLockKeyTarget(nullptr);
                    start_blocker.Stop();
                    if (osd_ok) osd.SetRawKeyboardWatch(true);
                }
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
            // Top-center M3E Hub (clock / date / media / resources dropdown).
            loom::shell::TopHub top_hub(services);
            const bool hub_ok = top_hub.Init(bar.CurrentColors(), bar.IsDark());
            if (hub_ok) {
                top_hub.SetClock24h(settings.clock_24h);
                top_hub.SetMedia(bar.Media());
                top_hub.SetAudio(bar.Audio());
                bar.on_top_hub = [&top_hub](int tab) { top_hub.Toggle(static_cast<loom::shell::TopHub::Tab>(tab)); };
            }
            // Wallpaper carousel overlay (Win+Alt+W) with configurable folder.
            loom::shell::WallpaperCarousel carousel;
            const bool carousel_ok = carousel.Init(bar.CurrentColors(), settings.wallpaper_dir);
            if (hub_ok && carousel_ok) {
                top_hub.on_open_wallpapers = [&carousel] { carousel.Open(); };
            }
            // Top bar center quick actions (when bar_center_mode == 0).
            if (launcher_ok) bar.on_open_search = [&launcher] { launcher.Toggle(); };
            if (carousel_ok) bar.on_open_wallpapers = [&carousel] { carousel.Toggle(); };
            // Desktop widgets (clock, photo, CPU/RAM, music) and their editor.
            loom::shell::DesktopWidgets widgets(services);
            const bool widgets_ok = widgets.Init(bar.CurrentColors(), bar.IsDark());
            bar.on_show_desktop = [&widgets, widgets_ok] {
                loom::shell::CornerPill::ToggleShowDesktop();
                if (widgets_ok) widgets.EnsureAboveDesktop();
            };
            if (corner_ok) {
                corner_pill.on_toggle_desktop = [&widgets, widgets_ok] {
                    if (widgets_ok) widgets.EnsureAboveDesktop();
                };
            }
            if (widgets_ok) {
                widgets.SetClock24h(settings.clock_24h);
                widgets.SetLyricsEnabled(settings.lyrics);
                widgets.SetMedia(bar.Media());
                loom::shell::DesktopWidgets::RegisterDesktopMenu();
                if (customize) widgets.OpenEditor();
            }
            bar.on_media = [&widgets, &top_hub, widgets_ok, hub_ok](const loom::sys::MediaState& m) {
                if (widgets_ok) widgets.SetMedia(m);
                if (hub_ok) top_hub.SetMedia(m);
            };
            bar.on_resources = [&widgets, &top_hub, widgets_ok, hub_ok](const loom::sys::ResourceState& r) {
                if (widgets_ok) widgets.SetResources(r);
                if (hub_ok) top_hub.SetResources(r);
            };
            if (right_ok) {
                bar.on_audio = [&right, &osd, &edge, &top_hub, osd_ok, edge_ok, hub_ok](const loom::sys::AudioState& a) {
                    right.SetAudio(a);
                    if (osd_ok) osd.OnAudio(a);
                    if (edge_ok) edge.SetAudio(a);
                    if (hub_ok) top_hub.SetAudio(a);
                };
            } else {
                bar.on_audio = [&osd, &top_hub, osd_ok, hub_ok](const loom::sys::AudioState& a) {
                    if (osd_ok) osd.OnAudio(a);
                    if (hub_ok) top_hub.SetAudio(a);
                };
            }
            loom::sys::WindowTracker tracker;
            loom::shell::Dock dock(tracker, services.thread);
            dock.SetSize(settings.dock_size);  // before Init: the window is created at this size
            const bool dock_ok = dock.Init(bar.CurrentColors(), taskbar.IsHiding());
            // The snow easter egg (Extras, or /nieve in the search).
            loom::shell::Snowfall snow;
            const bool snow_ok = snow.Init();
            if (snow_ok && dock_ok) {
                snow.dock_ledge = [&dock] { return dock.PillScreenRect(); };
            }
            // Native GPU window animations (Android app-to-icon morph, macOS Genie, M3E, Hyprland + Dock icon bounce).
            loom::shell::WindowFX window_fx;
            const bool fx_ok = window_fx.Init(bar.CurrentColors());
            if (fx_ok && dock_ok) {
                window_fx.dock_icon_rect = [&dock](HWND hwnd) { return dock.IconScreenRectFor(hwnd); };
                window_fx.dock_icon_pixels = [&dock](HWND hwnd) { return dock.IconPixelsFor(hwnd); };
                window_fx.on_dock_bounce = [&dock](HWND hwnd, int fallback_x, float strength) {
                    dock.BounceIconFor(hwnd, fallback_x, strength);
                };
            }
            // Sizes, presets, reduced-motion game mode and seasonal looks shared across windows.
            auto apply_look = [&] {
                const bool xmas = settings.Christmas();
                const bool macos = settings.IsMacOs();
                const bool dark = bar.IsDark();
                loom::m3e::SetReducedMotion(settings.game_mode);
                loom::m3e::SetSurfaceTransparency(settings.bar_transparency);
                if (dock_ok) {
                    dock.SetSize(settings.dock_size);
                    dock.SetMagnify(settings.dock_magnify);
                    dock.SetIconShape(settings.dock_icon_shape);
                    dock.SetChristmas(xmas);
                    dock.SetMacOsMode(macos, dark);
                }
                if (hub_ok) top_hub.SetMacOsMode(macos);
                if (osd_ok) osd.SetMacOsMode(macos, dark);
                if (edge_ok) edge.SetMacOsMode(macos, dark);
                picker.SetMacOsMode(macos, dark);
                if (power_ok) power_overlay.SetMacOsMode(macos, dark);
                if (quick_ok) quick_menu.SetMacOsMode(macos, dark);
                if (alt_tab_ok) alt_tab.SetMacOsMode(macos, dark);
                if (corner_ok) {
                    corner_pill.SetMacOsMode(macos, dark);
                    corner_pill.SetEnabled(settings.corner_pill);
                }
                if (toasts_ok) {
                    toasts.SetMacOsMode(macos, dark);
                    toasts.SetEnabled(settings.notifications_enabled);
                    toasts.SetPosition(settings.notifications_pos);
                }
                if (launcher_ok) launcher.SetMacOsMode(macos, dark);
                if (start_ok) {
                    start.SetChristmas(xmas);
                    start.SetMacOsMode(macos, dark);
                }
                if (carousel_ok) carousel.SetMacOsMode(macos, dark);
                if (left_ok) {
                    left.SetWidthPercent(settings.left_panel);
                    left.SetMacOsMode(macos, dark);
                    left.SetTabOrder(settings.left_tabs);
                }
                if (right_ok) {
                    right.SetWidthPercent(settings.right_panel);
                    right.SetGameMode(settings.game_mode);
                    right.SetMacOsMode(macos, dark);
                }
                if (widgets_ok) {
                    widgets.SetChristmas(xmas);
                    widgets.SetMacOsMode(macos);
                    widgets.SetWidgetShadow(settings.widget_shadow);
                    widgets.SetWidgetGrid(settings.widget_grid);
                    widgets.SetDepth(settings.clock_depth, settings.depth_cover);
                    widgets.SetClockLook(settings.clock_tone, settings.clock_font);
                    widgets.SetParallax(settings.clock_parallax);
                }
                if (snow_ok) snow.SetEnabled(settings.snow && !settings.game_mode);
                if (fx_ok) {
                    window_fx.SetMacOsMode(macos, dark);
                    window_fx.SetStyle(settings.window_fx);
                    window_fx.SetFilters(settings.fx_open_close, settings.fx_minimize, settings.fx_maximize, settings.fx_exclude);
                    window_fx.SetSuspended(settings.game_mode);
                }
            };
            apply_look();
            // Automatic updates: GitHub releases, verified with SHA-256, applied by loom-host.
            bool fullscreen_now = false;
            loom::shell::UpdateManager updater;
            const bool updater_ok = updater.Init();
            // Loom's own settings panel (personalization): every change applies live and is saved.
            loom::shell::SettingsWindow settings_window(bar);
            const bool settings_ok = settings_window.Init(bar.CurrentColors(), settings);
            loom::shell::WelcomeWizard welcome;
            const bool welcome_ok = settings_ok && welcome.Init(bar.CurrentColors());
            if (settings_ok) {
                right.on_loom_settings = [&settings_window] { settings_window.Open(); };
                bar.on_open_settings = [&settings_window] { settings_window.Open(); };
                start.on_loom_settings = [&settings_window] { settings_window.Open(); };
                if (quick_ok) quick_menu.on_loom_settings = [&settings_window] { settings_window.Open(); };
                launcher.on_settings = [&settings_window] { settings_window.Open(); };
                if (hub_ok) top_hub.on_open_settings = [&settings_window] { settings_window.Open(); };
                settings_window.shortcut_taken = [&hotkeys](int id) { return hotkeys.Taken(id); };
                settings_window.on_sticker_changed = [&right, &top_hub, right_ok, hub_ok] {
                    if (right_ok) right.ReloadSticker();
                    if (hub_ok) top_hub.ReloadArt();
                };
                settings_window.on_open_widgets = [&widgets, widgets_ok] {
                    if (widgets_ok) widgets.OpenEditor();
                };
                if (widgets_ok) {
                    settings_window.depth_status = [&widgets] { return widgets.DepthStatus(); };
                    settings_window.depth_model_ready = [] { return loom::sys::depth::ModelReady(); };
                    settings_window.on_depth_download = [&widgets] { widgets.DownloadDepthModel(); };
                    settings_window.on_depth_place = [&widgets] { widgets.PlaceClocksInSky(); };
                    settings_window.on_depth_add_clock = [&widgets] { widgets.AddDepthClock(); };
                    widgets.on_depth_status = [&settings_window] { settings_window.OnDepthChanged(); };
                }
                settings_window.on_edit_bar = [&settings_window, &bar] {
                    settings_window.Close();
                    bar.SetEditMode(true);
                };
                if (toasts_ok) {
                    settings_window.on_test_notification = [&toasts] { toasts.PushDemo(); };
                }
                if (carousel_ok) {
                    settings_window.on_open_wallpapers = [&carousel] { carousel.Open(); };
                    carousel.on_dir_changed = [&](const std::wstring& dir) {
                        settings.wallpaper_dir = dir;
                        loom::shell::SaveSettings(settings);
                        settings_window.Sync(settings);
                    };
                }
                settings_window.on_change = [&](const loom::shell::LoomSettings& s) {
                    const bool font_changed = s.ui_font != settings.ui_font;
                    const bool game_changed = s.game_mode != settings.game_mode;
                    const bool taskbar_changed = s.hide_taskbar != settings.hide_taskbar;
                    const bool layout_changed = s.layout != settings.layout;
                    settings = s;
                    if (layout_changed) {
                        // Windows Glass: the bar and the dock swap edges, live.
                        loom::shell::g_flipped = settings.layout == "flipped";
                        bar.ApplyLayout();
                        if (dock_ok) dock.ApplyLayout();
                        if (corner_ok) corner_pill.ApplyLayout();
                    }
                    if (taskbar_changed) {
                        // Live: hide Windows' taskbar now, or give it back now (the dock and
                        // panels follow the work-area change by themselves).
                        if (settings.hide_taskbar && args.find(L"--keep-taskbar") == std::wstring::npos) {
                            taskbar.Hide();
                            loom::core::SetCrashCleanup([] {
                                loom::sys::RestoreFxGuard();
                                loom::sys::TaskbarHider::RestorePending();
                            });
                        } else if (!settings.hide_taskbar) {
                            taskbar.Restore();
                        }
                    }
                    loom::shell::SaveSettings(settings);
                    if (game_changed && osd_ok) osd.OnGameMode(settings.game_mode);
                    if (font_changed) {
                        loom::m3e::TypeEngine::Get().SetMainFamily(loom::core::FromUtf8(settings.ui_font));
                        bar.RequestFrame();
                        if (dock_ok) dock.RequestFrame();
                        if (left_ok) left.RequestFrame();
                        if (right_ok) right.RequestFrame();
                        if (hub_ok) top_hub.RequestFrame();
                        if (carousel_ok) carousel.RequestFrame();
                        if (corner_ok && corner_pill.IsVisible()) corner_pill.RequestFrame();
                        if (osd_ok && osd.IsVisible()) osd.RequestFrame();
                        if (edge_ok && edge.IsVisible()) edge.RequestFrame();
                        if (start_ok && start.IsVisible()) start.RequestFrame();
                        if (launcher_ok && launcher.IsVisible()) launcher.RequestFrame();
                        if (power_ok && power_overlay.IsVisible()) power_overlay.RequestFrame();
                        if (quick_ok && quick_menu.IsVisible()) quick_menu.RequestFrame();
                        if (alt_tab_ok && alt_tab.IsVisible()) alt_tab.RequestFrame();
                        if (picker.IsVisible()) picker.RequestFrame();
                        if (toasts_ok && toasts.IsVisible()) toasts.RequestFrame();
                        if (widgets_ok) widgets.RedrawAll();
                    }
                    if (carousel_ok) carousel.SetDirectory(settings.wallpaper_dir);
                    if (hub_ok) top_hub.SetClock24h(settings.clock_24h);
                    bar.ApplySettings(settings, true);
                    if (dock_ok) {
                        dock.SetEnabled(settings.dock_enabled);
                        dock.SetMonochrome(settings.dock_monochrome);
                        dock.SetPinned(settings.dock_pinned);
                        dock.SetStartIcon(settings.dock_icon);
                        dock.SetStartLeft(settings.dock_start_left);
                    }
                    hotkeys.SetEnabled(loom::shell::kHotkeyLauncher, settings.launcher_hotkey);
                    apply_start(settings.replace_start, settings.replace_alt_tab);
                    apply_tray(settings.tray_enabled);
                    if (edge_ok) edge.SetEnabled(settings.edge_sliders);
                    if (widgets_ok) {
                        widgets.SetClock24h(settings.clock_24h);
                        widgets.SetLyricsEnabled(settings.lyrics);
                    }
                    apply_look();
                    if (updater_ok) {
                        updater.Configure(settings.update_auto, settings.update_auto_install, settings.update_beta, settings.update_skip);
                    }
                };
                settings_window.on_restart = [&restart] {
                    restart = true;
                    // loom-host starts the shell again (with the settings open); without a host,
                    // the shell starts its own replacement on the way out.
                    // This click owns the foreground; the restarted shell would not, and its
                    // reopened settings would land behind every other window. Hand it over.
                    AllowSetForegroundWindow(ASFW_ANY);
                    PostQuitMessage(HostRunning() ? loom::sys::update::kRestartExitCode : 0);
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
                if (welcome_ok) {
                    // Each choice goes through Settings' own path (applied live and saved).
                    welcome.on_apply = [&](const loom::shell::LoomSettings& s) {
                        if (settings_window.on_change) settings_window.on_change(s);
                        settings_window.Sync(settings);
                    };
                    welcome.on_add_depth_clock = [&widgets, widgets_ok] {
                        if (widgets_ok && !widgets.HasBigClock()) widgets.AddDepthClock();
                    };
                    const auto open_wizard = [&welcome, &settings] { welcome.Open(settings); };
                    bar.on_open_welcome = open_wizard;
                    settings_window.on_open_welcome = open_wizard;
                    // Profiles: the whole look to a .loomprofile file and back.
                    const auto screen_size = [] {
                        return std::pair<int, int>{GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
                    };
                    settings_window.on_export_profile = [&settings_window, &settings, &widgets, &osd, widgets_ok, osd_ok, screen_size] {
                        const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
                        const auto [sw, sh] = screen_size();
                        const std::wstring name = es ? L"Mi estilo de Loom" : L"My Loom look";
                        const std::string text = loom::shell::ExportProfile(settings, widgets_ok ? widgets.FileText() : "[]", name, sw, sh);
                        const std::wstring path = loom::shell::SaveProfileDialog(settings_window.Hwnd(), text, name);
                        if (!path.empty() && osd_ok) {
                            osd.ShowStatus(L"upload", es ? L"Estilo guardado" : L"Look saved", std::filesystem::path(path).filename().wstring(),
                                           loom::shell::Osd::Tone::Active, 2200);
                        }
                    };
                    settings_window.on_import_profile = [&settings_window, &settings, &widgets, &osd, widgets_ok, osd_ok, screen_size] {
                        const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
                        std::wstring path;
                        const std::string text = loom::shell::OpenProfileDialog(settings_window.Hwnd(), path);
                        if (path.empty()) return;
                        const auto [sw, sh] = screen_size();
                        loom::shell::ImportedProfile imported;
                        if (!loom::shell::ImportProfile(text, settings, sw, sh, imported)) {
                            if (osd_ok) {
                                osd.ShowStatus(L"error", es ? L"No es un perfil de Loom" : L"Not a Loom profile", std::filesystem::path(path).filename().wstring(),
                                               loom::shell::Osd::Tone::Alert, 2600);
                            }
                            return;
                        }
                        // The look it replaces stays in the profiles folder, to go back to.
                        const std::string before = loom::shell::ExportProfile(settings, widgets_ok ? widgets.FileText() : "[]",
                                                                              es ? L"Mi estilo anterior" : L"My previous look", sw, sh);
                        loom::shell::WriteProfileFile(loom::shell::ProfilesFolder() +
                                                          (es ? L"\\Mi estilo anterior.loomprofile" : L"\\My previous look.loomprofile"),
                                                      before);
                        settings_window.on_change(imported.settings);
                        settings_window.Sync(settings);
                        if (widgets_ok && !imported.widgets_json.empty()) widgets.ReplaceAll(imported.widgets_json);
                        if (osd_ok) {
                            osd.ShowStatus(L"download", es ? L"Estilo cargado" : L"Look loaded",
                                           imported.name.empty() ? std::filesystem::path(path).filename().wstring() : imported.name,
                                           loom::shell::Osd::Tone::Active, 2200);
                        }
                    };
                    if (!settings.setup_done || open_welcome) open_wizard();
                }
            }
            if (updater_ok) {
                updater.Configure(settings.update_auto, settings.update_auto_install, settings.update_beta, settings.update_skip);
                updater.quiet_now = [&] {
                    return !fullscreen_now && !settings.game_mode && !bar.Media().playing;
                };
                updater.on_apply = [] { PostQuitMessage(loom::sys::update::kApplyExitCode); };
                updater.on_skip = [&](const std::wstring& version) {
                    settings.update_skip = version;
                    loom::shell::SaveSettings(settings);
                    if (settings_ok) settings_window.Sync(settings);
                };
                if (settings_ok) {
                    settings_window.SetUpdater(&updater);
                    updater.on_changed = [&settings_window] { settings_window.OnUpdateChanged(); };
                }
                if (toasts_ok) {
                    updater.on_ready = [&toasts](const std::wstring& version, bool by_itself) {
                        const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
                        loom::sys::NotificationItem item;
                        item.id = -7000;
                        item.app_id = L"loom.update";
                        item.app_name = L"LoomDesktop";
                        item.title = (es ? L"Loom " : L"Loom ") + version + (es ? L" está lista" : L" is ready");
                        item.body = by_itself ? (es ? L"Se instalará sola al próximo inicio o cuando no uses el PC. Toca para actualizar ya."
                                                    : L"It installs by itself at the next start or while the PC is idle. Tap to update now.")
                                              : (es ? L"Toca para reiniciar Loom y actualizar (unos 5 segundos)."
                                                    : L"Tap to restart Loom and update (about 5 seconds).");
                        toasts.Push(item);
                    };
                }
            }
            if (toasts_ok) {
                toasts.on_activate = [&right, &settings_window, right_ok, settings_ok](const std::wstring& app_id) {
                    if (app_id == L"loom.update" && settings_ok) settings_window.OpenUpdates();
                    else if (right_ok) right.Open();
                };
                // What loom-host did with the last update, told once.
                if (auto result = loom::sys::update::TakeLastResult()) {
                    const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
                    loom::sys::NotificationItem item;
                    item.id = -7001;
                    item.app_id = L"loom.update";
                    item.app_name = L"LoomDesktop";
                    if (result->ok) {
                        item.title = (es ? L"Loom se actualizó a " : L"Loom was updated to ") + result->to;
                        item.body = es ? L"Toca para ver las novedades y las preferencias de actualización."
                                       : L"Tap to see what's new and the update preferences.";
                    } else {
                        item.title = es ? L"No se pudo actualizar Loom" : L"Loom could not update";
                        item.body = result->error + (es ? L" · Se reintentará más tarde." : L" · It will try again later.");
                    }
                    toasts.Push(item);
                }
            }
            if (left_ok) {
                left.on_tabs_changed = [&](const std::string& order) {
                    settings.left_tabs = order;
                    loom::shell::SaveSettings(settings);
                    if (settings_ok) settings_window.Sync(settings);
                };
            }
            if (widgets_ok) {
                widgets.on_prefs_changed = [&](int shadow, bool grid) {
                    settings.widget_shadow = shadow;
                    settings.widget_grid = grid;
                    loom::shell::SaveSettings(settings);
                    if (settings_ok) settings_window.Sync(settings);
                };
            }
            if (right_ok) {
                right.on_game_mode = [&](bool on) {
                    settings.game_mode = on;
                    loom::shell::SaveSettings(settings);
                    if (settings_ok) settings_window.Sync(settings);
                    if (osd_ok) osd.OnGameMode(on);
                    apply_look();
                };
            }
            bar.on_bar_layout_changed = [&](const std::string& order, const std::string& hidden) {
                settings.bar_order = order;
                settings.bar_hidden = hidden;
                loom::shell::SaveSettings(settings);
                if (settings_ok) settings_window.Sync(settings);
            };
            bar.on_dark_changed = [&](bool dark) {
                settings.dark = dark;
                loom::shell::SaveSettings(settings);
                if (settings_ok) settings_window.Sync(settings);
                if (osd_ok) osd.OnDarkMode(dark);
                apply_look();
            };
            bar.on_wallpaper_seed = [&](uint32_t seed) {
                if (settings_ok) settings_window.SetWallpaperSeed(seed);
            };
            bar.on_theme = [&dock, &left, &right, &picker, &launcher, &settings_window, &osd, &start, &power_overlay, &alt_tab, &corner_pill,
                            &toasts, &window_fx, &edge, &widgets, &top_hub, &carousel, &bar, widgets_ok, dock_ok, hub_ok, carousel_ok, power_ok,
                            alt_tab_ok, corner_ok, toasts_ok, fx_ok, &welcome, welcome_ok, &quick_menu, quick_ok](const loom::m3e::ii::Colors& c) {
                edge.SetColors(c);
                if (widgets_ok) widgets.SetColors(c, bar.IsDark());
                if (hub_ok) top_hub.SetColors(c, bar.IsDark());
                if (carousel_ok) carousel.SetColors(c);
                if (dock_ok) dock.SetColors(c);
                if (power_ok) power_overlay.SetColors(c);
                if (quick_ok) quick_menu.SetColors(c);
                if (alt_tab_ok) alt_tab.SetColors(c);
                if (corner_ok) corner_pill.SetColors(c);
                if (toasts_ok) toasts.SetColors(c, bar.IsDark());
                if (fx_ok) window_fx.SetColors(c);
                left.SetColors(c);
                right.SetColors(c);
                picker.SetColors(c);
                launcher.SetColors(c);
                settings_window.SetColors(c);
                if (welcome_ok) welcome.SetColors(c);
                osd.SetColors(c);
                start.SetColors(c);
            };
            if (start_ok) {
                start.on_open_changed = [&bar, &dock, dock_ok](bool open) {
                    bar.SetStartOpen(open);
                    if (dock_ok) dock.SetStartOpen(open);
                };
            }
            if (dock_ok) {
                // The dock's start button opens Loom's Start (the search when Start is unavailable).
                if (start_ok) {
                    dock.on_apps = [&start] { start.Toggle(); };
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
                dock.on_layout_changed = [&left, &right, left_ok, right_ok] {
                    if (left_ok) left.OnDockLayoutChanged();
                    if (right_ok) right.OnDockLayoutChanged();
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
                if (carousel_ok) {
                    hotkeys.Add(kHotkeyWallpapers, MOD_CONTROL | MOD_WIN | MOD_SHIFT, 'W', L"Ctrl+Win+Shift+W", L"wallpaper carousel",
                                [&carousel] { carousel.Toggle(); });
                }
                hotkeys.Add(kHotkeyDarkMode, MOD_CONTROL | MOD_WIN | MOD_SHIFT, 'D', L"Ctrl+Win+Shift+D", L"dark mode",
                            [&bar] { bar.ToggleDark(); });
                if (start_ok) {
                    // StartBlocker turns a lone Win (without forwarding Win to Windows) or Ctrl+Esc
                    // into a modifier-free 0x97 trigger; these stay registered over full-screen apps.
                    hotkeys.Add(kHotkeyStartWin, 0, loom::sys::StartBlocker::kTriggerVk, L"0x97", L"Loom Start",
                                [&start] { start.Toggle(); }, false, true);
                    hotkeys.Add(kHotkeyStartRecovery, 0, loom::sys::StartBlocker::kRecoverVk, L"0x9C", L"Loom Start",
                                [&start, &pending_overlay, &recovery_seq, &start_blocker] {
                                    const HWND overlay = pending_overlay;
                                    pending_overlay = nullptr;
                                    if (overlay && overlay == GetForegroundWindow() && start_blocker.ReplacesStart() &&
                                        recovery_seq == start_blocker.TapSequence())
                                        start.Recover();
                                }, false, true);
                    hotkeys.Add(kHotkeyStartCtrlEsc, MOD_CONTROL, loom::sys::StartBlocker::kTriggerVk, L"Ctrl+0x97", L"Loom Start",
                                [&start] { start.Toggle(); }, false, true);
                }
                if (launcher_ok) {
                    // Win+Q / Win+S intercepted cleanly so Windows Search never pops up over Loom.
                    hotkeys.Add(kHotkeySearchWin, 0, loom::sys::StartBlocker::kSearchTriggerVk, L"Win+Q / Win+S", L"Loom Search",
                                [&launcher] { launcher.Toggle(); }, false, true);
                }
                // Windows' own panels, opened by Loom's instead (registered off; apply_start enables them).
                if (right_ok) {
                    hotkeys.Add(kHotkeyPanelWin, 0, loom::sys::StartBlocker::kPanelTriggerVk, L"Win+A / Win+N", L"Loom panel",
                                [&right] { right.Toggle(); }, false, true);
                }
                if (hub_ok) {
                    hotkeys.Add(kHotkeyWidgetsWin, 0, loom::sys::StartBlocker::kWidgetsTriggerVk, L"Win+W", L"Loom dashboard",
                                [&top_hub] { top_hub.Toggle(loom::shell::TopHub::Tab::Dashboard); }, false, true);
                }
                if (launcher_ok) {
                    hotkeys.Add(kHotkeyRunWin, 0, loom::sys::StartBlocker::kRunTriggerVk, L"Win+R", L"Loom Run",
                                [&launcher] { launcher.OpenWithText(L"$"); }, false, true);
                }
                if (quick_ok) {
                    hotkeys.Add(kHotkeyQuickLinkWin, 0, loom::sys::StartBlocker::kQuickLinkTriggerVk, L"Win+X", L"Loom quick links",
                                [&quick_menu] { quick_menu.Toggle(); }, false, true);
                }
                if (left_ok) {
                    hotkeys.Add(kHotkeyClipboardWin, 0, loom::sys::StartBlocker::kClipboardTriggerVk, L"Win+V", L"Loom clipboard",
                                [&left] { left.ToggleClipboard(); }, false, true);
                    hotkeys.Add(kHotkeyAiWin, 0, loom::sys::StartBlocker::kAiTriggerVk, L"Win+C", L"Loom AI", [&left] { left.Toggle(); }, false,
                                true);
                }
                if (corner_ok) {
                    corner_pill.on_language_changed = [&osd, osd_ok](const std::wstring& code, const std::wstring& name) {
                        if (osd_ok) osd.ShowStatus(L"keyboard", name, code, loom::shell::Osd::Tone::Active, 1900);
                    };
                    // Win+Space cycles keyboard layout cleanly via Loom OSD instead of Windows' flyout.
                    hotkeys.Add(kHotkeyLangWin, 0, loom::sys::StartBlocker::kLangTriggerVk, L"Win+Space", L"keyboard layout",
                                [&corner_pill] { corner_pill.CycleLanguage(); }, false, true);
                }
                if (alt_tab_ok) {
                    // Alt+Tab / Alt+Shift+Tab trigger (0x9A) ONLY grants WM_HOTKEY kernel foreground rights
                    // without double-stepping; Open/Step/Commit flow in strict FIFO order over PostMessageW.
                    hotkeys.Add(kHotkeyAltTab, 0, loom::sys::StartBlocker::kAltTabTriggerVk, L"Alt+Tab", L"window switcher",
                                [&alt_tab] { alt_tab.GrantForeground(); }, false, true);
                    hotkeys.Add(kHotkeyAltTabAlt, MOD_ALT, loom::sys::StartBlocker::kAltTabTriggerVk, L"Alt+Tab", L"window switcher",
                                [&alt_tab] { alt_tab.GrantForeground(); }, false, true);
                    hotkeys.Add(kHotkeyAltTabShift, MOD_SHIFT, loom::sys::StartBlocker::kAltTabTriggerVk, L"Alt+Shift+Tab", L"window switcher",
                                [&alt_tab] { alt_tab.GrantForeground(); }, false, true);
                    hotkeys.Add(kHotkeyAltTabAltShift, MOD_ALT | MOD_SHIFT, loom::sys::StartBlocker::kAltTabTriggerVk, L"Alt+Shift+Tab",
                                L"window switcher", [&alt_tab] { alt_tab.GrantForeground(); }, false, true);
                }
                if (power_ok) {
                    // Desktop Alt+F4 trigger (0x98, with or without Alt still held at injection time).
                    hotkeys.Add(kHotkeyPowerOverlay, 0, loom::sys::StartBlocker::kPowerTriggerVk, L"Alt+F4 (Desktop)", L"power options",
                                [&power_overlay] { power_overlay.Toggle(); }, true, true);
                    hotkeys.Add(kHotkeyPowerOverlayAlt, MOD_ALT, loom::sys::StartBlocker::kPowerTriggerVk, L"Alt+F4 (Desktop)", L"power options",
                                [&power_overlay] { power_overlay.Toggle(); }, true, true);
                }
            }
            apply_start(settings.replace_start, settings.replace_alt_tab);
            // A delayed foreground event is never a second Win tap. Grant focus
            // separately and check the actual overlay again at delivery time.
            ULONGLONG last_replace = 0;
            bar.on_foreground = [&dock, &start, &start_blocker, &last_replace, &pending_overlay, &recovery_seq, &hotkeys, &widgets,
                                 &corner_pill, &alt_tab, &window_fx, dock_ok, start_ok, widgets_ok, corner_ok,
                                 alt_tab_ok, fx_ok](const loom::sys::ActiveWindowInfo& info) {
                if (start_ok && info.start_overlay && info.overlay_hwnd == GetForegroundWindow() &&
                    start_blocker.ReplacesStart() && (!info.search_overlay || !start_blocker.RecentWinCombo())) {
                    const auto now = GetTickCount64();
                    if (!last_replace || now - last_replace >= 100) {
                        last_replace = now;
                        if (hotkeys.Registered(loom::shell::kHotkeyStartRecovery)) {
                            recovery_seq = start_blocker.TapSequence();
                            loom::core::LogInfo(L"Start recovery, tap sequence " + std::to_wstring(recovery_seq));
                            pending_overlay = info.overlay_hwnd;
                            start_blocker.RecoverStart();
                        } else {
                            start.Recover();
                        }
                    }
                }
                if (dock_ok) dock.SetForeground(info);
                if (widgets_ok) widgets.OnForeground(info);
                if (corner_ok) corner_pill.SetForegroundHwnd(info.hwnd);
                if (alt_tab_ok) alt_tab.NoteForeground(info.hwnd);
                if (fx_ok) window_fx.NoteForeground(info.hwnd);
            };
            bar.on_fullscreen = [&dock, &hotkeys, &edge, &snow, &corner_pill, &toasts, &window_fx, &settings, dock_ok, edge_ok, snow_ok,
                                 corner_ok, toasts_ok, fx_ok, &fullscreen_now](bool hidden) {
                fullscreen_now = hidden;
                if (snow_ok) snow.SetSuspended(hidden);
                if (dock_ok) dock.SetFullscreenHidden(hidden);
                if (corner_ok) corner_pill.SetFullscreenHidden(hidden);
                if (toasts_ok) toasts.SetFullscreenHidden(hidden);
                if (fx_ok) window_fx.SetSuspended(hidden || settings.game_mode);
                if (edge_ok) edge.SetSuspended(hidden);
                hotkeys.SetSuspended(hidden);
            };
            bar.CheckFullscreenNow();
            if (corner_ok) corner_pill.SetForegroundHwnd(GetForegroundWindow());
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
            bar.on_open_settings = nullptr;
            bar.on_open_welcome = nullptr;
            bar.on_open_search = nullptr;
            bar.on_open_wallpapers = nullptr;
            bar.on_show_desktop = nullptr;
            bar.on_top_hub = nullptr;
            bar.on_audio = nullptr;
            bar.on_network = nullptr;
            bar.on_battery = nullptr;
            right.on_radio = nullptr;
            bar.on_brightness_step = nullptr;
            bar.on_dark_changed = nullptr;
            bar.on_bar_layout_changed = nullptr;
            bar.on_volume_wheel = nullptr;
            bar.on_wallpaper_seed = nullptr;
            bar.on_media = nullptr;
            bar.on_resources = nullptr;
            bar.on_notifications = nullptr;
            toasts.on_activate = nullptr;
            right.on_game_mode = nullptr;
            start.on_open_changed = nullptr;
            start.on_power_overlay = nullptr;
            snow.dock_ledge = nullptr;
            window_fx.dock_icon_rect = nullptr;
            window_fx.dock_icon_pixels = nullptr;
            window_fx.on_dock_bounce = nullptr;
            updater.on_changed = nullptr;
            updater.on_ready = nullptr;
            updater.on_apply = nullptr;
            updater.on_skip = nullptr;
            updater.quiet_now = nullptr;
            corner_pill.on_language_changed = nullptr;
            left.on_tabs_changed = nullptr;
            widgets.on_prefs_changed = nullptr;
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
    if (code == loom::sys::update::kApplyExitCode && !HostRunning()) {
        // Started without loom-host: start it; it applies the pending update before the shell.
        const std::wstring host = ExeDirectory() + L"\\loom-host.exe";
        std::wstring command = L"\"" + host + L"\"";
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(host.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        code = 0;
    }
    if (restart && code != loom::sys::update::kRestartExitCode) {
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
