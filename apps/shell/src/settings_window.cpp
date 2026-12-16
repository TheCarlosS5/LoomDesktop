#include "settings_window.h"
#include "presets.h"
#include "start_icons.h"
#include "tones.h"

#include "loom/m3e/render/gpu.h"

#include "loom/core/log.h"
#include "loom/sys/secrets.h"
#include "loom/sys/system_info.h"
#include "loom/sys/updater.h"

#include "loom_version.h"

#include <shellscalingapi.h>
#include <windowsx.h>
#include <shobjidl.h>

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <filesystem>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

// Compact M3E settings layout: sleek navigation rail, scannable controls, live crDroid font tiles.
constexpr float kElev = iis::sizes::kElevationMargin;
constexpr float kWinW = 860.0f;
constexpr float kWinH = 590.0f;
constexpr float kRadius = iis::rounding::kLarge;
constexpr float kHeaderH = 52.0f;
constexpr float kRailW = 84.0f;
constexpr float kRailItemH = 56.0f;
constexpr float kBodyMaxW = 700.0f;
constexpr float kChoiceH = 31.0f;
constexpr float kSwatch = 30.0f;

// Control keys
constexpr int kChoiceMode = 1, kChoiceSource = 2, kChoiceVariant = 3, kChoiceContrast = 4, kChoiceTone = 5;
constexpr int kChoiceUiScale = 6, kChoiceLeftW = 7, kChoiceRightW = 8, kChoiceDockSize = 9, kChoiceSeason = 70;
constexpr int kChoicePreset = 71, kChoiceBarStyle = 72, kChoiceBarTransp = 73, kChoiceBarCenter = 74, kChoiceWindowFx = 75, kChoiceWidgetShadow = 76, kChoiceNotifPos = 77;
constexpr int kSwClock = 10, kSwCorners = 11, kSwUtil = 12, kSwTray = 13, kSwTrayMono = 14, kSwEdge = 15, kSwLyrics = 16, kSwSnow = 17;
constexpr int kSwDock = 20, kSwDockMono = 21, kSwDockPin = 22, kSwDockStartLeft = 23, kSwDockMagnify = 24, kSwCornerPill = 25, kSwWidgetGrid = 26, kSwNotif = 27;

// Percent steps offered for sizes & bar transparency.
constexpr int kUiScales[] = {80, 90, 100, 110, 125, 150};
constexpr int kPanelWidths[] = {80, 90, 100, 115, 130};
constexpr int kDockSizes[] = {70, 85, 100, 115, 130, 150};
constexpr int kBarTransps[] = {0, 15, 30, 50, 70};
constexpr const char* kSeasons[] = {"auto", "christmas", "none"};
constexpr const char* kWindowFxIds[] = {"android", "macos", "m3e", "hypr", "none"};

template <size_t N>
int IndexOf(const int (&steps)[N], int value) {
    int best = 0;
    for (size_t i = 0; i < N; ++i) {
        if (std::abs(steps[i] - value) < std::abs(steps[best] - value)) best = static_cast<int>(i);
    }
    return best;
}

constexpr int kSwTaskbar = 30, kSwHotkey = 31, kSwStart = 32, kSwGameMode = 33, kSwAltTab = 34;
constexpr int kSwShellKeys = 106, kSwClockDepth = 107, kSwClockParallax = 108;
constexpr int kChoiceDepthCover = 78, kChoiceClockTone = 79, kChoiceClockFont = 80, kChoiceIconShape = 81;
constexpr int kLinkDepth = 120, kLinkWelcome = 125, kLinkProfile = 130;
constexpr int kDepthCovers[] = {15, 30, 50};
constexpr int kLinkSystem = 40, kLinkAbout = 50, kLinkExtras = 60, kLinkWallpaper = 80, kLinkBar = 90, kLinkSticker = 95, kLinkNotifTest = 98;
constexpr int kSwUpdAuto = 100, kSwUpdInstall = 101, kSwUpdBeta = 102, kSwFxOpen = 103, kSwFxMin = 104, kSwFxMax = 105;
constexpr int kLinkUpdate = 110;  // 110..119: the Updates page's buttons (see update_actions_)
enum UpdateAction { kUpdCheck, kUpdDownload, kUpdInstall, kUpdNotes, kUpdSkip, kUpdCancel, kUpdAllReleases };
constexpr int kUpdatesPage = 5;

bool StartAllBackDetected() {
    static const bool found = [] {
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
            if (GetFileAttributesW((std::wstring(buf) + L"\\StartAllBack\\StartAllBackX64.dll").c_str()) != INVALID_FILE_ATTRIBUTES)
                return true;
        }
        if (GetEnvironmentVariableW(L"ProgramFiles", buf, static_cast<DWORD>(std::size(buf)))) {
            if (GetFileAttributesW((std::wstring(buf) + L"\\StartAllBack\\StartAllBackX64.dll").c_str()) != INVALID_FILE_ATTRIBUTES)
                return true;
        }
        return false;
    }();
    return found;
}

struct FontChoice {
    const char* id;
    const wchar_t* family;
    const wchar_t* label;
};
constexpr FontChoice kUiFonts[] = {
    {"Google Sans Flex", L"Google Sans Flex", L"Google Sans"},
    {"Poppins", L"Poppins", L"Poppins"},
    {"Nunito", L"Nunito", L"Nunito"},
    {"Rubik", L"Rubik", L"Rubik"},
    {"Comfortaa", L"Comfortaa", L"Comfortaa"},
    {"Exo 2", L"Exo 2", L"Exo 2"},
    {"Quicksand", L"Quicksand", L"Quicksand"},
    {"Plus Jakarta Sans", L"Plus Jakarta Sans", L"Jakarta Sans"},
    {"Space Grotesk", L"Space Grotesk", L"Space Grotesk"},
    {"JetBrains Mono", L"JetBrains Mono", L"JetBrains Mono"},
    {"Segoe UI Variable Text", L"Segoe UI Variable Text", L"Segoe UI"},
};

constexpr uint32_t kPresets[] = {0xFF6750A4, 0xFF1E88E5, 0xFF00ACC1, 0xFF00897B, 0xFF43A047, 0xFF9E9D24,
                                 0xFFFBC02D, 0xFFF4511E, 0xFFE53935, 0xFFD81B60, 0xFF6D4C41, 0xFF607D8B};

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
std::wstring T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float Center(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }
float MidX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }

ColorRgba FromArgb(uint32_t argb) {
    return ColorRgba{((argb >> 16) & 0xFF) / 255.0f, ((argb >> 8) & 0xFF) / 255.0f, (argb & 0xFF) / 255.0f, 1.0f};
}

struct PageDef {
    const wchar_t* icon;
    const wchar_t* en;
    const wchar_t* es;
};
constexpr PageDef kPages[] = {
    {L"palette", L"Style", L"Estilo"},
    {L"toolbar", L"Bar", L"Barra"},
    {L"dock_to_bottom", L"Dock", L"Dock"},
    {L"auto_awesome", L"Extras", L"Extras"},
    {L"tune", L"System", L"Sistema"},
    {L"system_update_alt", L"Updates", L"Actualizar"},
    {L"info", L"About", L"Acerca de"},
};
constexpr int kPageCount = static_cast<int>(std::size(kPages));

std::filesystem::path DocsFile(const wchar_t* name) {
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    // build\<preset>\loom-shell.exe -> repo\docs\<name>
    const auto path = std::filesystem::path(exe).parent_path().parent_path().parent_path() / L"docs" / name;
    std::error_code ec;
    return std::filesystem::exists(path, ec) ? path : std::filesystem::path();
}

} // namespace

SettingsWindow::SettingsWindow(IiBar& bar) : bar_(bar) {}

bool SettingsWindow::Init(const iis::Colors& colors, const LoomSettings& settings) {
    colors_ = colors;
    settings_ = settings;
    wallpaper_seed_ = bar_.WallpaperSeed();
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = 96, dpi_y = 96;
    dpi = loom::m3e::LoomDpiForMonitor(monitor);
    (void)dpi_y;
    WindowOptions opts;
    opts.no_activate = false;
    opts.topmost = false;  // a window like any other: the user may switch to the wallpaper picker
    return Create(L"LoomDesktop Settings", 0, 0, 1, 1, dpi, opts);
}

void SettingsWindow::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void SettingsWindow::SetWallpaperSeed(uint32_t seed) {
    wallpaper_seed_ = seed;
    if (IsVisible()) RequestFrame();
}

void SettingsWindow::Sync(const LoomSettings& settings) {
    settings_ = settings;
    if (IsVisible()) RequestFrame();
}

void SettingsWindow::Toggle() {
    open_ ? Close() : Open();
}

void SettingsWindow::Open() {
    if (open_) {
        ShowActivated();
        return;
    }
    open_ = true;
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const float s = DpiScale();
    const int work_w = mi.rcWork.right - mi.rcWork.left, work_h = mi.rcWork.bottom - mi.rcWork.top;
    const int w = std::min(static_cast<int>(std::ceil((kWinW + kElev * 2) * s)), work_w);
    const int h = std::min(static_cast<int>(std::ceil((kWinH + kElev * 2) * s)), work_h);
    SetBounds(mi.rcWork.left + (work_w - w) / 2, mi.rcWork.top + (work_h - h) / 2, w, h);
    switch_anim_.clear();  // switches appear in their state, no slide on open
    rail_y_.Snap(static_cast<float>(page_) * kRailItemH);
    reveal_.SetTarget(1.0f);
    ShowActivated();
    RequestFrame();
}

void SettingsWindow::Close() {
    if (!open_) return;
    open_ = false;
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

void SettingsWindow::SetPage(int page) {
    page_ = std::clamp(page, 0, kPageCount - 1);
    rail_y_.SetTarget(static_cast<float>(page_) * kRailItemH);
    scroll_.Snap(0.0f);
    switch_anim_.clear();
    RequestFrame();
}

void SettingsWindow::Change(const std::function<void(LoomSettings&)>& edit) {
    edit(settings_);
    if (on_change) on_change(settings_);
    RequestFrame();
}

bool SettingsWindow::OnTick(float dt) {
    bool active = false;
    for (SpringValue* s : {&reveal_, &rail_y_, &scroll_}) active |= s->Step(dt);
    for (auto& [key, spring] : switch_anim_) active |= spring.Step(dt);
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return active;
}

bool SettingsWindow::OnMessage(UINT msg, WPARAM, LPARAM lp, LRESULT& result) {
    switch (msg) {
        case WM_CLOSE:
            Close();
            result = 0;
            return true;
        case WM_NCHITTEST: {
            // The header drags the window (it has no system frame).
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(Hwnd(), &pt);
            const float s = DpiScale();
            const float x = pt.x / s, y = pt.y / s;
            if (Contains(header_, x, y)) {
                const Hot* hot = HitTest(x, y);
                if (!hot || hot->id != HotId::Close) {
                    result = HTCAPTION;
                    return true;
                }
            }
            return false;
        }
        default:
            return false;
    }
}

// --------------------------------------------------------------------------------------
// input

const SettingsWindow::Hot* SettingsWindow::HitTest(float x, float y) const {
    for (auto it = hots_.rbegin(); it != hots_.rend(); ++it) {
        if (Contains(it->rect, x, y)) return &*it;
    }
    return nullptr;
}

void SettingsWindow::OnPointerMove(float x, float y) {
    const Hot* hot = HitTest(x, y);
    const Hot next = hot ? *hot : Hot{};
    if (next.id != hover_.id || next.a != hover_.a || next.b != hover_.b) {
        hover_ = next;
        RequestFrame();
    }
}

void SettingsWindow::OnPointerLeave() {
    hover_ = Hot{};
    RequestFrame();
}

void SettingsWindow::OnPointerDown(PointerButton, float x, float y) {
    const Hot* hot = HitTest(x, y);
    pressed_ = hot ? *hot : Hot{};
    RequestFrame();
}

void SettingsWindow::OnPointerUp(PointerButton button, float x, float y) {
    const Hot* hot = HitTest(x, y);
    const Hot pressed = pressed_;
    pressed_ = Hot{};
    RequestFrame();
    if (button != PointerButton::Left || !hot || hot->id != pressed.id || hot->a != pressed.a || hot->b != pressed.b) return;

    switch (hot->id) {
        case HotId::Close:
            Close();
            break;
        case HotId::Page:
            SetPage(hot->a);
            break;
        case HotId::Switch: {
            const int key = hot->a;
            Change([key](LoomSettings& s) {
                switch (key) {
                    case kSwClock: s.clock_24h = !s.clock_24h; break;
                    case kSwCorners: s.screen_corners = !s.screen_corners; break;
                    case kSwUtil: s.utility_buttons = !s.utility_buttons; break;
                    case kSwTray: s.tray_enabled = !s.tray_enabled; break;
                    case kSwTrayMono: s.tray_monochrome = !s.tray_monochrome; break;
                    case kSwEdge: s.edge_sliders = !s.edge_sliders; break;
                    case kSwLyrics: s.lyrics = !s.lyrics; break;
                    case kSwDock: s.dock_enabled = !s.dock_enabled; break;
                    case kSwDockMono: s.dock_monochrome = !s.dock_monochrome; break;
                    case kSwDockPin: s.dock_pinned = !s.dock_pinned; break;
                    case kSwDockStartLeft: s.dock_start_left = !s.dock_start_left; break;
                    case kSwTaskbar: s.hide_taskbar = !s.hide_taskbar; break;
                    case kSwHotkey: s.launcher_hotkey = !s.launcher_hotkey; break;
                    case kSwStart: s.replace_start = !s.replace_start; break;
                    case kSwShellKeys: s.win_shell_keys = !s.win_shell_keys; break;
                    case kSwClockDepth: s.clock_depth = !s.clock_depth; break;
                    case kSwClockParallax: s.clock_parallax = !s.clock_parallax; break;
                    case kSwAltTab: s.replace_alt_tab = !s.replace_alt_tab; break;
                    case kSwGameMode: s.game_mode = !s.game_mode; break;
                    case kSwDockMagnify: s.dock_magnify = !s.dock_magnify; break;
                    case kSwCornerPill: s.corner_pill = !s.corner_pill; break;
                    case kSwWidgetGrid: s.widget_grid = !s.widget_grid; break;
                    case kSwNotif: s.notifications_enabled = !s.notifications_enabled; break;
                    case kSwSnow: s.snow = !s.snow; break;
                    case kSwUpdAuto: s.update_auto = !s.update_auto; break;
                    case kSwUpdInstall: s.update_auto_install = !s.update_auto_install; break;
                    case kSwUpdBeta: s.update_beta = !s.update_beta; break;
                    case kSwFxOpen: s.fx_open_close = !s.fx_open_close; break;
                    case kSwFxMin: s.fx_minimize = !s.fx_minimize; break;
                    case kSwFxMax: s.fx_maximize = !s.fx_maximize; break;
                    default: break;
                }
            });
            break;
        }
        case HotId::Choice: {
            const int key = hot->a, index = hot->b;
            if (key == kChoiceTone) {
                ChooseTone(index);
                break;
            }
            if (key == kChoiceUiScale) {
                // Every window takes its scale when created: Loom restarts to apply it.
                const int value = kUiScales[std::clamp(index, 0, static_cast<int>(std::size(kUiScales)) - 1)];
                if (value == settings_.ui_scale) break;
                Change([value](LoomSettings& s) { s.ui_scale = value; });
                if (on_restart) on_restart();
                break;
            }
            Change([key, index](LoomSettings& s) {
                switch (key) {
                    case kChoiceMode: s.dark = index == 0; break;
                    case kChoiceSource: s.wallpaper_color = index == 0; break;
                    case kChoiceVariant: s.variant = static_cast<SchemeVariant>(index); break;
                    case kChoiceContrast: s.contrast = index; break;
                    case kChoiceLeftW: s.left_panel = kPanelWidths[std::clamp(index, 0, 4)]; break;
                    case kChoiceRightW: s.right_panel = kPanelWidths[std::clamp(index, 0, 4)]; break;
                    case kChoiceDockSize: s.dock_size = kDockSizes[std::clamp(index, 0, 5)]; break;
                    case kChoiceSeason: s.season = kSeasons[std::clamp(index, 0, 2)]; break;
                    case kChoicePreset:
                        ApplyLookPreset(s, static_cast<LookPreset>(std::clamp(index, 0, kLookPresetCount - 1)));
                        break;
                    case kChoiceBarStyle: s.bar_style = std::clamp(index, 0, 2); break;
                    case kChoiceBarTransp: s.bar_transparency = kBarTransps[std::clamp(index, 0, 4)]; break;
                    case kChoiceBarCenter: s.bar_center_mode = std::clamp(index, 0, 1); break;
                    case kChoiceWindowFx: s.window_fx = kWindowFxIds[std::clamp(index, 0, 4)]; break;
                    case kChoiceWidgetShadow: s.widget_shadow = std::clamp(index, 0, 3); break;
                    case kChoiceDepthCover: s.depth_cover = kDepthCovers[std::clamp(index, 0, 2)]; break;
                    case kChoiceClockTone: s.clock_tone = std::clamp(index, 0, 2); break;
                    case kChoiceIconShape: s.dock_icon_shape = std::clamp(index, 0, 3); break;
                    case kChoiceClockFont: s.clock_font = std::clamp(index, 0, kClockFontCount - 1); break;
                    case kChoiceNotifPos: s.notifications_pos = std::clamp(index, 0, 2); break;
                    default: break;
                }
            });
            break;
        }
        case HotId::StartIcon: {
            const int index = hot->b;
            Change([index](LoomSettings& s) {
                if (index >= 0 && index < static_cast<int>(StartIcons().size())) s.dock_icon = StartIcons()[static_cast<size_t>(index)].id;
            });
            break;
        }
        case HotId::Swatch: {
            const int index = hot->b;
            Change([index](LoomSettings& s) {
                if (index == 0) {
                    s.wallpaper_color = true;
                } else {
                    s.wallpaper_color = false;
                    s.accent = kPresets[index - 1];
                }
            });
            break;
        }
        case HotId::Link:
            RunLink(hot->a);
            break;
        case HotId::Sticker:
            ChooseSticker(hot->b);
            break;
        case HotId::FontTile: {
            const int index = hot->b;
            if (index >= 0 && index < static_cast<int>(std::size(kUiFonts))) {
                const std::string id = kUiFonts[index].id;
                Change([id](LoomSettings& s) { s.ui_font = id; });
            }
            break;
        }
        default:
            break;
    }
}

void SettingsWindow::OnWheel(float delta, float x, float y) {
    if (!Contains(page_rect_, x, y)) return;
    const float overflow = std::max(0.0f, content_h_ - (page_rect_.bottom - page_rect_.top));
    scroll_.SetTarget(std::clamp(scroll_.target - delta * 80.0f, 0.0f, overflow));
    RequestFrame();
}

void SettingsWindow::OnKeyDown(UINT vk) {
    if (!open_) return;
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (vk == VK_ESCAPE) {
        Close();
    } else if (ctrl && (vk == VK_NEXT || vk == VK_TAB)) {
        SetPage((page_ + 1) % kPageCount);
    } else if (ctrl && vk == VK_PRIOR) {
        SetPage((page_ + kPageCount - 1) % kPageCount);
    } else if (vk == VK_DOWN || vk == VK_UP) {
        const float overflow = std::max(0.0f, content_h_ - (page_rect_.bottom - page_rect_.top));
        scroll_.SetTarget(std::clamp(scroll_.target + (vk == VK_DOWN ? 60.0f : -60.0f), 0.0f, overflow));
        RequestFrame();
    }
}

void SettingsWindow::RunLink(int key) {
    switch (key) {
        case kLinkSystem + 0: sys::LaunchShell(L"ms-settings:"); break;
        case kLinkSystem + 1: sys::LaunchShell(L"ms-settings:personalization-background"); break;
        case kLinkSystem + 2: sys::LaunchShell(L"ms-settings:colors"); break;
        case kLinkSystem + 3:
            sys::LaunchShell(std::filesystem::path(sys::LoomDataPath(L"settings.json")).parent_path().c_str());
            break;
        case kLinkAbout + 0:
            if (auto f = DocsFile(L"GUIA.md"); !f.empty()) sys::LaunchShell(f.c_str());
            break;
        case kLinkAbout + 1:
            if (auto f = DocsFile(L"BITACORA.md"); !f.empty()) sys::LaunchShell(f.c_str());
            break;
        case kLinkAbout + 2: sys::LaunchShell(L"https://github.com/end-4/dots-hyprland"); break;
        case kLinkExtras + 0:
            if (on_open_widgets) {
                Close();
                on_open_widgets();
            }
            break;
        case kLinkProfile + 0:
            if (on_export_profile) on_export_profile();
            break;
        case kLinkProfile + 1:
            if (on_import_profile) on_import_profile();
            break;
        case kLinkWelcome:
            if (on_open_welcome) {
                Close();
                on_open_welcome();
            }
            break;
        case kLinkDepth + 0:
            if (on_depth_add_clock) {
                Close();
                on_depth_add_clock();
            }
            break;
        case kLinkDepth + 1:
            if (on_depth_place) on_depth_place();
            break;
        case kLinkDepth + 2:
            if (on_depth_download) on_depth_download();
            break;
        case kLinkNotifTest + 0:
            if (on_test_notification) on_test_notification();
            break;
        case kLinkWallpaper + 0: {
            Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
            if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
                DWORD opts = 0;
                if (SUCCEEDED(dialog->GetOptions(&opts))) dialog->SetOptions(opts | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST);
                dialog->SetTitle(T(L"Choose wallpapers folder", L"Elige la carpeta de fondos").c_str());
                Microsoft::WRL::ComPtr<IShellItem> item;
                PWSTR path = nullptr;
                if (SUCCEEDED(dialog->Show(Hwnd())) && SUCCEEDED(dialog->GetResult(&item)) &&
                    SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                    const std::wstring dir = path;
                    CoTaskMemFree(path);
                    Change([dir](LoomSettings& s) { s.wallpaper_dir = dir; });
                }
            }
            SetForegroundWindow(Hwnd());
            break;
        }
        case kLinkWallpaper + 1:
            if (on_open_wallpapers) {
                Close();
                on_open_wallpapers();
            }
            break;
        case kLinkBar + 0:
            if (on_edit_bar) on_edit_bar();
            break;
        case kLinkBar + 1:
            Change([](LoomSettings& s) {
                s.bar_order = "left,media,workspaces,clock,right";
                s.bar_hidden.clear();
            });
            break;
        case kLinkSticker + 0:
            ChooseSticker(1);
            break;
        case kLinkSticker + 1:
            ChooseSticker(0);
            break;
        default:
            if (key >= kLinkUpdate && key < kLinkUpdate + static_cast<int>(update_actions_.size())) {
                RunUpdateAction(update_actions_[key - kLinkUpdate]);
            }
            break;
    }
}

// --------------------------------------------------------------------------------------
// drawing: controls

float SettingsWindow::Section(Painter& p, float y, const wchar_t* icon, const std::wstring& title) {
    p.Icon(icon, body_.left + 9.0f, y + 12.0f, 18.0f, colors_.primary, 1.0f);
    p.Text(title, D2D1::RectF(body_.left + 26.0f, y, body_.right, y + 24.0f), colors_.on_layer1, Font(iis::font_size::kSmall, 600.0f));
    return y + 28.0f;
}

float SettingsWindow::SwitchRow(Painter& p, float y, int key, const std::wstring& label, const std::wstring& sub, bool on,
                                bool enabled) {
    const float h = sub.empty() ? 38.0f : 48.0f;
    const D2D1_RECT_F row = D2D1::RectF(body_.left - 8.0f, y, body_.right + 8.0f, y + h);
    if (enabled && IsHover(HotId::Switch, key)) p.FillRoundRect(row, iis::rounding::kSmall, colors_.layer1_hover);

    // Compact M3 switch: 44x24 track; thumb grows from 12 to 18 when on.
    auto [it, inserted] = switch_anim_.try_emplace(key, on ? 1.0f : 0.0f, iis::motion::kElementMoveFast, 0.002f);
    if (it->second.target != (on ? 1.0f : 0.0f)) it->second.SetTarget(on ? 1.0f : 0.0f);
    const float t = std::clamp(it->second.value, 0.0f, 1.0f);
    const D2D1_RECT_F track = D2D1::RectF(row.right - 8.0f - 44.0f, Center(row) - 12.0f, row.right - 8.0f, Center(row) + 12.0f);

    p.PushOpacity(enabled ? 1.0f : 0.4f);
    const float text_right = track.left - 14.0f;
    if (sub.empty()) {
        p.Text(label, D2D1::RectF(body_.left, row.top, text_right, row.bottom), colors_.on_layer1, Font(iis::font_size::kSmallie, 500.0f));
    } else {
        p.Text(label, D2D1::RectF(body_.left, row.top + 6.0f, text_right, row.top + 24.0f), colors_.on_layer1, Font(iis::font_size::kSmallie, 500.0f));
        p.Text(sub, D2D1::RectF(body_.left, row.top + 24.0f, text_right, row.bottom - 5.0f), colors_.subtext, Font(11.5f));
    }
    if (settings_.IsMacOs()) {
        // Authentic iOS / macOS green toggle switch with pure white floating thumb.
        const ColorRgba ios_green{0.204f, 0.780f, 0.349f, 1.0f};
        const ColorRgba off_bg = settings_.dark ? ColorRgba{1.0f, 1.0f, 1.0f, 0.20f} : ColorRgba{0.0f, 0.0f, 0.0f, 0.16f};
        p.FillRoundRect(track, iis::rounding::kFull, ColorRgba::Lerp(off_bg, ios_green, t));
        const float cx = track.left + 12.0f + (44.0f - 24.0f) * t;
        p.FillCircle(cx, Center(track) + 0.8f, 9.5f, ColorRgba{0.0f, 0.0f, 0.0f, 0.22f});
        p.FillCircle(cx, Center(track), 9.5f, ColorRgba{1.0f, 1.0f, 1.0f, 1.0f});
    } else {
        p.FillRoundRect(track, iis::rounding::kFull, ColorRgba::Lerp(colors_.layer2, colors_.primary, t));
        if (t < 0.99f) p.StrokeRoundRect(Inset(track, 1.0f, 1.0f), iis::rounding::kFull, colors_.subtext.WithAlpha(1.0f - t), 1.5f);
        const float r = 6.0f + 3.0f * t;
        const float cx = track.left + 12.0f + (44.0f - 24.0f) * t;
        p.FillCircle(cx, Center(track), r, ColorRgba::Lerp(colors_.subtext, colors_.on_primary, t));
        if (t > 0.5f) p.Icon(L"check", cx, Center(track), 13.0f, colors_.primary.WithAlpha((t - 0.5f) * 2.0f));
    }
    p.PopLayer();

    if (enabled) hots_.push_back({row, HotId::Switch, key, 0});
    return y + h + 1.0f;
}

float SettingsWindow::Choices(Painter& p, float y, int key, const std::vector<Option>& options, int selected) {
    const FontSpec f = Font(iis::font_size::kSmallie, 500.0f);
    float x = body_.left;
    for (size_t i = 0; i < options.size(); ++i) {
        const Option& o = options[i];
        const float w = 24.0f + (o.icon ? 22.0f : 0.0f) + Painter::TextWidth(o.label, f);
        if (x > body_.left && x + w > body_.right) {  // wrap instead of overlapping
            x = body_.left;
            y += kChoiceH + 5.0f;
        }
        const D2D1_RECT_F r = D2D1::RectF(x, y, x + w, y + kChoiceH);
        const bool sel = static_cast<int>(i) == selected;
        const bool hover = IsHover(HotId::Choice, key, static_cast<int>(i));
        const bool mac = settings_.IsMacOs();
        const ColorRgba mac_blue = settings_.dark ? ColorRgba{0.04f, 0.52f, 1.0f, 1.0f} : ColorRgba{0.0f, 0.48f, 1.0f, 1.0f};
        const ColorRgba bg = mac
            ? (sel ? mac_blue
                   : ColorRgba{1.0f, 1.0f, 1.0f, hover ? (settings_.dark ? 0.14f : 0.72f) : (settings_.dark ? 0.08f : 0.48f)})
            : (sel ? colors_.primary : hover ? colors_.secondary_container_hover : colors_.secondary_container);
        const ColorRgba fg = mac
            ? (sel ? ColorRgba{1.0f, 1.0f, 1.0f, 1.0f} : colors_.on_layer0)
            : (sel ? colors_.on_primary : colors_.on_secondary_container);
        // M3 Expressive shape morph vs macOS rounded segmented control.
        p.FillRoundRect(r, mac ? 9.0f : (sel ? 10.0f : iis::rounding::kFull), bg);
        if (mac && !sel) p.StrokeRoundRect(r, 9.0f, ColorRgba{1.0f, 1.0f, 1.0f, settings_.dark ? 0.12f : 0.60f}, 0.8f);
        float tx = r.left + 12.0f;
        if (o.icon) {
            p.Icon(o.icon, tx + 8.0f, Center(r), 17.0f, fg, sel ? 1.0f : 0.0f);
            tx += 22.0f;
        }
        p.Text(o.label, D2D1::RectF(tx, r.top, r.right - 10.0f, r.bottom), fg, f);
        hots_.push_back({r, HotId::Choice, key, static_cast<int>(i)});
        x += w + 5.0f;
    }
    return y + kChoiceH + 8.0f;
}

float SettingsWindow::Swatches(Painter& p, float y) {
    const int count = 1 + static_cast<int>(std::size(kPresets));
    float x = body_.left;
    for (int i = 0; i < count; ++i) {
        if (x > body_.left && x + kSwatch > body_.right) {
            x = body_.left;
            y += kSwatch + 8.0f;
        }
        const uint32_t argb = i == 0 ? wallpaper_seed_ : kPresets[i - 1];
        const ColorRgba c = FromArgb(argb);
        const float cx = x + kSwatch * 0.5f, cy = y + kSwatch * 0.5f;
        const bool sel = i == 0 ? settings_.wallpaper_color : (!settings_.wallpaper_color && settings_.accent == argb);
        if (sel || IsHover(HotId::Swatch, 0, i)) p.Arc(cx, cy, kSwatch * 0.5f + 1.0f, 1.0f, sel ? colors_.primary : colors_.subtext, 2.2f);
        p.FillCircle(cx, cy, kSwatch * 0.5f - (sel ? 4.0f : 2.5f), c);
        const float lum = 0.299f * c.r + 0.587f * c.g + 0.114f * c.b;
        const ColorRgba on = lum > 0.6f ? ColorRgba{0, 0, 0, 0.85f} : ColorRgba{1, 1, 1, 0.95f};
        if (i == 0) p.Icon(L"wallpaper", cx, cy, 15.0f, on);
        else if (sel) p.Icon(L"check", cx, cy, 16.0f, on);
        hots_.push_back({D2D1::RectF(x, y, x + kSwatch, y + kSwatch), HotId::Swatch, 0, i});
        x += kSwatch + 8.0f;
    }
    return y + kSwatch + 8.0f;
}

float SettingsWindow::FontTiles(Painter& p, float y) {
    constexpr int kCols = 3;
    constexpr float kGap = 6.0f, kTileH = 44.0f;
    const float tw = (body_.right - body_.left - kGap * (kCols - 1)) / static_cast<float>(kCols);
    const int n = static_cast<int>(std::size(kUiFonts));
    for (int i = 0; i < n; ++i) {
        const int col = i % kCols, row = i / kCols;
        const float x = body_.left + col * (tw + kGap);
        const float ry = y + row * (kTileH + kGap);
        const D2D1_RECT_F r = D2D1::RectF(x, ry, x + tw, ry + kTileH);
        const bool sel = settings_.ui_font == kUiFonts[i].id;
        const bool hover = IsHover(HotId::FontTile, 0, i);
        const ColorRgba bg = sel ? colors_.primary_container : hover ? colors_.layer2_hover : colors_.layer2;
        const ColorRgba fg = sel ? colors_.on_primary_container : colors_.on_layer2;
        p.FillRoundRect(r, sel ? 12.0f : 14.0f, bg);
        if (sel) p.StrokeRoundRect(r, 12.0f, colors_.primary, 1.5f);
        const FontSpec sample_name{kUiFonts[i].family, 13.0f, 600.0f, -1.0f};
        const FontSpec sample_num{kUiFonts[i].family, 12.0f, 400.0f, -1.0f};
        p.Text(kUiFonts[i].label, D2D1::RectF(r.left + 12.0f, r.top + 5.0f, r.right - 56.0f, r.top + 24.0f), fg, sample_name);
        p.Text(L"Aa Bb 12:30", D2D1::RectF(r.left + 12.0f, r.top + 22.0f, r.right - 34.0f, r.bottom - 4.0f), fg.WithAlpha(0.72f), sample_num);
        if (sel) p.Icon(L"check_circle", r.right - 18.0f, Center(r), 18.0f, colors_.primary, 1.0f);
        hots_.push_back({r, HotId::FontTile, 0, i});
    }
    const int rows = (n + kCols - 1) / kCols;
    return y + rows * (kTileH + kGap) + 4.0f;
}

float SettingsWindow::StartIconTiles(Painter& p, float y) {
    constexpr float kTileW = 64.0f, kTileH = 54.0f, kGapX = 6.0f;
    const FontSpec f = Font(11.0f, 500.0f);
    const auto& icons = StartIcons();
    float x = body_.left;
    for (size_t i = 0; i < icons.size(); ++i) {
        if (x > body_.left && x + kTileW > body_.right) {
            x = body_.left;
            y += kTileH + kGapX;
        }
        const D2D1_RECT_F r = D2D1::RectF(x, y, x + kTileW, y + kTileH);
        const bool sel = settings_.dock_icon == icons[i].id;
        const bool hover = IsHover(HotId::StartIcon, 0, static_cast<int>(i));
        const ColorRgba bg = sel ? colors_.primary : hover ? colors_.secondary_container_hover : colors_.secondary_container;
        const ColorRgba fg = sel ? colors_.on_primary : colors_.on_secondary_container;
        p.FillRoundRect(r, sel ? 10.0f : iis::rounding::kNormal, bg);
        DrawStartIcon(p, icons[i].id, (r.left + r.right) * 0.5f, r.top + 21.0f, 22.0f, fg);
        p.Text(T(icons[i].name_en, icons[i].name_es), D2D1::RectF(r.left + 3.0f, r.top + 35.0f, r.right - 3.0f, r.bottom - 4.0f), fg, f,
               DWRITE_TEXT_ALIGNMENT_CENTER);
        hots_.push_back({r, HotId::StartIcon, 0, static_cast<int>(i)});
        x += kTileW + kGapX;
    }
    return y + kTileH + 8.0f;
}

float SettingsWindow::Links(Painter& p, float y, const std::vector<Option>& links, int key_base) {
    const FontSpec f = Font(iis::font_size::kSmallie, 500.0f);
    float x = body_.left;
    for (size_t i = 0; i < links.size(); ++i) {
        const Option& o = links[i];
        const float w = 34.0f + 16.0f + 6.0f + Painter::TextWidth(o.label, f);
        if (x > body_.left && x + w > body_.right) {
            x = body_.left;
            y += kChoiceH + 5.0f;
        }
        const D2D1_RECT_F r = D2D1::RectF(x, y, x + w, y + kChoiceH);
        const int key = key_base + static_cast<int>(i);
        p.FillRoundRect(r, iis::rounding::kFull, IsHover(HotId::Link, key) ? colors_.layer2_hover : colors_.layer2);
        p.Icon(o.icon, r.left + 20.0f, Center(r), 17.0f, colors_.on_layer2);
        p.Text(o.label, D2D1::RectF(r.left + 34.0f, r.top, r.right - 12.0f, r.bottom), colors_.on_layer2, f);
        hots_.push_back({r, HotId::Link, key, 0});
        x += w + 6.0f;
    }
    return y + kChoiceH + 8.0f;
}

float SettingsWindow::Paragraph(Painter& p, float y, const std::wstring& text, const ColorRgba& color, float size) {
    auto layout = TypeEngine::Get().WrapLayout(text, Font(size), body_.right - body_.left);
    if (!layout) return y;
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    p.DrawLayout(layout.Get(), body_.left, y, color);
    return y + m.height + 6.0f;
}

float SettingsWindow::Preview(Painter& p, float y) {
    struct Chip { const ColorRgba* c; const wchar_t* en; const wchar_t* es; };
    const Chip chips[] = {
        {&colors_.primary, L"Primary", L"Primario"},
        {&colors_.primary_container, L"Container", L"Contenedor"},
        {&colors_.secondary_container, L"Secondary", L"Secundario"},
        {&colors_.layer0, L"Background", L"Fondo"},
        {&colors_.layer2, L"Surface", L"Superficie"},
        {&colors_.error, L"Error", L"Error"},
    };
    const float gap = 6.0f;
    const float w = (body_.right - body_.left - gap * 5) / 6.0f;
    for (int i = 0; i < 6; ++i) {
        const float x = body_.left + i * (w + gap);
        const D2D1_RECT_F r = D2D1::RectF(x, y, x + w, y + 26.0f);
        p.FillRoundRect(r, 8.0f, *chips[i].c);
        p.StrokeRoundRect(r, 8.0f, colors_.outline_variant, 1.0f);
        p.Text(T(chips[i].en, chips[i].es), D2D1::RectF(x, y + 28.0f, x + w, y + 42.0f), colors_.subtext, Font(iis::font_size::kSmallest),
               DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    return y + 48.0f;
}

// --------------------------------------------------------------------------------------
// drawing: pages

float SettingsWindow::ShortcutRow(Painter& p, float y, const std::wstring& keys, const std::wstring& action, bool taken) {
    const FontSpec kf = Font(iis::font_size::kSmaller, 600.0f);
    // Slack over the measured width: the bold glyphs must never get trimmed.
    const float chip_w = Painter::TextWidth(keys, kf) * 1.1f + 28.0f;
    const D2D1_RECT_F chip = D2D1::RectF(body_.left, y + 6.0f, body_.left + chip_w, y + 32.0f);
    p.FillRoundRect(chip, iis::rounding::kSmall, colors_.layer2);
    p.Text(keys, chip, colors_.on_layer2, kf, DWRITE_TEXT_ALIGNMENT_CENTER);
    const float x = std::max(chip.right + 14.0f, body_.left + 170.0f);
    p.Text(action, D2D1::RectF(x, y, body_.right, y + 38.0f), colors_.on_layer1, Font(iis::font_size::kSmall));
    if (taken) {
        p.Text(T(L"In use by another app", L"Lo usa otra app"), D2D1::RectF(x, y, body_.right, y + 38.0f), colors_.error,
               Font(iis::font_size::kSmaller), DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    return y + 40.0f;
}

void SettingsWindow::DrawStyle(Painter& p, float& y) {
    y = Section(p, y, L"style", T(L"Visual style preset", L"Estilo visual / Preset"));
    y = Choices(p, y, kChoicePreset,
                {{L"auto_awesome", T(L"Material 3 Expressive", L"Material 3 Expressive")},
                 {L"laptop_mac", T(L"macOS / iOS Glass", L"macOS / iOS Glass")},
                 {L"window", T(L"Windows Glass", L"Windows Glass")},
                 {L"crop_free", T(L"Minimal", L"Minimalista")}},
                static_cast<int>(DetectLookPreset(settings_)));
    y = Paragraph(p, y,
                  T(L"macOS / iOS Glass: frosted bar and dock, zoom, Apple springs. Windows Glass: the dock on top and the bar with the music at the bottom, in glass. Minimal: only a floating bar. You can still tweak any setting freely.",
                    L"macOS / iOS Glass: barra y dock esmerilados, zoom y resortes de Apple. Windows Glass: el dock arriba y la barra con la música abajo, en cristal. Minimalista: solo una barra flotante. Puedes seguir ajustando cada opción libremente."),
                  colors_.subtext, 11.5f);
    y = Links(p, y, {{L"waving_hand", T(L"Open the welcome wizard", L"Abrir el asistente de bienvenida")}}, kLinkWelcome);

    y = Section(p, y + 4.0f, L"style", T(L"Profiles", L"Perfiles"));
    y = Paragraph(p, y,
                  T(L"Save your whole look (colors, bar, dock, clocks, widgets...) to a .loomprofile file to keep it or share it, "
                    L"or load someone else's. Folders, files, updates and system options are never included. Before loading, "
                    L"Loom saves your current look in the profiles folder.",
                    L"Guarda todo tu estilo (colores, barra, dock, relojes, widgets…) en un archivo .loomprofile para conservarlo o "
                    L"compartirlo, o carga el de otra persona. Nunca incluye carpetas, archivos, actualizaciones ni opciones del "
                    L"sistema. Antes de cargar, Loom guarda tu estilo actual en la carpeta de perfiles."),
                  colors_.subtext, 11.5f);
    y = Links(p, y, {{L"upload", T(L"Export my look...", L"Exportar mi estilo…")}, {L"download", T(L"Import a look...", L"Importar un estilo…")}},
              kLinkProfile);

    y = Section(p, y + 4.0f, L"palette", T(L"Theme & colors", L"Tema y colores"));
    y = Choices(p, y, kChoiceMode, {{L"dark_mode", T(L"Dark", L"Oscuro")}, {L"light_mode", T(L"Light", L"Claro")}},
                settings_.dark ? 0 : 1);
    y = Choices(p, y, kChoiceSource,
                {{L"wallpaper", T(L"From wallpaper", L"Del fondo")}, {L"colors", T(L"Fixed color", L"Color fijo")}},
                settings_.wallpaper_color ? 0 : 1);
    y = Swatches(p, y);
    y = Preview(p, y);

    y = Section(p, y + 4.0f, L"format_paint", T(L"Scheme & contrast", L"Esquema y contraste"));
    const std::vector<Option> variants = {
        {nullptr, T(L"Expressive", L"Expresivo")}, {nullptr, T(L"Tonal", L"Tonal")},
        {nullptr, T(L"Vibrant", L"Vibrante")},     {nullptr, T(L"Neutral", L"Neutro")},
        {nullptr, T(L"Content", L"Contenido")},    {nullptr, T(L"Fidelity", L"Fidelidad")},
        {nullptr, T(L"Fruit salad", L"Macedonia")}, {nullptr, T(L"Monochrome", L"Monocromo")},
        {nullptr, T(L"Rainbow", L"Arcoíris")},
    };
    y = Choices(p, y, kChoiceVariant, variants, static_cast<int>(settings_.variant));
    y = Choices(p, y, kChoiceContrast, {{nullptr, T(L"Standard", L"Estándar")}, {nullptr, T(L"Medium", L"Medio")}, {nullptr, T(L"High", L"Alto")}},
                settings_.contrast);

    y = Section(p, y + 4.0f, L"font_download", T(L"System font (crDroid)", L"Fuente del entorno (crDroid)"));
    y = FontTiles(p, y);

    y = Section(p, y + 4.0f, L"wallpaper", T(L"Wallpaper carousel", L"Carrusel de fondos"));
    const std::wstring dir_label = settings_.wallpaper_dir.empty()
                                       ? T(L"Default (Loom wallpapers / Pictures)", L"Predeterminada (fondos de Loom / Imágenes)")
                                       : settings_.wallpaper_dir;
    y = Paragraph(p, y, dir_label, colors_.subtext, 11.5f);
    y = Links(p, y,
              {{L"folder_open", T(L"Choose folder…", L"Elegir carpeta…")},
               {L"view_carousel", T(L"Open carousel (Ctrl+Win+Shift+W)", L"Abrir carrusel (Ctrl+Win+Shift+W)")}},
              kLinkWallpaper);

    y = Section(p, y + 4.0f, L"opacity", T(L"Surface transparency (all Loom UI)", L"Transparencia de superficies (todo Loom)"));
    {
        std::vector<Option> topts;
        for (int v : kBarTransps) topts.push_back({nullptr, std::to_wstring(v) + L"%"});
        y = Choices(p, y, kChoiceBarTransp, topts, IndexOf(kBarTransps, settings_.bar_transparency));
    }
    y = Paragraph(p, y,
                  T(L"Applies live to the bar, top hub, dock, side panels, widgets, menus and pills while keeping text crisp.",
                    L"Se aplica en vivo a la barra, el hub superior, el dock, los paneles, los widgets, los menús y las píldoras manteniendo el texto nítido."),
                  colors_.subtext, 11.5f);

    y = Section(p, y + 4.0f, L"aspect_ratio", T(L"Interface scale (restarts Loom)", L"Escala de interfaz (reinicia Loom)"));
    {
        std::vector<Option> opts;
        for (int v : kUiScales) opts.push_back({nullptr, std::to_wstring(v) + L"%"});
        y = Choices(p, y, kChoiceUiScale, opts, IndexOf(kUiScales, settings_.ui_scale));
    }
}

void SettingsWindow::DrawBar(Painter& p, float& y) {
    y = Section(p, y, L"schedule", T(L"Clock", L"Reloj"));
    y = SwitchRow(p, y, kSwClock, T(L"24-hour clock", L"Formato de 24 horas"), T(L"Off: 1:30 PM", L"Desactivado: 1:30 p. m."),
                  settings_.clock_24h);
    y = Section(p, y + 12.0f, L"toolbar", T(L"Bar layout & appearance", L"Estilo y edición de la barra"));
    y = Choices(p, y, kChoiceBarStyle,
                {{L"toolbar", T(L"Continuous", L"Continua")},
                 {L"rounded_corner", T(L"Floating", L"Flotante")},
                 {L"view_column", T(L"Split pills", L"Píldoras")}},
                std::clamp(settings_.bar_style, 0, 2));
    {
        std::vector<Option> topts;
        for (int v : kBarTransps) topts.push_back({nullptr, std::to_wstring(v) + L"%"});
        y = Paragraph(p, y, T(L"Surface transparency (bar, hub, dock, panels & widgets)", L"Transparencia de superficies (barra, hub, dock, paneles y widgets)"), colors_.on_layer1, iis::font_size::kSmallie);
        y = Choices(p, y + 2.0f, kChoiceBarTransp, topts, IndexOf(kBarTransps, settings_.bar_transparency));
    }
    y = Paragraph(p, y, T(L"Center module", L"Módulo central"), colors_.on_layer1, iis::font_size::kSmallie);
    y = Choices(p, y + 2.0f, kChoiceBarCenter,
                {{L"bolt", T(L"Quick actions", L"Accesos rápidos")},
                 {L"workspaces", T(L"Virtual desktops", L"Escritorios virtuales")}},
                std::clamp(settings_.bar_center_mode, 0, 1));
    y = Links(p, y,
              {{L"drag_indicator", T(L"Edit bar order & modules", L"Editar orden y módulos de la barra")},
               {L"restart_alt", T(L"Reset", L"Restablecer")}},
              kLinkBar);
    y = Paragraph(p, y,
                  T(L"In edit mode: drag modules horizontally to reorder, right-click a module to hide/show it, or right-click the bar anytime.",
                    L"En modo edición: arrastra módulos para reordenarlos, haz clic derecho para ocultar o mostrar módulos (también clic derecho en la barra)."),
                  colors_.subtext, 11.5f);
    y = SwitchRow(p, y, kSwCorners, T(L"Rounded screen corners", L"Esquinas de pantalla redondeadas"),
                  T(L"The corners under the bar (continuous opaque mode)", L"Las esquinas bajo la barra (modo continuo opaco)"),
                  settings_.screen_corners, settings_.bar_style == 0 && settings_.bar_transparency == 0);
    y = SwitchRow(p, y, kSwUtil, T(L"Utility buttons", L"Botones de utilidad"),
                  T(L"Screen snip and light/dark mode next to the clock", L"Recorte de pantalla y modo claro/oscuro junto al reloj"),
                  settings_.utility_buttons);
    y = Section(p, y + 12.0f, L"apps", T(L"System tray", L"Bandeja del sistema"));
    y = SwitchRow(p, y, kSwTray, T(L"Loom's system tray", L"Bandeja del sistema de Loom"),
                  T(L"Icons of apps running in the background, in the bar. Off: they stay in Windows' (hidden) tray",
                    L"Los iconos de las apps en segundo plano, en la barra. Desactivado: quedan en la de Windows (oculta)"),
                  settings_.tray_enabled);
    y = SwitchRow(p, y, kSwTrayMono, T(L"Monochrome icons", L"Iconos monocromos"),
                  T(L"As in ii; turn off for full-color icons", L"Como en ii; desactívalo para ver los iconos a color"), settings_.tray_monochrome,
                  settings_.tray_enabled);
    y = Section(p, y + 12.0f, L"vertical_align_center", T(L"Screen edges", L"Bordes de la pantalla"));
    y = SwitchRow(p, y, kSwEdge, T(L"Sliders on the side edges", L"Deslizadores en los bordes"),
                  T(L"Touch the middle of the right edge for the volume, the left one for the brightness (as in Caelestia)",
                    L"Toca la mitad del borde derecho para el volumen, y la del izquierdo para el brillo (como en Caelestia)"),
                  settings_.edge_sliders);
    y = Section(p, y + 12.0f, L"view_sidebar", T(L"Side panels", L"Paneles laterales"));
    {
        std::vector<Option> opts;
        for (int v : kPanelWidths) opts.push_back({nullptr, std::to_wstring(v) + L" %"});
        y = Paragraph(p, y, T(L"Left panel width (AI and images)", L"Ancho del panel izquierdo (IA e imágenes)"), colors_.on_layer1, iis::font_size::kSmall);
        y = Choices(p, y + 4.0f, kChoiceLeftW, opts, IndexOf(kPanelWidths, settings_.left_panel));
        y = Paragraph(p, y, T(L"Right panel width (quick settings)", L"Ancho del panel derecho (ajustes rápidos)"), colors_.on_layer1, iis::font_size::kSmall);
        y = Choices(p, y + 4.0f, kChoiceRightW, opts, IndexOf(kPanelWidths, settings_.right_panel));
    }
    y = Section(p, y + 12.0f, L"lyrics", T(L"Music", L"Música"));
    y = SwitchRow(p, y, kSwLyrics, T(L"Synced lyrics", L"Letras sincronizadas"),
                  T(L"The music widget shows the song's lyrics. Sends the title and artist to lrclib.net",
                    L"El widget de música muestra la letra. Envía el título y el artista a lrclib.net"),
                  settings_.lyrics);
}

void SettingsWindow::DrawDock(Painter& p, float& y) {
    y = Section(p, y, L"dock_to_bottom", T(L"Dock", L"Dock"));
    y = SwitchRow(p, y, kSwDock, T(L"Show the dock", L"Mostrar el dock"),
                  T(L"Pinned and open apps at the bottom of the screen", L"Apps fijadas y abiertas en la parte inferior"), settings_.dock_enabled);
    y = SwitchRow(p, y, kSwDockMono, T(L"Monochrome icons", L"Iconos monocromos"),
                  T(L"As in ii; turn off for full-color icons", L"Como en ii; desactívalo para ver los iconos a color"), settings_.dock_monochrome,
                  settings_.dock_enabled);
    y = SwitchRow(p, y, kSwDockPin, T(L"Keep the dock pinned", L"Fijar el dock"),
                  T(L"Always visible; windows make room for it (configured here instead of on the dock)",
                    L"Siempre visible; las ventanas le dejan su espacio (ahora se configura desde aquí)"),
                  settings_.dock_pinned, settings_.dock_enabled);
    y = SwitchRow(p, y, kSwDockStartLeft, T(L"Start button on the left", L"Botón de inicio a la izquierda"),
                  T(L"First in the dock, as in Windows; off: last, as in ii", L"El primero del dock, como en Windows; desactivado: el último, como en ii"),
                  settings_.dock_start_left, settings_.dock_enabled);
    y = SwitchRow(p, y, kSwDockMagnify, T(L"Magnify under the pointer", L"Ampliar al pasar el ratón"),
                  T(L"The icons grow as the pointer passes, as on macOS", L"Los iconos crecen al pasar el ratón, como en macOS"), settings_.dock_magnify,
                  settings_.dock_enabled);
    y = SwitchRow(p, y, kSwCornerPill, T(L"Show Desktop & keyboard pill", L"Píldora de idioma y Mostrar escritorio"),
                  T(L"Floating pill in the bottom-right corner to switch keyboard layout and minimize all windows",
                    L"Píldora flotante en la esquina inferior derecha para cambiar de idioma/teclado e ir al escritorio"),
                  settings_.corner_pill);
    y = Section(p, y + 12.0f, L"interests", T(L"Icon shape", L"Forma de los iconos"));
    y = Choices(p, y, kChoiceIconShape,
                {{L"apps", T(L"Original", L"Original")}, {L"circle", T(L"Circle", L"Círculo")},
                 {L"crop_square", T(L"Squircle", L"Squircle")}, {L"rounded_corner", T(L"Rounded square", L"Cuadrado redondeado")}},
                std::clamp(settings_.dock_icon_shape, 0, 3));
    y = Section(p, y + 12.0f, L"straighten", T(L"Dock size", L"Tamaño del dock"));
    {
        std::vector<Option> opts;
        for (int v : kDockSizes) opts.push_back({nullptr, std::to_wstring(v) + L" %"});
        y = Choices(p, y, kChoiceDockSize, opts, IndexOf(kDockSizes, settings_.dock_size));
    }
    y = Section(p, y + 12.0f, L"apps", T(L"Start button", L"Botón de inicio"));
    y = StartIconTiles(p, y);
}

// --------------------------------------------------------------------------------------
// Extras: the sidebar's sticker, the notification sound, the desktop widgets

namespace {

bool PickFile(HWND owner, const std::wstring& title, const std::wstring& filter_name, const wchar_t* filter, std::wstring& out) {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return false;
    const COMDLG_FILTERSPEC types[] = {{filter_name.c_str(), filter}};
    dialog->SetFileTypes(1, types);
    dialog->SetTitle(title.c_str());
    Microsoft::WRL::ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    bool ok = false;
    if (SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
        out = path;
        CoTaskMemFree(path);
        ok = true;
    }
    return ok;
}

std::wstring ExpandEnv(const std::wstring& s) {
    wchar_t buf[MAX_PATH * 2]{};
    return ExpandEnvironmentStringsW(s.c_str(), buf, static_cast<DWORD>(std::size(buf))) ? std::wstring(buf) : s;
}

} // namespace

void SettingsWindow::ChooseSticker(int index) {
    auto applied = [this](const std::string& id) {
        Change([id](LoomSettings& s) { s.sticker = id; });
        if (on_sticker_changed) on_sticker_changed();
        RequestFrame();
    };
    if (index == 0) {
        DeleteFileW(sys::LoomDataPath(L"sticker.gif").c_str());
        applied("");
    } else {
        std::wstring path;
        if (PickFile(Hwnd(), T(L"Choose a custom GIF or image", L"Elige tu propio GIF o imagen"), T(L"Images", L"Imágenes"),
                     L"*.gif;*.png;*.webp", path) &&
            sys::DecodeAnimation(path, 64, 64, 1) && CopyFileW(path.c_str(), sys::LoomDataPath(L"sticker.gif").c_str(), FALSE)) {
            applied("custom");
        }
        SetForegroundWindow(Hwnd());
    }
    RequestFrame();
}

void SettingsWindow::ChooseTone(int index) {
    const auto& tones = ToneCatalog();
    // 0: Windows' own, 1..n: Loom's tones, n+1: a WAV of your own.
    LoomSettings next = settings_;
    if (!next.notify_sound_saved && index != 0) {
        next.notify_sound_original = CurrentNotificationSound();
        next.notify_sound_saved = true;
    }
    std::wstring wav;
    if (index == 0) {
        next.notify_sound = "windows";
        if (next.notify_sound_saved) SetNotificationSound(next.notify_sound_original);
        wav = ExpandEnv(next.notify_sound_saved ? next.notify_sound_original : CurrentNotificationSound());
    } else if (index <= static_cast<int>(tones.size())) {
        const std::string id = tones[static_cast<size_t>(index - 1)].id;
        wav = TonePath(id);
        if (wav.empty() || !SetNotificationSound(wav)) return;
        next.notify_sound = id;
    } else {
        std::wstring path;
        const bool ok = PickFile(Hwnd(), T(L"Choose a notification sound", L"Elige un sonido de notificación"), T(L"WAV sounds", L"Sonidos WAV"),
                                 L"*.wav", path);
        SetForegroundWindow(Hwnd());
        if (!ok || !SetNotificationSound(path)) return;
        next.notify_sound = "custom";
        next.notify_sound_custom = path;
        wav = path;
    }
    PreviewSound(wav);
    Change([next](LoomSettings& s) { s = next; });
}

void SettingsWindow::DrawExtras(Painter& p, float& y) {
    y = Section(p, y, L"mood", T(L"Custom GIF / sticker", L"GIF o sticker personalizado"));
    const bool has_file = GetFileAttributesW(sys::LoomDataPath(L"sticker.gif").c_str()) != INVALID_FILE_ATTRIBUTES;
    std::vector<Option> sticker_opts = {
        {L"folder_open", has_file ? T(L"Change GIF / image…", L"Cambiar GIF / imagen…") : T(L"Choose GIF / image…", L"Elegir GIF / imagen…")},
    };
    if (has_file) sticker_opts.push_back({L"delete", T(L"Remove", L"Quitar")});
    y = Links(p, y, sticker_opts, kLinkSticker);
    y = Paragraph(p, y,
                  T(L"Add your own animated GIF or transparent image (GIF, PNG, WebP) for the right panel and top hub.",
                    L"Agrega tu propio GIF animado o imagen transparente (GIF, PNG, WebP) para el panel derecho y el hub superior."),
                  colors_.subtext, iis::font_size::kSmaller);

    y = Section(p, y + 10.0f, L"animation", T(L"Window effects (open, close, minimize, maximize)", L"Efectos de ventanas (abrir, cerrar, minimizar, ampliar)"));
    {
        int sel = 0;
        if (settings_.window_fx == "genie") {
            sel = 1;
        } else if (settings_.window_fx == "fade") {
            sel = 3;
        } else {
            for (int i = 0; i < 5; ++i) {
                if (settings_.window_fx == kWindowFxIds[i]) {
                    sel = i;
                    break;
                }
            }
        }
        y = Choices(p, y, kChoiceWindowFx,
                    {{L"smartphone", L"Android"},
                     {L"laptop_mac", L"macOS"},
                     {L"motion_photos_on", T(L"M3E Elastic", L"M3E Elástico")},
                     {L"bolt", L"Hyprland"},
                     {L"block", T(L"Off", L"Ninguno")}},
                    sel);
    }
    {
        const bool fx_on = settings_.window_fx != "none";
        y = SwitchRow(p, y, kSwFxOpen, T(L"Opening and closing apps", L"Al abrir y cerrar apps"),
                      T(L"Only real app windows: new browser tabs, menus and pop-ups never animate",
                        L"Solo ventanas de apps: las pestañas nuevas del navegador, menús y emergentes no se animan"),
                      settings_.fx_open_close, fx_on);
        y = SwitchRow(p, y, kSwFxMin, T(L"Minimize and restore", L"Minimizar y restaurar"),
                      T(L"Windows fly into their Dock icon and back", L"Las ventanas vuelan a su icono del Dock y regresan"),
                      settings_.fx_minimize, fx_on);
        y = SwitchRow(p, y, kSwFxMax, T(L"Maximize and restore down", L"Ampliar y restaurar"), L"", settings_.fx_maximize, fx_on);
    }
    y = Paragraph(p, y,
                  T(L"Android morphs apps into their Dock icon with a physical bounce; macOS uses a 72-strip Quartz Genie with glass sheen. Paused in Game Mode and fullscreen. "
                    L"To leave an app out, add its .exe to \"fxExclude\" in settings.json (e.g. \"brave.exe, game.exe\").",
                    L"Android recoge las apps dentro de su icono del Dock con salto físico; macOS usa el efecto Genie de 72 tiras con brillo de cristal. Se pausan en Modo Juego y pantalla completa. "
                    L"Para excluir una app, añade su .exe a \"fxExclude\" en settings.json (p. ej. \"brave.exe, juego.exe\")."),
                  colors_.subtext, iis::font_size::kSmaller);

    y = Section(p, y + 10.0f, L"notifications", T(L"Loom notifications (Pixel style)", L"Notificaciones de Loom (estilo Pixel)"));
    y = SwitchRow(p, y, kSwNotif, T(L"Show floating Pixel / Glass notifications", L"Mostrar notificaciones flotantes de Loom"),
                  T(L"Animated Material 3 Expressive or macOS Glass banners with swipe-to-dismiss and hover-to-pause",
                    L"Tarjetas animadas estilo Pixel M3E o macOS Glass con deslizar para descartar y pausa al pasar el ratón"),
                  settings_.notifications_enabled);
    y = Paragraph(p, y, T(L"Notification position", L"Posición de notificaciones"), colors_.on_layer1, iis::font_size::kSmallie);
    y = Choices(p, y + 2.0f, kChoiceNotifPos,
                {{L"north_east", T(L"Top right", L"Arriba derecha")},
                 {L"vertical_align_top", T(L"Top center (Pixel)", L"Arriba centro (Pixel)")},
                 {L"south_east", T(L"Bottom right", L"Abajo derecha")}},
                std::clamp(settings_.notifications_pos, 0, 2));
    y = Links(p, y, {{L"notifications_active", T(L"Test notification", L"Probar notificación")}}, kLinkNotifTest);

    y = Section(p, y + 10.0f, L"notifications_active", T(L"Notification sound", L"Sonido de notificaciones"));
    std::vector<Option> tones = {{L"window", T(L"Windows", L"Windows")}};
    int selected = 0;
    const auto& catalog = ToneCatalog();
    for (size_t i = 0; i < catalog.size(); ++i) {
        tones.push_back({L"music_note", T(catalog[i].en, catalog[i].es)});
        if (settings_.notify_sound == catalog[i].id) selected = static_cast<int>(i) + 1;
    }
    tones.push_back({L"folder_open", T(L"WAV file…", L"Archivo WAV…")});
    if (settings_.notify_sound == "custom") selected = static_cast<int>(tones.size()) - 1;
    y = Choices(p, y, kChoiceTone, tones, selected);
    y = Paragraph(p, y,
                  T(L"Loom's own short chimes, in the style of a phone's. Used for every Windows notification; \"Windows\" brings back the sound you had. Click one to hear it.",
                    L"Tonos cortos propios de Loom, al estilo de los de un teléfono. Suenan en todas las notificaciones de Windows; «Windows» devuelve el sonido que tenías. Pulsa uno para oírlo."),
                  colors_.subtext, iis::font_size::kSmaller);

    y = Section(p, y + 10.0f, L"park", T(L"Seasonal theme", L"Tema de temporada"));
    {
        const int sel = settings_.season == "christmas" ? 1 : settings_.season == "none" ? 2 : 0;
        y = Choices(p, y, kChoiceSeason,
                    {{L"event", T(L"Automatic", L"Automático")}, {L"park", T(L"Christmas", L"Navidad")}, {L"block", T(L"None", L"Ninguno")}}, sel);
    }
    y = Paragraph(p, y,
                  T(L"Christmas: Santa hats on the dock's start button, the bar, Start and the profile widget. Automatic turns it on from December to Epiphany.",
                    L"Navidad: gorritos de Santa en el botón de inicio del dock, la barra, el Inicio y el widget de perfil. Automático lo pone de diciembre a Reyes."),
                  colors_.subtext, iis::font_size::kSmaller);
    y = SwitchRow(p, y, kSwSnow, T(L"Snow on the windows", L"Nieve sobre las ventanas"),
                  T(L"Flakes fall over the desktop and pile up on the windows for a while. Also: /snow in the search",
                    L"Caen copos sobre el escritorio y se quedan un rato encima de las ventanas. También: /nieve en el buscador"),
                  settings_.snow);

    y = Section(p, y + 10.0f, L"widgets", T(L"Desktop widgets", L"Widgets del escritorio"));
    y = Paragraph(p, y, T(L"Widget shadow", L"Sombreado de widgets"), colors_.on_layer1, iis::font_size::kSmallie);
    y = Choices(p, y + 2.0f, kChoiceWidgetShadow,
                {{L"block", T(L"None", L"Ninguno")},
                 {L"blur_on", T(L"Soft", L"Suave")},
                 {L"contrast", T(L"Medium", L"Medio")},
                 {L"layers", T(L"Deep", L"Alto")}},
                std::clamp(settings_.widget_shadow, 0, 3));
    y = SwitchRow(p, y, kSwWidgetGrid, T(L"Alignment grid when editing", L"Rejilla de alineación al editar"),
                  T(L"Shows a translucent snap grid while arranging widgets so they stay straight (also toggleable inside the editor)",
                    L"Muestra una rejilla translúcida con ajuste magnético al ordenar widgets para dejarlos parejos (también activable en el editor)"),
                  settings_.widget_grid);
    y = Links(p, y, {{L"edit", T(L"Customize widgets", L"Personalizar widgets")}}, kLinkExtras);

    y = Section(p, y + 10.0f, L"landscape", T(L"Depth clock (HyperOS)", L"Reloj con profundidad (HyperOS)"));
    y = SwitchRow(p, y, kSwClockDepth, T(L"Clock behind the wallpaper's scene", L"Reloj detrás del paisaje del fondo"),
                  T(L"Mountains, trees or people in front of the desktop clock cover part of it, as on HyperOS lock screens",
                    L"Montañas, árboles o personas que están delante tapan parte del reloj del escritorio, como en HyperOS"),
                  settings_.clock_depth);
    y = SwitchRow(p, y, kSwClockParallax, T(L"3D parallax", L"Paralaje 3D"),
                  T(L"The clock drifts a little against the pointer while you look at the desktop; the scene in front stays still",
                    L"El reloj se mueve un poco al contrario del ratón mientras miras el escritorio; el paisaje de delante se queda quieto"),
                  settings_.clock_parallax, settings_.clock_depth);
    y = Paragraph(p, y, T(L"HyperOS clock colors", L"Colores del reloj HyperOS"), colors_.on_layer1, iis::font_size::kSmallie);
    y = Choices(p, y + 2.0f, kChoiceClockTone,
                {{L"contrast", T(L"Two tones", L"Dos tonos")}, {L"circle", T(L"White", L"Blanco")}, {L"palette", T(L"Accent", L"Acento")}},
                std::clamp(settings_.clock_tone, 0, 2));
    y = Paragraph(p, y, T(L"HyperOS clock digits", L"Números del reloj HyperOS"), colors_.on_layer1, iis::font_size::kSmallie);
    y = Choices(p, y + 2.0f, kChoiceClockFont,
                {{L"format_size", T(L"Condensed (HyperOS)", L"Condensados (HyperOS)")},
                 {L"text_fields", T(L"Light (iOS)", L"Finos (iOS)")},
                 {L"rounded_corner", T(L"Round (One UI)", L"Redondos (One UI)")},
                 {L"android", T(L"Google Sans (Pixel)", L"Google Sans (Pixel)")},
                 {L"grain", T(L"Dots (Nothing)", L"Puntos (Nothing)")},
                 {L"history_edu", T(L"Serif", L"Con serifa")},
                 {L"rocket", T(L"Futuristic", L"Futuristas")},
                 {L"brush", T(L"Artsy (Syne)", L"Artísticos (Syne)")},
                 {L"category", T(L"Grotesque", L"Grotescos")}},
                std::clamp(settings_.clock_font, 0, kClockFontCount - 1));
    if (settings_.clock_depth) {
        y = Paragraph(p, y, T(L"How much the scene may cover", L"Cuánto puede tapar el paisaje"), colors_.on_layer1, iis::font_size::kSmallie);
        int cover = 1;
        for (int i = 0; i < 3; ++i) {
            if (settings_.depth_cover == kDepthCovers[i]) cover = i;
        }
        y = Choices(p, y + 2.0f, kChoiceDepthCover,
                    {{L"filter_1", T(L"A little", L"Poco")}, {L"filter_2", T(L"Balanced", L"Equilibrado")}, {L"filter_3", T(L"A lot", L"Mucho")}},
                    cover);
        if (depth_status) y = Paragraph(p, y, depth_status(), colors_.subtext, iis::font_size::kSmallie);
        std::vector<Option> links = {{L"add", T(L"Add a HyperOS clock", L"Añadir reloj HyperOS")},
                                     {L"auto_awesome", T(L"Place the clock in the sky", L"Colocar el reloj en el cielo")}};
        if (depth_model_ready && !depth_model_ready()) {
            links.push_back({L"download", T(L"Download the depth AI (27 MB)", L"Descargar la IA de profundidad (27 MB)")});
        }
        y = Links(p, y, links, kLinkDepth);
    }
}

void SettingsWindow::DrawSystem(Painter& p, float& y) {
    if (StartAllBackDetected()) {
        const D2D1_RECT_F warn = D2D1::RectF(body_.left, y, body_.right, y + 66.0f);
        p.FillRoundRect(warn, iis::rounding::kNormal, colors_.error.WithAlpha(0.14f));
        p.StrokeRoundRect(warn, iis::rounding::kNormal, colors_.error.WithAlpha(0.55f), 1.2f);
        p.Icon(L"warning", warn.left + 24.0f, Center(warn), 24.0f, colors_.error, 1.0f);
        p.Text(T(L"StartAllBack detected", L"StartAllBack detectado"),
               D2D1::RectF(warn.left + 46.0f, warn.top + 8.0f, warn.right - 12.0f, warn.top + 28.0f),
               colors_.error, Font(iis::font_size::kSmallie, 700.0f));
        p.Text(T(L"Disable or uninstall StartAllBack to avoid taskbar & Start menu conflicts with LoomDesktop.",
                 L"Deshabilita o desinstala StartAllBack para evitar conflictos con la barra y el Inicio de LoomDesktop."),
               D2D1::RectF(warn.left + 46.0f, warn.top + 28.0f, warn.right - 12.0f, warn.bottom - 6.0f),
               colors_.on_layer1, Font(11.5f));
        y = warn.bottom + 12.0f;
    }
    y = Section(p, y, L"sports_esports", T(L"Performance & gaming", L"Rendimiento y juegos"));
    y = SwitchRow(p, y, kSwGameMode, T(L"Game mode (reduce animations)", L"Modo juego (reducir animaciones)"),
                  T(L"Snaps UI springs and pauses snow/waves for minimal CPU & GPU usage while gaming. Also in Quick Settings",
                    L"Reduce animaciones y pausa nieve/ondas para minimizar CPU y GPU al jugar. También en ajustes rápidos"),
                  settings_.game_mode);

    y = Section(p, y + 10.0f, L"tune", T(L"Windows", L"Windows"));
    y = SwitchRow(p, y, kSwTaskbar, T(L"Hide the Windows taskbar", L"Ocultar la barra de tareas de Windows"),
                  T(L"Applies right away; it always comes back as it was when Loom exits",
                    L"Se aplica al momento; siempre vuelve como estaba al salir de Loom"),
                  settings_.hide_taskbar);
    const bool start_taken = settings_.replace_start && shortcut_taken && shortcut_taken(kHotkeyStartWin);
    y = SwitchRow(p, y, kSwStart, T(L"Use Loom's Start & Search (Win, Win+Q, Win+S)", L"Usar Inicio y Buscador de Loom (Win, Win+Q, Win+S)"),
                  start_taken ? T(L"Could not take the Win key; Windows' Start stays", L"No se pudo tomar la tecla Windows; sigue el Inicio de Windows")
                              : T(L"Win opens Loom's Start; Win+Q and Win+S open Loom's Search instead of Windows Search",
                                  L"Win abre el Inicio de Loom; Win+Q y Win+S abren el Buscador de Loom en lugar de la búsqueda de Windows"),
                  settings_.replace_start);
    if (settings_.replace_start) {
        y = SwitchRow(p, y, kSwShellKeys, T(L"Windows panels open Loom's (Win+A, N, W, C, R, X, V)",
                                            L"Los paneles de Windows abren los de Loom (Win+A, N, W, C, R, X, V)"),
                      T(L"Quick settings and notifications: right panel. Widgets: dashboard. Copilot: AI. Run: search. Win+X: Loom's menu. Win+V: Loom's clipboard",
                        L"Ajustes rápidos y notificaciones: panel derecho. Widgets: tablero. Copilot: IA. Ejecutar: buscador. Win+X: menú de Loom. Win+V: portapapeles de Loom"),
                      settings_.win_shell_keys);
    }
    y = SwitchRow(p, y, kSwAltTab, T(L"Use Loom's Alt+Tab window switcher", L"Usar selector Alt+Tab de Loom"),
                  T(L"Live GPU thumbnails of your open windows in M3E or macOS Glass style",
                    L"Miniaturas en vivo de tus ventanas abiertas con estilo M3E o macOS Glass"),
                  settings_.replace_alt_tab);
    const bool taken = settings_.launcher_hotkey && shortcut_taken && shortcut_taken(kHotkeyLauncher);
    y = SwitchRow(p, y, kSwHotkey, T(L"Open the search with Alt+Space", L"Abrir el buscador con Alt+Espacio"),
                  taken ? T(L"Another app already uses Alt+Space; the search opens from the dock",
                            L"Otra app ya usa Alt+Espacio; el buscador se abre desde el dock")
                        : T(L"Like Spotlight on macOS", L"Como Spotlight en macOS"),
                  settings_.launcher_hotkey);
    y = Section(p, y + 12.0f, L"keyboard", T(L"Keyboard shortcuts", L"Atajos de teclado"));
    y = Paragraph(p, y,
                  T(L"They work in any app and pause while an app or game is full screen (exclusive or borderless), so "
                    L"those keys reach it. Windows keeps its own Win shortcuts; Loom's add Alt.",
                    L"Funcionan en cualquier app y se pausan mientras una app o un juego está en pantalla completa (exclusiva o "
                    L"en ventana sin bordes), para que esas teclas le lleguen. Windows conserva sus atajos con Win; los de "
                    L"Loom añaden Alt."),
                  colors_.subtext, iis::font_size::kSmaller);
    const auto taken_id = [this](int id) { return shortcut_taken && shortcut_taken(id); };
    if (settings_.replace_start) {
        y = ShortcutRow(p, y, L"Win · Ctrl+Esc", T(L"Loom's Start", L"Inicio de Loom"), false);
        y = ShortcutRow(p, y, L"Win+Q · Win+S", T(L"Loom's Search (replaces Windows Search)", L"Buscador de Loom (cubre búsqueda de Windows)"), false);
        y = ShortcutRow(p, y, T(L"Win+Space", L"Win+Espacio"), T(L"Switch keyboard layout (Loom OSD)", L"Cambiar idioma de teclado (aviso de Loom)"), false);
        if (settings_.win_shell_keys) {
            y = ShortcutRow(p, y, L"Win+A · Win+N", T(L"Right panel (quick settings, notifications)", L"Panel derecho (ajustes rápidos, notificaciones)"),
                            false);
            y = ShortcutRow(p, y, L"Win+W", T(L"Dashboard (weather, calendar, music)", L"Tablero (clima, calendario, música)"), false);
            y = ShortcutRow(p, y, L"Win+C", T(L"AI panel (instead of Copilot)", L"Panel de IA (en lugar de Copilot)"), false);
            y = ShortcutRow(p, y, L"Win+R", T(L"Run a command in Loom's search", L"Ejecutar un comando en el buscador de Loom"), false);
            y = ShortcutRow(p, y, L"Win+X", T(L"Loom's quick links menu", L"Menú de enlaces rápidos de Loom"), false);
            y = ShortcutRow(p, y, L"Win+V", T(L"Clipboard history: pick to paste (1-9)", L"Historial del portapapeles: elige para pegar (1-9)"), false);
        }
    }
    if (settings_.replace_alt_tab) {
        y = ShortcutRow(p, y, L"Alt+Tab", T(L"Loom window switcher (live thumbnails)", L"Selector de ventanas de Loom (vista en vivo)"), false);
    }
    y = ShortcutRow(p, y, T(L"Alt+Space", L"Alt+Espacio"), T(L"Search", L"Buscador"),
                    settings_.launcher_hotkey && taken_id(kHotkeyLauncher));
    y = ShortcutRow(p, y, L"Win+Alt+A", T(L"Left sidebar (AI, images)", L"Barra izquierda (IA, imágenes)"), taken_id(kHotkeyLeftSidebar));
    y = ShortcutRow(p, y, L"Win+Alt+N", T(L"Right sidebar (quick settings)", L"Barra derecha (ajustes rápidos)"),
                    taken_id(kHotkeyRightSidebar));
    y = ShortcutRow(p, y, L"Win+Alt+I", T(L"Loom settings", L"Configuración de Loom"), taken_id(kHotkeySettings));
    y = ShortcutRow(p, y, L"Ctrl+Win+Shift+W", T(L"Wallpaper carousel", L"Carrusel de fondos de pantalla"), taken_id(kHotkeyWallpapers));
    y = ShortcutRow(p, y, L"Ctrl+Win+Shift+D", T(L"Dark / light mode", L"Modo oscuro / claro"), taken_id(kHotkeyDarkMode));
    y = ShortcutRow(p, y, T(L"Alt+F4 (Desktop)", L"Alt+F4 (Escritorio)"), T(L"Power options overlay", L"Pantalla de opciones de energía"), false);
    y = ShortcutRow(p, y, L"Ctrl+Alt+Shift+Q", T(L"Quit Loom (always active)", L"Salir de Loom (siempre activo)"), false);
    y = Section(p, y + 12.0f, L"open_in_new", T(L"Shortcuts", L"Accesos"));
    y = Links(p, y,
              {{L"settings", T(L"Windows Settings", L"Configuración de Windows")},
               {L"wallpaper", T(L"Wallpaper", L"Fondo de pantalla")},
               {L"format_color_fill", T(L"Windows colors", L"Colores de Windows")},
               {L"folder_open", T(L"Loom data folder", L"Carpeta de datos de Loom")}},
              kLinkSystem);
}

void SettingsWindow::DrawAbout(Painter& p, float& y) {
    p.FillCircle(body_.left + 28.0f, y + 28.0f, 28.0f, colors_.primary_container);
    p.Icon(L"auto_awesome", body_.left + 28.0f, y + 28.0f, 30.0f, colors_.on_primary_container, 1.0f);
    p.Text(L"LoomDesktop", D2D1::RectF(body_.left + 70.0f, y + 4.0f, body_.right, y + 32.0f), colors_.on_layer1,
           Font(iis::font_size::kHuge, 700.0f));
    p.Text(T(L"Version ", L"Versión ") + LOOM_VERSION_WSTRING, D2D1::RectF(body_.left + 70.0f, y + 32.0f, body_.right, y + 54.0f), colors_.subtext,
           Font(iis::font_size::kSmall));
    y += 72.0f;
    y = Paragraph(p, y,
                  T(L"A native desktop for Windows 11 with the look of end-4's illogical-impulse (ii), on its own C++ engine "
                    L"(Direct2D, DirectWrite, DirectComposition). Not affiliated with end-4 or dots-hyprland. MIT license. "
                    L"Dock logos: Simple Icons (CC0); the trademarks belong to their owners.",
                    L"Escritorio nativo para Windows 11 con el aspecto de illogical-impulse (ii) de end-4, sobre un motor propio "
                    L"en C++ (Direct2D, DirectWrite y DirectComposition). No está afiliado a end-4 ni a dots-hyprland. Licencia MIT. "
                    L"Logos del dock: Simple Icons (CC0); las marcas son de sus dueños."),
                  colors_.on_layer1, iis::font_size::kSmall);
    y += 6.0f;
    std::vector<Option> links;
    links.push_back({L"menu_book", T(L"User guide", L"Guía de uso")});
    links.push_back({L"history_edu", T(L"Development log", L"Bitácora")});
    links.push_back({L"code", L"end-4/dots-hyprland"});
    y = Links(p, y, links, kLinkAbout);
    y = Paragraph(p, y, T(L"Shortcuts: Alt+Space search · Win+Alt+A / Win+Alt+N sidebars · Win+Alt+I settings · Esc closes panels",
                          L"Atajos: Alt+Espacio buscador · Win+Alt+A / Win+Alt+N barras laterales · Win+Alt+I configuración · Esc cierra paneles"),
                  colors_.subtext, iis::font_size::kSmaller);
}

// --------------------------------------------------------------------------------------
// Updates page

void SettingsWindow::SetUpdater(UpdateManager* updater) { updater_ = updater; }

void SettingsWindow::OnUpdateChanged() {
    if (IsVisible() && page_ == kUpdatesPage) RequestFrame();
}

void SettingsWindow::OpenUpdates() {
    Open();
    SetPage(kUpdatesPage);
}

void SettingsWindow::RunUpdateAction(int action) {
    if (!updater_) return;
    const auto st = updater_->status();
    switch (action) {
        case kUpdCheck: updater_->CheckNow(); break;
        case kUpdDownload: updater_->Download(); break;
        case kUpdInstall: updater_->InstallNow(); break;
        case kUpdSkip: updater_->Skip(); break;
        case kUpdCancel: updater_->Cancel(); break;
        case kUpdNotes:
            if (!st.page_url.empty()) sys::LaunchShell(st.page_url.c_str());
            break;
        case kUpdAllReleases:
            sys::LaunchShell((std::wstring(L"https://github.com/") + LOOM_REPO_SLUG + L"/releases").c_str());
            break;
        default: break;
    }
    RequestFrame();
}

namespace {

std::wstring Megabytes(uint64_t bytes) {
    wchar_t buf[32]{};
    swprintf_s(buf, L"%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    std::wstring s = buf;
    if (Spanish()) std::replace(s.begin(), s.end(), L'.', L',');
    return s;
}

std::wstring Ago(ULONGLONG tick) {
    if (!tick) return {};
    const ULONGLONG min = (GetTickCount64() - tick) / 60000;
    if (min < 1) return T(L"just now", L"justo ahora");
    if (min < 60) return T(L"", L"hace ") + std::to_wstring(min) + T(L" min ago", L" min");
    const ULONGLONG h = min / 60;
    return T(L"", L"hace ") + std::to_wstring(h) + T(L" h ago", L" h");
}

} // namespace

void SettingsWindow::DrawUpdates(Painter& p, float& y) {
    using State = UpdateManager::State;
    const UpdateManager::Status st = updater_ ? updater_->status() : UpdateManager::Status{};
    const bool installer = !updater_ || updater_->kind() == sys::update::InstallKind::Installer;

    // Hero card: current version, state and progress.
    const float card_h = (st.state == State::Downloading || st.state == State::Applying) ? 104.0f : 86.0f;
    const D2D1_RECT_F card = D2D1::RectF(body_.left - 8.0f, y, body_.right + 8.0f, y + card_h);
    const bool mac = settings_.IsMacOs();
    p.FillRoundRect(card, mac ? 14.0f : iis::rounding::kNormal, SurfaceFill(colors_.layer2));

    const wchar_t* icon = L"system_update_alt";
    ColorRgba badge = colors_.primary_container, on_badge = colors_.on_primary_container;
    std::wstring headline, detail;
    switch (st.state) {
        case State::Idle:
            headline = T(L"Automatic updates", L"Actualizaciones automáticas");
            detail = st.error.empty() ? (settings_.update_auto ? T(L"Loom checks GitHub a little after it starts and every 4 hours.",
                                                                  L"Loom revisa GitHub poco después de iniciar y cada 4 horas.")
                                                               : T(L"Automatic checks are off.", L"La búsqueda automática está apagada."))
                                      : T(L"Last check failed: ", L"La última búsqueda falló: ") + st.error;
            break;
        case State::Checking:
            icon = L"sync";
            headline = T(L"Checking for updates…", L"Buscando actualizaciones…");
            detail = L"github.com/" + std::wstring(LOOM_REPO_SLUG);
            break;
        case State::UpToDate:
            icon = L"verified";
            headline = T(L"Loom is up to date", L"Loom está al día");
            detail = T(L"Checked ", L"Comprobado ") + Ago(st.checked_at);
            break;
        case State::Available:
            icon = L"new_releases";
            badge = colors_.primary;
            on_badge = colors_.on_primary;
            headline = T(L"Version ", L"Versión ") + st.latest + T(L" is available", L" disponible") +
                       (st.prerelease ? L" (beta)" : L"");
            detail = st.skipped ? T(L"You skipped this version. It will not install by itself.",
                                    L"Omitiste esta versión: no se instalará sola.")
                                : (st.total ? Megabytes(st.total) + L" · " : std::wstring()) +
                                      T(L"verified with SHA-256 before installing", L"se verifica con SHA-256 antes de instalar");
            break;
        case State::Downloading:
            icon = L"download";
            headline = T(L"Downloading ", L"Descargando ") + st.latest + L"…";
            detail = st.total ? Megabytes(st.done) + L" / " + Megabytes(st.total) : Megabytes(st.done);
            break;
        case State::Ready:
            icon = L"restart_alt";
            badge = colors_.primary;
            on_badge = colors_.on_primary;
            headline = T(L"Version ", L"Versión ") + st.latest + T(L" is ready", L" lista para instalar");
            detail = settings_.update_auto_install
                         ? T(L"Installs by itself at Loom's next start or while the PC is idle. Or restart now (about 5 s).",
                             L"Se instala sola al próximo inicio de Loom o cuando no uses el PC. O reinicia ahora (unos 5 s).")
                         : T(L"Restart Loom to install it (about 5 s; your apps stay open).",
                             L"Reinicia Loom para instalarla (unos 5 s; tus apps siguen abiertas).");
            break;
        case State::Applying:
            icon = L"install_desktop";
            headline = T(L"Installing ", L"Instalando ") + st.latest + L"…";
            detail = T(L"Loom closes, updates and comes back by itself.", L"Loom se cierra, se actualiza y vuelve solo.");
            break;
        case State::Error:
            icon = L"error";
            badge = colors_.error;
            on_badge = colors_.on_error;
            headline = T(L"The update did not work", L"La actualización no funcionó");
            detail = st.error;
            break;
    }
    const float cx = card.left + 38.0f, cy = card.top + 43.0f;
    p.FillCircle(cx, cy, 24.0f, badge);
    p.Icon(icon, cx, cy, 24.0f, on_badge, 1.0f);
    const float tx = card.left + 76.0f;
    p.Text(headline, D2D1::RectF(tx, card.top + 14.0f, card.right - 110.0f, card.top + 40.0f), colors_.on_layer2,
           Font(iis::font_size::kNormal, 650.0f));
    p.Text(detail, D2D1::RectF(tx, card.top + 40.0f, card.right - 16.0f, card.top + 78.0f), colors_.subtext, Font(11.5f));
    // Version chip on the right.
    {
        const std::wstring chip = L"v" + std::wstring(LOOM_VERSION_WSTRING);
        const FontSpec f = Font(11.0f, 600.0f);
        const float w = Painter::TextWidth(chip, f) + 20.0f;
        const D2D1_RECT_F r = D2D1::RectF(card.right - 14.0f - w, card.top + 16.0f, card.right - 14.0f, card.top + 38.0f);
        p.FillRoundRect(r, iis::rounding::kFull, colors_.secondary_container);
        p.Text(chip, r, colors_.on_secondary_container, f, DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    if (st.state == State::Downloading || st.state == State::Applying) {
        const D2D1_RECT_F track = D2D1::RectF(tx, card.bottom - 22.0f, card.right - 18.0f, card.bottom - 16.0f);
        p.FillRoundRect(track, iis::rounding::kFull, colors_.layer1);
        float frac = st.total ? std::clamp(static_cast<float>(st.done) / static_cast<float>(st.total), 0.0f, 1.0f) : 0.0f;
        if (st.state == State::Applying) frac = 1.0f;
        if (frac > 0.0f) {
            D2D1_RECT_F fill = track;
            fill.right = track.left + std::max(6.0f, (track.right - track.left) * frac);
            p.FillRoundRect(fill, iis::rounding::kFull, colors_.primary);
        }
    }
    y = card.bottom + 10.0f;

    // Buttons for this state.
    update_actions_.clear();
    std::vector<Option> buttons;
    auto add = [&](int action, const wchar_t* ic, std::wstring label) {
        update_actions_.push_back(action);
        buttons.push_back({ic, std::move(label)});
    };
    switch (st.state) {
        case State::Available:
            add(kUpdDownload, L"download", installer ? T(L"Download and install", L"Descargar e instalar")
                                                     : T(L"Download update", L"Descargar actualización"));
            if (!st.page_url.empty()) add(kUpdNotes, L"open_in_new", T(L"What's new", L"Ver novedades"));
            if (!st.skipped) add(kUpdSkip, L"block", T(L"Skip this version", L"Omitir esta versión"));
            break;
        case State::Downloading:
            add(kUpdCancel, L"close", T(L"Cancel", L"Cancelar"));
            break;
        case State::Ready:
            add(kUpdInstall, L"restart_alt", T(L"Restart and update now", L"Reiniciar y actualizar ahora"));
            if (!st.page_url.empty()) add(kUpdNotes, L"open_in_new", T(L"What's new", L"Ver novedades"));
            break;
        case State::Checking:
        case State::Applying:
            break;
        default:
            add(kUpdCheck, L"refresh", T(L"Check for updates", L"Buscar actualizaciones"));
            add(kUpdAllReleases, L"open_in_new", T(L"All releases", L"Todas las versiones"));
            break;
    }
    if (!buttons.empty()) y = Links(p, y, buttons, kLinkUpdate);

    if (!st.notes.empty() && (st.state == State::Available || st.state == State::Downloading || st.state == State::Ready)) {
        y = Section(p, y + 6.0f, L"article", T(L"What's new in ", L"Novedades de la ") + st.latest);
        y = Paragraph(p, y, st.notes, colors_.on_layer1, iis::font_size::kSmaller);
    }

    y = Section(p, y + 8.0f, L"tune", T(L"Preferences", L"Preferencias"));
    y = SwitchRow(p, y, kSwUpdAuto, T(L"Update automatically", L"Actualizar automáticamente"),
                  T(L"Check every 4 hours and download new versions in the background",
                    L"Revisa cada 4 horas y descarga las versiones nuevas en segundo plano"),
                  settings_.update_auto);
    y = SwitchRow(p, y, kSwUpdInstall, T(L"Install by itself", L"Instalar sola"),
                  T(L"At Loom's next start, or after 20 min without using the PC (never during games, full screen or music)",
                    L"Al próximo inicio de Loom, o tras 20 min sin usar el PC (nunca en juegos, pantalla completa ni con música)"),
                  settings_.update_auto_install);
    y = SwitchRow(p, y, kSwUpdBeta, T(L"Beta versions", L"Versiones beta"),
                  T(L"Get pre-releases first (may have bugs)", L"Recibe antes las versiones de prueba (pueden tener fallos)"),
                  settings_.update_beta);
    y = Paragraph(p, y + 4.0f,
                  installer
                      ? T(L"Installed copy: the new installer runs silently, for your user only (no administrator prompt), over the same "
                          L"folder. Your settings, widgets, pins and wallpapers are kept. Every download is checked against the SHA-256 "
                          L"published on GitHub; anything that does not match is thrown away.",
                          L"Copia instalada: el instalador nuevo se ejecuta en silencio, solo para tu usuario (sin pedir administrador), "
                          L"sobre la misma carpeta. Se conservan tus ajustes, widgets, apps fijadas y fondos. Cada descarga se compara con "
                          L"el SHA-256 publicado en GitHub; si no coincide, se descarta.")
                      : T(L"Portable copy: Loom swaps its own files in place and keeps the old ones (*.old) until the next start, rolling "
                          L"back if anything fails. Every download is checked against the SHA-256 published on GitHub.",
                          L"Copia portable: Loom reemplaza sus propios archivos y guarda los anteriores (*.old) hasta el siguiente inicio; "
                          L"si algo falla, vuelve atrás. Cada descarga se compara con el SHA-256 publicado en GitHub."),
                  colors_.subtext, iis::font_size::kSmaller);
}

void SettingsWindow::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    hots_.clear();
    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const float scale = 0.96f + 0.04f * v;
    panel_ = Inset(D2D1::RectF(0, 0, w, h), kElev, kElev);
    // Scale in from the center (ii's window pop-in), with fade.
    const float cx = MidX(panel_), cy = Center(panel_);
    ctx->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale, D2D1::Point2F(cx, cy)));
    const bool mac = settings_.IsMacOs();
    const float rad = mac ? 18.0f : kRadius;
    p.PushOpacity(std::min(1.0f, v * 1.3f));
    if (mac) {
        p.GlassPanel(panel_, rad, colors_.layer0, settings_.dark, 0.92f, true);
    } else {
        p.Shadow(panel_, rad, ColorRgba{0, 0, 0, 0.5f});
        p.FillRoundRect(panel_, rad, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(panel_, rad, colors_.layer0_border, 1.0f);
    }

    // Header: macOS Traffic Lights on top-left or M3E icon + close button on right.
    header_ = D2D1::RectF(panel_.left, panel_.top, panel_.right, panel_.top + kHeaderH);
    if (mac) {
        const D2D1_RECT_F lights_hit = D2D1::RectF(panel_.left + 12.0f, Center(header_) - 12.0f, panel_.left + 74.0f, Center(header_) + 12.0f);
        p.TrafficLights(panel_.left + 22.0f, Center(header_), IsHover(HotId::Close));
        hots_.push_back({lights_hit, HotId::Close, 0, 0});
        p.Text(T(L"System Settings · Loom", L"Ajustes del Sistema · Loom"),
               D2D1::RectF(panel_.left + kRailW, header_.top, panel_.right - 24.0f, header_.bottom),
               colors_.on_layer0, Font(iis::font_size::kSmall, 600.0f));
    } else {
        p.FillCircle(panel_.left + kRailW * 0.5f, Center(header_), 15.0f, colors_.primary_container);
        p.Icon(L"palette", panel_.left + kRailW * 0.5f, Center(header_), 17.0f, colors_.on_primary_container, 1.0f);
        p.Text(T(L"Loom settings", L"Configuración de Loom"), D2D1::RectF(panel_.left + kRailW, header_.top, panel_.right - 64.0f, header_.bottom),
               colors_.on_layer0, Font(iis::font_size::kNormal, 600.0f));
        const D2D1_RECT_F close = D2D1::RectF(panel_.right - 48.0f, Center(header_) - 16.0f, panel_.right - 16.0f, Center(header_) + 16.0f);
        if (IsHover(HotId::Close)) p.FillRoundRect(close, iis::rounding::kFull, colors_.layer0_hover);
        p.Icon(L"close", MidX(close), Center(close), 20.0f, colors_.on_layer0);
        hots_.push_back({close, HotId::Close, 0, 0});
    }

    // Navigation rail with a gliding pill indicator.
    const float rail_top = header_.bottom + 2.0f;
    const float rail_cx = panel_.left + kRailW * 0.5f;
    const ColorRgba mac_blue = settings_.dark ? ColorRgba{0.04f, 0.52f, 1.0f, 1.0f} : ColorRgba{0.0f, 0.48f, 1.0f, 1.0f};
    const D2D1_RECT_F pill = D2D1::RectF(rail_cx - 25.0f, rail_top + rail_y_.value + 3.0f, rail_cx + 25.0f, rail_top + rail_y_.value + 31.0f);
    p.FillRoundRect(pill, mac ? 9.0f : iis::rounding::kFull, mac ? mac_blue : colors_.secondary_container);
    for (int i = 0; i < kPageCount; ++i) {
        const float top = rail_top + i * kRailItemH;
        const D2D1_RECT_F item = D2D1::RectF(panel_.left + 6.0f, top, panel_.left + kRailW - 6.0f, top + kRailItemH - 2.0f);
        const bool cur = i == page_;
        if (!cur && IsHover(HotId::Page, i)) {
            p.FillRoundRect(D2D1::RectF(rail_cx - 25.0f, top + 3.0f, rail_cx + 25.0f, top + 31.0f), mac ? 9.0f : iis::rounding::kFull,
                            mac ? ColorRgba{1.0f, 1.0f, 1.0f, settings_.dark ? 0.10f : 0.45f} : colors_.layer0_hover);
        }
        const ColorRgba ic_col = cur ? (mac ? ColorRgba{1.0f, 1.0f, 1.0f, 1.0f} : colors_.on_secondary_container) : colors_.on_layer0;
        p.Icon(kPages[i].icon, rail_cx, top + 17.0f, 20.0f, ic_col, cur ? 1.0f : 0.0f);
        p.Text(T(kPages[i].en, kPages[i].es), D2D1::RectF(item.left, top + 33.0f, item.right, top + 51.0f), colors_.on_layer0,
               Font(11.0f, cur ? 600.0f : 400.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        hots_.push_back({item, HotId::Page, i, 0});
    }

    // Page card
    page_rect_ = D2D1::RectF(panel_.left + kRailW, header_.bottom, panel_.right - 14.0f, panel_.bottom - 14.0f);
    if (mac) {
        p.FillRoundRect(page_rect_, 14.0f, ColorRgba{1.0f, 1.0f, 1.0f, (settings_.dark ? 0.05f : 0.48f) * SurfaceOpacity()});
        p.StrokeRoundRect(page_rect_, 14.0f, ColorRgba{1.0f, 1.0f, 1.0f, settings_.dark ? 0.10f : 0.65f}, 1.0f);
    } else {
        p.FillRoundRect(page_rect_, iis::rounding::kNormal, SurfaceFill(colors_.layer1));
    }
    const float page_w = page_rect_.right - page_rect_.left;
    const float body_w = std::min(kBodyMaxW, page_w - 56.0f);
    body_ = D2D1::RectF(page_rect_.left + (page_w - body_w) * 0.5f, page_rect_.top, page_rect_.left + (page_w - body_w) * 0.5f + body_w,
                        page_rect_.bottom);

    p.PushRoundMask(page_rect_, iis::rounding::kNormal);
    const size_t page_hots_from = hots_.size();
    const float start = page_rect_.top + 22.0f - scroll_.value;
    float y = start;
    switch (page_) {
        case 0: DrawStyle(p, y); break;
        case 1: DrawBar(p, y); break;
        case 2: DrawDock(p, y); break;
        case 3: DrawExtras(p, y); break;
        case 4: DrawSystem(p, y); break;
        case kUpdatesPage: DrawUpdates(p, y); break;
        default: DrawAbout(p, y); break;
    }
    content_h_ = (y - start) + 44.0f;
    const float overflow = std::max(0.0f, content_h_ - (page_rect_.bottom - page_rect_.top));
    if (scroll_.target > overflow) scroll_.SetTarget(overflow);
    // Scroll indicator
    if (overflow > 0.0f) {
        const float track_h = page_rect_.bottom - page_rect_.top - 24.0f;
        const float thumb_h = std::max(30.0f, track_h * (page_rect_.bottom - page_rect_.top) / content_h_);
        const float ty = page_rect_.top + 12.0f + (track_h - thumb_h) * (scroll_.value / overflow);
        p.FillRoundRect(D2D1::RectF(page_rect_.right - 8.0f, ty, page_rect_.right - 4.0f, ty + thumb_h), 2.0f, colors_.outline_variant);
    }
    p.PopLayer();
    // Controls scrolled out of the card are not clickable.
    for (size_t i = page_hots_from; i < hots_.size(); ++i) {
        D2D1_RECT_F& r = hots_[i].rect;
        r.top = std::max(r.top, page_rect_.top);
        r.bottom = std::min(r.bottom, page_rect_.bottom);
        if (r.bottom <= r.top) r = D2D1::RectF(0, 0, 0, 0);
    }

    p.PopLayer();
    ctx->SetTransform(D2D1::Matrix3x2F::Identity());
}

} // namespace loom::shell
