#include "ii_bar.h"
#include "seasonal.h"
#include "shell_layout.h"
#include "start_icons.h"
#include "strings.h"

#include "loom/core/log.h"
#include "loom/sys/secrets.h"
#include "loom/sys/wallpaper.h"

#include <shellapi.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr UINT_PTR kClockTimer = 1;
constexpr UINT_PTR kMediaTimer = 2;
constexpr UINT_PTR kFullscreenWatchTimer = 3;
constexpr int kQuitHotkey = 1;
constexpr UINT kWmWallpaperSeed = WM_APP + 31;

// ii geometry (Workspaces.qml, BarGroup.qml, BarContent.qml)
constexpr float kSlot = 26.0f;
constexpr float kActiveMargin = 2.0f;
constexpr float kActiveSize = kSlot - kActiveMargin * 2.0f;
constexpr float kGroupPadding = 5.0f;
constexpr float kGroupInset = 4.0f;    // BarGroup background top/bottom margin
constexpr float kWsPadding = 4.0f;
constexpr float kMiddleSpacing = 4.0f;
constexpr float kRing = 20.0f;
constexpr float kUtilButton = 26.0f;
// ii's SysTray: 20 px items, 15 px column spacing, a 24 px overflow button, "•" separator.
constexpr float kTrayIcon = 20.0f;
constexpr float kTraySpacing = 15.0f;
constexpr float kTrayMore = 24.0f;
constexpr float kTrayToIndicators = 6.0f;
constexpr int kMinWorkspaceSlots = 5;
constexpr int kMaxWorkspaceSlots = 10;

FontSpec Font(float size, float weight = 400.0f) {
    return FontSpec{fonts::kMain, size, weight, -1.0f};
}

std::wstring FormatTime(const SYSTEMTIME& st, bool h24) {
    wchar_t buf[32]{};
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, h24 ? L"HH:mm" : L"h:mm tt", buf, 32);
    return buf;
}

std::wstring FormatDate(const SYSTEMTIME& st) {
    wchar_t buf[64]{};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, L"ddd, dd/MM", buf, 64, nullptr);
    return buf;
}

void PressWinTab() {
    INPUT in[4]{};
    for (auto& i : in) i.type = INPUT_KEYBOARD;
    in[0].ki.wVk = VK_LWIN;
    in[1].ki.wVk = VK_TAB;
    in[2].ki.wVk = VK_TAB;
    in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].ki.wVk = VK_LWIN;
    in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, in, sizeof(INPUT));
}

std::wstring BatteryIcon(const sys::BatteryState& b) {
    if (b.charging || b.plugged) return L"battery_charging_full";
    if (b.saver) return L"battery_saver";
    if (b.percent >= 95) return L"battery_full";
    const int bars = std::clamp(b.percent * 7 / 100, 0, 6);
    return L"battery_" + std::to_wstring(bars) + L"_bar";
}

} // namespace

// --------------------------------------------------------------------------------------
// ScreenCornerWindow

void ScreenCornerWindow::SetColor(const ColorRgba& c) {
    if (c.r == color_.r && c.g == color_.g && c.b == color_.b && c.a == color_.a) return;
    color_ = c;
    RequestFrame();
}

void ScreenCornerWindow::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    p.ScreenCorner(D2D1::RectF(0, 0, w, h), corner_, color_);
}

// --------------------------------------------------------------------------------------
// IiBar: lifecycle

IiBar::IiBar(Services& services, uint32_t seed_argb) : services_(services), seed_(seed_argb), wallpaper_seed_(seed_argb) {
    colors_ = colors_to_ = colors_from_ = iis::DeriveColors(GenerateColorScheme(seed_, dark_, SchemeVariant::TonalSpot));
}

IiBar::~IiBar() {
    foreground_.Stop();
    appbar_.Unregister();
}

bool IiBar::Init() {
    const POINT origin{0, 0};
    HMONITOR monitor = MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    monitor_ = mi.rcMonitor;
    UINT dpi_x = 96, dpi_y = 96;
    dpi_x = loom::m3e::LoomDpiForMonitor(monitor);
    (void)dpi_y;
    const float scale = static_cast<float>(dpi_x) / 96.0f;
    const int bar_px = static_cast<int>(std::lround(iis::sizes::kBarHeight * scale));
    const int corner_px = static_cast<int>(std::lround(iis::rounding::kScreen * scale));

    if (!Create(L"LoomDesktop Bar", monitor_.left, monitor_.top, monitor_.right - monitor_.left, bar_px, dpi_x)) {
        return false;
    }

    WindowOptions corner_opts;
    corner_opts.click_through = true;
    // The rounded screen corners sit where the bar meets the work area: under it, or above it
    // with the bar at the bottom (Windows Glass layout).
    corner_left_ = std::make_unique<ScreenCornerWindow>(g_flipped ? Corner::BottomLeft : Corner::TopLeft);
    corner_right_ = std::make_unique<ScreenCornerWindow>(g_flipped ? Corner::BottomRight : Corner::TopRight);
    corner_left_->Create(L"LoomDesktop Corner", monitor_.left, monitor_.top + bar_px, corner_px, corner_px, dpi_x, corner_opts);
    corner_right_->Create(L"LoomDesktop Corner", monitor_.right - corner_px, monitor_.top + bar_px, corner_px, corner_px, dpi_x, corner_opts);

    appbar_.Register(Hwnd());
    Reposition();

    corner_left_->SetColor(colors_.layer0);
    corner_right_->SetColor(colors_.layer0);
    Show();
    if (show_corners_) {
        corner_left_->Show();
        corner_right_->Show();
    }
    return true;
}

void IiBar::OnCreated() {
    RegisterHotKey(Hwnd(), kQuitHotkey, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'Q');
    sys::RegisterBatteryNotifications(Hwnd());
    battery_ = sys::ReadBattery();

    SYSTEMTIME st{};
    GetLocalTime(&st);
    time_text_ = FormatTime(st, clock_24h_);
    date_text_ = FormatDate(st);
    ArmClockTimer();

    services_.desktops.Start(services_.thread, Hwnd());
    services_.media.Start(services_.thread, Hwnd());
    services_.audio.Start(services_.thread, Hwnd());
    services_.network.Start(services_.thread, Hwnd());
    services_.notifications.Start(services_.thread, Hwnd());
    services_.resources.Start(services_.thread, Hwnd());

    tray_overflow_ = std::make_unique<TrayOverflow>();
    if (tray_overflow_->Init(colors_)) {
        tray_overflow_->SetMonochrome(tray_mono_);
        tray_overflow_->on_click = [this](const std::wstring& key, sys::TrayHost::Click click) { SendTrayClick(key, click); };
        tray_overflow_->on_hover = [this](const std::wstring& key, const std::wstring& tip, int x, int top) {
            if (key.empty()) {
                HideTrayTip();
                return;
            }
            if (tray_tip_) tray_tip_->ShowText(tip, x, top);
            if (tray_host_) {
                POINT pt{};
                GetCursorPos(&pt);
                tray_host_->Send(key, sys::TrayHost::Click::Hover, pt);
            }
        };
        tray_overflow_->on_closed = [this] { RequestFrame(); };
        tray_overflow_->on_drag = [this](const std::wstring& key, POINT pt, TrayOverflow::DragPhase phase) {
            switch (phase) {
                case TrayOverflow::DragPhase::Start:
                    TrayDragStart(key, true);
                    TrayDragMove(pt);
                    break;
                case TrayOverflow::DragPhase::Move:
                    TrayDragMove(pt);
                    break;
                case TrayOverflow::DragPhase::Drop:
                    TrayDragMove(pt);
                    TrayDragEnd(true);
                    break;
                case TrayOverflow::DragPhase::Cancel:
                    TrayDragEnd(false);
                    break;
            }
        };
    } else {
        tray_overflow_.reset();
    }
    tray_tip_ = std::make_unique<TrayTooltip>();
    if (!tray_tip_->Init(colors_)) tray_tip_.reset();

    foreground_.Start([this](const sys::ActiveWindowInfo& info) {
        active_ = info;
        services_.desktops.RequestRefresh();
        if (on_foreground) on_foreground(info);
        RequestFrame();
    });
}

void IiBar::ApplyLayout() {
    if (corner_left_) corner_left_->SetCorner(g_flipped ? Corner::BottomLeft : Corner::TopLeft);
    if (corner_right_) corner_right_->SetCorner(g_flipped ? Corner::BottomRight : Corner::TopRight);
    Reposition();
    RequestFrame();
}

void IiBar::Reposition() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    monitor_ = mi.rcMonitor;
    UINT dpi_x = 96, dpi_y = 96;
    dpi_x = loom::m3e::LoomDpiForMonitor(monitor);
    (void)dpi_y;
    SetDpi(dpi_x);
    const float scale = DpiScale();
    const int bar_px = static_cast<int>(std::lround(iis::sizes::kBarHeight * scale));
    const int corner_px = static_cast<int>(std::lround(iis::rounding::kScreen * scale));

    const RECT granted = g_flipped ? appbar_.ReserveBottom(monitor_, bar_px) : appbar_.ReserveTop(monitor_, bar_px);
    SetBounds(granted.left, granted.top, granted.right - granted.left, granted.bottom - granted.top);

    const int corner_y = g_flipped ? granted.top - corner_px : granted.bottom;
    if (corner_left_) {
        corner_left_->SetDpi(dpi_x);
        corner_left_->SetBounds(monitor_.left, corner_y, corner_px, corner_px);
    }
    if (corner_right_) {
        corner_right_->SetDpi(dpi_x);
        corner_right_->SetBounds(monitor_.right - corner_px, corner_y, corner_px, corner_px);
    }
}

void IiBar::SetTheme(uint32_t seed, bool dark) {
    seed_ = seed;
    dark_ = dark;
    colors_from_ = colors_;
    colors_to_ = iis::DeriveColors(GenerateColorScheme(seed_, dark_, variant_, contrast_));
    theme_t_.Snap(0.0f);
    theme_t_.SetTarget(1.0f);
    RequestFrame();
}

void IiBar::ToggleDark() {
    SetTheme(seed_, !dark_);
    if (on_dark_changed) on_dark_changed(dark_);
}

void IiBar::ApplySettings(const LoomSettings& s, bool animate) {
    use_wallpaper_ = s.wallpaper_color;
    start_icon_ = s.dock_icon;
    christmas_ = s.Christmas();
    accent_ = s.accent;
    variant_ = s.variant;
    contrast_ = s.ContrastLevel();
    const uint32_t seed = use_wallpaper_ ? wallpaper_seed_ : accent_;
    if (animate) {
        SetTheme(seed, s.dark);
    } else {
        seed_ = seed;
        dark_ = s.dark;
        colors_ = colors_from_ = colors_to_ = iis::DeriveColors(GenerateColorScheme(seed_, dark_, variant_, contrast_));
        theme_t_.Snap(1.0f);
        if (on_theme) on_theme(colors_);
        if (corner_left_) corner_left_->SetColor(colors_.layer0);
        if (corner_right_) corner_right_->SetColor(colors_.layer0);
        ThemePopups();
    }
    tray_mono_ = s.tray_monochrome;
    if (tray_overflow_) tray_overflow_->SetMonochrome(tray_mono_);

    if (clock_24h_ != s.clock_24h) {
        clock_24h_ = s.clock_24h;
        SYSTEMTIME st{};
        GetLocalTime(&st);
        time_text_ = FormatTime(st, clock_24h_);
    }
    show_util_ = s.utility_buttons;
    show_corners_ = s.screen_corners;
    macos_mode_ = (s.ui_preset == "macos");
    if (tray_overflow_) tray_overflow_->SetMacOsMode(macos_mode_, dark_);
    if (tray_tip_) tray_tip_->SetMacOsMode(macos_mode_, dark_);
    bar_style_ = std::clamp(s.bar_style, 0, 2);
    bar_transparency_ = std::clamp(s.bar_transparency, 0, 80);
    bar_center_mode_ = std::clamp(s.bar_center_mode, 0, 1);
    ParseBarLayout(s.bar_order, s.bar_hidden);
    UpdateCornersVisibility();
    RequestFrame();
}

void IiBar::UpdateCornersVisibility() {
    if (!corner_left_ || !corner_right_) return;
    const bool want = show_corners_ && (!hidden_for_fullscreen_ || start_open_) && bar_style_ == 0 && bar_transparency_ == 0 && !macos_mode_;
    if (want) {
        corner_left_->Show();
        corner_right_->Show();
    } else {
        corner_left_->Hide();
        corner_right_->Hide();
    }
}

void IiBar::ParseBarLayout(const std::string& order_csv, const std::string& hidden_csv) {
    auto id_to_mod = [](const std::string& tok) -> int {
        if (tok == "left") return static_cast<int>(BarMod::Left);
        if (tok == "media" || tok == "resources") return static_cast<int>(BarMod::Media);
        if (tok == "workspaces") return static_cast<int>(BarMod::Workspaces);
        if (tok == "clock" || tok == "utils") return static_cast<int>(BarMod::Clock);
        if (tok == "right" || tok == "tray" || tok == "indicators") return static_cast<int>(BarMod::Right);
        return -1;
    };
    std::array<bool, 5> seen{};
    size_t pos = 0, out_i = 0;
    while (pos <= order_csv.size() && out_i < 5) {
        const size_t comma = order_csv.find(',', pos);
        const std::string tok = order_csv.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
        const int m = id_to_mod(tok);
        if (m >= 0 && !seen[static_cast<size_t>(m)]) {
            seen[static_cast<size_t>(m)] = true;
            bar_order_[out_i++] = static_cast<BarMod>(m);
        }
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    for (int m = 0; m < 5 && out_i < 5; ++m) {
        if (!seen[static_cast<size_t>(m)]) bar_order_[out_i++] = static_cast<BarMod>(m);
    }

    bar_hidden_.fill(false);
    pos = 0;
    while (pos <= hidden_csv.size()) {
        const size_t comma = hidden_csv.find(',', pos);
        const std::string tok = hidden_csv.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
        const int m = id_to_mod(tok);
        if (m >= 0) bar_hidden_[static_cast<size_t>(m)] = true;
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    // Always keep at least one module visible.
    if (std::all_of(bar_hidden_.begin(), bar_hidden_.end(), [](bool h) { return h; })) {
        bar_hidden_[static_cast<size_t>(BarMod::Clock)] = false;
    }
}

std::string IiBar::SerializeBarOrder() const {
    static constexpr const char* kNames[5] = {"left", "media", "workspaces", "clock", "right"};
    std::string out;
    for (size_t i = 0; i < 5; ++i) {
        if (i) out += ',';
        out += kNames[static_cast<size_t>(bar_order_[i])];
    }
    return out;
}

std::string IiBar::SerializeBarHidden() const {
    static constexpr const char* kNames[5] = {"left", "media", "workspaces", "clock", "right"};
    std::string out;
    for (size_t i = 0; i < 5; ++i) {
        if (!bar_hidden_[i]) continue;
        if (!out.empty()) out += ',';
        out += kNames[i];
    }
    return out;
}

void IiBar::SetEditMode(bool on) {
    if (edit_mode_ == on) return;
    edit_mode_ = on;
    edit_drag_mod_ = -1;
    edit_dragging_ = false;
    edit_hover_mod_ = -1;
    if (!edit_mode_ && on_bar_layout_changed) {
        on_bar_layout_changed(SerializeBarOrder(), SerializeBarHidden());
    }
    RequestFrame();
}

int IiBar::HitModule(float x) const {
    for (int m = 0; m < 5; ++m) {
        if (!layout_.mod_visible[static_cast<size_t>(m)]) continue;
        const D2D1_RECT_F& r = layout_.mod_rects[static_cast<size_t>(m)];
        if (r.right > r.left && x >= r.left && x <= r.right) return m;
    }
    return -1;
}

void IiBar::SetStartOpen(bool open) {
    if (open == start_open_) return;
    start_open_ = open;
    UpdateBarVisibility();
}

void IiBar::UpdateBarVisibility() {
    const bool hide_now = hidden_for_fullscreen_ && !start_open_;
    if (hide_now) {
        HideTrayTip();
        if (tray_overflow_) tray_overflow_->Dismiss();
        Hide();
        if (corner_left_) corner_left_->Hide();
        if (corner_right_) corner_right_->Hide();
    } else {
        Show();
        if (start_open_ && Hwnd()) {
            SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        UpdateCornersVisibility();
        RequestFrame();
    }
}

bool IiBar::ForegroundCoversMonitor() const {
    const HWND fg = GetForegroundWindow();
    if (!fg || !IsWindowVisible(fg) || IsIconic(fg)) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId()) return false;
    wchar_t cls[64]{};
    GetClassNameW(fg, cls, ARRAYSIZE(cls));
    if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Shell_TrayWnd") == 0) return false;
    RECT r{};
    GetWindowRect(fg, &r);
    // Exclusive or borderless full screen: the window covers the whole primary monitor.
    return r.left <= monitor_.left && r.top <= monitor_.top && r.right >= monitor_.right && r.bottom >= monitor_.bottom;
}

void IiBar::CheckFullscreenNow() {
    if (hidden_for_fullscreen_ || !ForegroundCoversMonitor()) return;
    loom::core::LogInfo(L"Started during a full-screen app: staying out of the way");
    fullscreen_guessed_ = true;
    SetFullscreenHidden(true);
    // Explorer never told us it began, so it may not tell us it ended: watch for it.
    SetTimer(Hwnd(), kFullscreenWatchTimer, 1000, nullptr);
}

void IiBar::SetFullscreenHidden(bool hidden) {
    if (hidden == hidden_for_fullscreen_) return;
    hidden_for_fullscreen_ = hidden;
    if (on_fullscreen) on_fullscreen(hidden);
    UpdateBarVisibility();
}

void IiBar::ArmClockTimer() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    // Wake once per minute, right after it turns: the bar shows HH:mm.
    const UINT ms = (60 - st.wSecond) * 1000 - st.wMilliseconds + 30;
    SetTimer(Hwnd(), kClockTimer, ms, nullptr);
}

void IiBar::UpdateMediaTimer() {
    // The progress ring moves only while something plays: a 1 s tick then, none otherwise.
    if (media_.playing && media_.duration_s > 0.0) {
        SetTimer(Hwnd(), kMediaTimer, 1000, nullptr);
    } else {
        KillTimer(Hwnd(), kMediaTimer);
    }
}

// --------------------------------------------------------------------------------------
// Messages and state

bool IiBar::OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    static const UINT kOpenSettingsMsg = RegisterWindowMessageW(L"LoomDesktop.OpenSettings");
    if (msg == kOpenSettingsMsg) {
        if (wp == 1 && on_open_welcome) {
            on_open_welcome();
        } else if (on_open_settings) {
            on_open_settings();
        }
        result = 0;
        return true;
    }
    // Explorer restarted (or started after Loom, at login): it forgot every app bar, so the
    // space Loom reserves is gone and maximized windows would cover it. Register again.
    static const UINT kTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    if (msg == kTaskbarCreated) {
        Reposition();
        return false;
    }
    switch (msg) {
        case sys::AppBar::kCallbackMessage:
            if (wp == ABN_POSCHANGED) {
                Reposition();
            } else if (wp == ABN_FULLSCREENAPP) {
                fullscreen_guessed_ = false;  // Explorer is tracking it again
                SetFullscreenHidden(lp != 0);
            }
            result = 0;
            return true;

        case WM_WINDOWPOSCHANGED:
            appbar_.OnWindowPosChanged();
            return false;

        case WM_CAPTURECHANGED:
            // Another window took the mouse mid-drag: give up (a plain release ends in OnPointerUp).
            if (tray_drag_.active && !tray_drag_.from_overflow && reinterpret_cast<HWND>(lp) != nullptr &&
                reinterpret_cast<HWND>(lp) != Hwnd()) {
                TrayDragEnd(false);
            }
            return false;

        case WM_DISPLAYCHANGE:
            Reposition();
            return false;

        case WM_DPICHANGED:
            Reposition();
            result = 0;
            return true;

        case WM_SETTINGCHANGE:
            if (wp == SPI_SETDESKWALLPAPER) {
                const HWND hwnd = Hwnd();
                const uint32_t fallback = seed_;
                services_.thread.Post([hwnd, fallback] {
                    const uint32_t seed = sys::ExtractWallpaperSeedArgb(sys::GetCurrentWallpaperPath(), fallback);
                    PostMessageW(hwnd, kWmWallpaperSeed, seed, 0);
                });
            }
            return false;

        case kWmWallpaperSeed:
            wallpaper_seed_ = static_cast<uint32_t>(wp);
            if (use_wallpaper_ && wallpaper_seed_ != seed_) SetTheme(wallpaper_seed_, dark_);
            if (on_wallpaper_seed) on_wallpaper_seed(wallpaper_seed_);
            result = 0;
            return true;

        case WM_POWERBROADCAST:
            battery_ = sys::ReadBattery();
            if (on_battery) on_battery(battery_);
            RequestFrame();
            result = TRUE;
            return true;

        case WM_HOTKEY:
            if (wp == kQuitHotkey) Close();
            result = 0;
            return true;

        case WM_DESTROY:
            appbar_.Unregister();
            UnregisterHotKey(Hwnd(), kQuitHotkey);
            PostQuitMessage(0);
            return false;

        default:
            return false;
    }
}

void IiBar::OnSystemStateDirty() {
    if (auto d = services_.desktops.state.Consume()) {
        if (d->current != desktops_.current || !d->count) {
            ws_lead_.SetTarget(static_cast<float>(d->current));
            ws_trail_.SetTarget(static_cast<float>(d->current));
        }
        desktops_ = *d;
    }
    if (auto m = services_.media.state.Consume()) {
        media_ = std::move(*m);
        UpdateMediaTimer();
        if (on_media) on_media(media_);
    }
    if (auto a = services_.audio.state.Consume()) {
        audio_ = *a;
        mute_reveal_.SetTarget(audio_.has_output && audio_.muted ? 1.0f : 0.0f);
        mic_reveal_.SetTarget(audio_.has_input && audio_.mic_muted ? 1.0f : 0.0f);
        if (on_audio) on_audio(audio_);
    }
    if (auto n = services_.network.state.Consume()) {
        network_ = std::move(*n);
        if (on_network) on_network(network_);
    }
    if (auto r = services_.resources.state.Consume()) {
        resources_ = *r;
        if (on_resources) on_resources(resources_);
    }
    if (auto n = services_.notifications.state.Consume()) {
        if (on_notifications) on_notifications(*n);
    }

    // ii: swap and CPU make room for the song while something is playing.
    const bool has_track = media_.has_session && !media_.title.empty();
    swap_shown_.SetTarget(has_track || resources_.swap <= 0.0f ? 0.0f : 1.0f);
    cpu_shown_.SetTarget(has_track ? 0.0f : 1.0f);
    RequestFrame();
}

void IiBar::OnTimer(UINT_PTR id) {
    if (id == kClockTimer) {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        time_text_ = FormatTime(st, clock_24h_);
        date_text_ = FormatDate(st);
        ArmClockTimer();
        RequestFrame();
    } else if (id == kMediaTimer) {
        RequestFrame();
    } else if (id == kFullscreenWatchTimer) {
        if (!fullscreen_guessed_ || !hidden_for_fullscreen_) {
            KillTimer(Hwnd(), kFullscreenWatchTimer);
        } else if (!ForegroundCoversMonitor()) {
            fullscreen_guessed_ = false;
            KillTimer(Hwnd(), kFullscreenWatchTimer);
            SetFullscreenHidden(false);
        }
    }
}

bool IiBar::OnTick(float dt) {
    bool active = false;
    if (!theme_t_.IsSettled() || theme_t_.value < 1.0f) {
        active |= theme_t_.Step(dt);
        colors_ = iis::Lerp(colors_from_, colors_to_, std::clamp(theme_t_.value, 0.0f, 1.0f));
        if (corner_left_) corner_left_->SetColor(colors_.layer0);
        if (corner_right_) corner_right_->SetColor(colors_.layer0);
        if (on_theme) on_theme(colors_);
        ThemePopups();
    }
    for (SpringValue* s : {&tray_more_hover_, &left_hover_, &right_hover_, &media_hover_, &clock_hover_, &ws_lead_, &ws_trail_,
                           &hover_lead_, &hover_trail_, &hover_alpha_, &swap_shown_, &cpu_shown_,
                           &mute_reveal_, &mic_reveal_, &util_hover_[0], &util_hover_[1]}) {
        active |= s->Step(dt);
    }
    return active;
}

// --------------------------------------------------------------------------------------
// Layout and hit testing

float IiBar::IndicatorsContentWidth() const {
    constexpr float kIcon = iis::font_size::kLarger;
    constexpr float kSpacing = 15.0f;
    return (kIcon + kSpacing) * mute_reveal_.value + (kIcon + kSpacing) * mic_reveal_.value + kIcon;
}

IiBar::Layout IiBar::ComputeLayout(float width, float height) const {
    Layout l;
    l.width = width;
    l.height = height;
    l.form = width <= iis::sizes::kBarHellaShortenScreenWidthThreshold ? 2
           : width <= iis::sizes::kBarShortenScreenWidthThreshold     ? 1
                                                                       : 0;
    const float side = l.form == 2 ? iis::sizes::kBarCenterSideModuleWidthHellaShortened
                     : l.form == 1 ? iis::sizes::kBarCenterSideModuleWidthShortened
                                   : iis::sizes::kBarCenterSideModuleWidth;
    l.ws_slots = (bar_center_mode_ == 0)
                     ? 4
                     : std::clamp(std::max(desktops_.count + 1, kMinWorkspaceSlots), 1, kMaxWorkspaceSlots);
    const float ws_w = l.ws_slots * kSlot + kWsPadding * 2.0f;

    const bool floating = (bar_style_ == 1);
    const bool islands = (bar_style_ == 2);
    const float pad_x = floating ? 14.0f : (islands ? 10.0f : iis::rounding::kScreen);
    const float gt = floating ? 5.0f : (islands ? 3.5f : kGroupInset);
    const float gb = height - gt;
    l.bar_frame = floating ? D2D1::RectF(8.0f, 3.0f, width - 8.0f, height - 3.0f) : D2D1::RectF(0.0f, 0.0f, width, height);

    const bool is_default_order =
        bar_order_[0] == BarMod::Left && bar_order_[1] == BarMod::Media && bar_order_[2] == BarMod::Workspaces &&
        bar_order_[3] == BarMod::Clock && bar_order_[4] == BarMod::Right;
    const bool all_visible = std::none_of(bar_hidden_.begin(), bar_hidden_.end(), [](bool h) { return h; });

    for (int m = 0; m < 5; ++m) l.mod_visible[static_cast<size_t>(m)] = edit_mode_ || !bar_hidden_[static_cast<size_t>(m)];

    // Helper: populate sub-rects for a module given its outer box `r`.
    const float cy = height * 0.5f;
    const float w100 = Painter::TextWidth(L"100", Font(iis::font_size::kSmall));
    const float res_w = kRing + 2.0f + w100;
    const float ind_w = IndicatorsContentWidth() + 20.0f;
    const int tray_count = static_cast<int>(tray_bar_.size());
    const bool need_more = tray_over_base_ > 0;

    auto populate_module = [&](BarMod mod, D2D1_RECT_F r) {
        l.mod_rects[static_cast<size_t>(mod)] = r;
        switch (mod) {
            case BarMod::Left:
                l.left_button = D2D1::RectF(r.left + 4.0f, cy - 15.0f, r.left + 38.0f, cy + 15.0f);
                l.active_window = D2D1::RectF(l.left_button.right + 8.0f, 0.0f,
                                              std::max(l.left_button.right + 8.0f, r.right - 8.0f), height);
                break;
            case BarMod::Media: {
                l.left_group = r;
                float x = r.left + kGroupPadding + 4.0f;
                l.resources_left = x;
                x += res_w;
                x += (6.0f + res_w) * swap_shown_.value;
                x += (6.0f + res_w) * cpu_shown_.value;
                x += 4.0f;
                l.media = D2D1::RectF(x, gt, std::max(x, r.right - kGroupPadding), gb);
                break;
            }
            case BarMod::Workspaces:
                l.ws_group = r;
                l.ws_x0 = r.left + kWsPadding;
                break;
            case BarMod::Clock: {
                l.right_group = r;
                float right = r.right - kGroupPadding;
                if (battery_.present && l.form < 2) {
                    const float bw = iis::font_size::kLarge + 2.0f + w100 + 6.0f;
                    l.battery = D2D1::RectF(right - bw, gt, right, gb);
                    right = l.battery.left - 4.0f;
                }
                if (l.form == 0 && show_util_) {
                    right -= 4.0f;
                    for (int i = 1; i >= 0; --i) {
                        l.util[static_cast<size_t>(i)] =
                            D2D1::RectF(right - kUtilButton, cy - kUtilButton * 0.5f, right, cy + kUtilButton * 0.5f);
                        right -= kUtilButton + 4.0f;
                    }
                }
                l.clock = D2D1::RectF(r.left + kGroupPadding, gt, std::max(r.left + kGroupPadding, right), gb);
                break;
            }
            case BarMod::Right: {
                l.indicators = D2D1::RectF(std::max(r.left + 4.0f, r.right - ind_w - 4.0f), cy - 15.0f, r.right - 4.0f, cy + 15.0f);
                l.tray.clear();
                l.tray_more = D2D1_RECT_F{};
                l.tray_dot_x = 0.0f;
                if ((tray_count > 0 || need_more || tray_drag_.active) && l.form == 0) {
                    const float dot_w = Painter::TextWidth(L"•", Font(iis::font_size::kLarger));
                    l.tray_dot_x = l.indicators.left - kTrayToIndicators - dot_w;
                    const float tr = l.tray_dot_x - kTraySpacing;
                    const float avail = tr - (r.left + 6.0f);
                    const float step = kTrayIcon + kTraySpacing;
                    int fit = static_cast<int>(std::floor((avail + kTraySpacing) / step));
                    if (fit < tray_count || need_more) fit = static_cast<int>(std::floor((avail - kTrayMore) / step));
                    fit = std::clamp(fit, 0, tray_count);
                    float tx = tr - (fit > 0 ? fit * step - kTraySpacing : 0.0f);
                    if (fit < tray_count || need_more) {
                        const float mx = tx - (fit > 0 ? kTraySpacing : 0.0f) - kTrayMore;
                        l.tray_more = D2D1::RectF(mx, cy - kTrayMore * 0.5f, mx + kTrayMore, cy + kTrayMore * 0.5f);
                    } else if (tray_drag_.active) {
                        const float mx = std::max(r.left + 4.0f, tx - (fit > 0 ? 6.0f : 0.0f) - kTrayMore);
                        l.tray_more = D2D1::RectF(mx, cy - kTrayMore * 0.5f, mx + kTrayMore, cy + kTrayMore * 0.5f);
                    }
                    for (int i = 0; i < fit; ++i) {
                        l.tray.push_back(D2D1::RectF(tx, cy - kTrayIcon * 0.5f, tx + kTrayIcon, cy + kTrayIcon * 0.5f));
                        tx += step;
                    }
                }
                break;
            }
        }
    };

    if (is_default_order && all_visible && !edit_mode_) {
        const float total = side + kMiddleSpacing + ws_w + kMiddleSpacing + side;
        const float x0 = std::round((width - total) * 0.5f);
        l.middle = D2D1::RectF(x0, 0.0f, x0 + total, height);
        const D2D1_RECT_F r_media = D2D1::RectF(x0, gt, x0 + side, gb);
        const D2D1_RECT_F r_ws = D2D1::RectF(r_media.right + kMiddleSpacing, gt, r_media.right + kMiddleSpacing + ws_w, gb);
        const D2D1_RECT_F r_clock = D2D1::RectF(r_ws.right + kMiddleSpacing, gt, r_ws.right + kMiddleSpacing + side, gb);
        const D2D1_RECT_F r_left = D2D1::RectF(pad_x - 4.0f, gt, std::max(pad_x + 48.0f, l.middle.left - 10.0f), gb);
        const D2D1_RECT_F r_right = D2D1::RectF(std::min(width - pad_x - ind_w - 8.0f, l.middle.right + 10.0f), gt, width - pad_x + 4.0f, gb);
        populate_module(BarMod::Left, r_left);
        populate_module(BarMod::Media, r_media);
        populate_module(BarMod::Workspaces, r_ws);
        populate_module(BarMod::Clock, r_clock);
        populate_module(BarMod::Right, r_right);
        // Keep tight pill width on Left & Right in Islands mode.
        if (islands) {
            const float right_inner = l.tray_more.right > l.tray_more.left ? l.tray_more.left - 8.0f
                                    : !l.tray.empty() ? l.tray.front().left - 8.0f
                                                      : l.indicators.left - 4.0f;
            l.mod_rects[static_cast<size_t>(BarMod::Right)] =
                D2D1::RectF(std::max(r_right.left, right_inner), gt, r_right.right, gb);
        }
        return l;
    }

    // Dynamic custom-ordered / edited layout: distributes active modules smoothly across the bar.
    float avail_left = pad_x;
    float avail_right = width - pad_x;
    if (edit_mode_) {
        const float done_w = 62.0f, reset_w = 88.0f;
        l.edit_done = D2D1::RectF(avail_right - done_w, cy - 13.0f, avail_right, cy + 13.0f);
        l.edit_reset = D2D1::RectF(l.edit_done.left - 6.0f - reset_w, cy - 13.0f, l.edit_done.left - 6.0f, cy + 13.0f);
        avail_right = l.edit_reset.left - 10.0f;
    }

    std::vector<BarMod> active;
    for (BarMod m : bar_order_) {
        if (l.mod_visible[static_cast<size_t>(m)]) active.push_back(m);
    }
    if (active.empty()) return l;

    const float tray_est = (l.form == 0 && (tray_count > 0 || need_more))
        ? (std::min(tray_count, 5) * (kTrayIcon + kTraySpacing) + (need_more ? kTrayMore + 8.0f : 0.0f) + 26.0f)
        : 0.0f;
    auto pref_width = [&](BarMod m) -> float {
        switch (m) {
            case BarMod::Left: return edit_mode_ ? 165.0f : 210.0f;
            case BarMod::Media: return std::min(side, edit_mode_ ? 245.0f : side);
            case BarMod::Workspaces: return ws_w;
            case BarMod::Clock: return std::min(side, edit_mode_ ? 235.0f : side);
            case BarMod::Right: return ind_w + tray_est + 12.0f;
        }
        return 120.0f;
    };

    const float gap = kMiddleSpacing;
    std::vector<float> widths;
    float sum_w = 0.0f;
    for (BarMod m : active) {
        const float mw = pref_width(m);
        widths.push_back(mw);
        sum_w += mw;
    }
    const float max_w = std::max(120.0f, avail_right - avail_left - gap * static_cast<float>(active.size() - 1));
    if (sum_w > max_w && sum_w > 1.0f) {
        const float k = max_w / sum_w;
        sum_w = 0.0f;
        for (float& mw : widths) {
            mw = std::max(56.0f, mw * k);
            sum_w += mw;
        }
    }

    // Anchor first module to left edge, last to right edge, and center the middle group cleanly.
    const size_t n = active.size();
    if (n == 1) {
        const float cx0 = std::round((avail_left + avail_right - widths[0]) * 0.5f);
        populate_module(active[0], D2D1::RectF(cx0, gt, cx0 + widths[0], gb));
    } else if (n == 2) {
        populate_module(active[0], D2D1::RectF(avail_left, gt, avail_left + widths[0], gb));
        populate_module(active[1], D2D1::RectF(avail_right - widths[1], gt, avail_right, gb));
    } else {
        populate_module(active[0], D2D1::RectF(avail_left, gt, avail_left + widths[0], gb));
        populate_module(active[n - 1], D2D1::RectF(avail_right - widths[n - 1], gt, avail_right, gb));
        float mid_sum = 0.0f;
        for (size_t i = 1; i + 1 < n; ++i) mid_sum += widths[i];
        mid_sum += gap * static_cast<float>(n - 3);
        const float mid_min = avail_left + widths[0] + gap;
        const float mid_max = avail_right - widths[n - 1] - gap;
        float mx = std::clamp(std::round((avail_left + avail_right - mid_sum) * 0.5f), mid_min, std::max(mid_min, mid_max - mid_sum));
        for (size_t i = 1; i + 1 < n; ++i) {
            populate_module(active[i], D2D1::RectF(mx, gt, mx + widths[i], gb));
            mx += widths[i] + gap;
        }
    }
    l.middle = D2D1::RectF(avail_left, 0.0f, avail_right, height);
    return l;
}

IiBar::Target IiBar::HitTest(float x, float y, int* slot) const {
    const Layout& l = layout_;
    if (slot) *slot = -1;
    if (edit_mode_) {
        if (Contains(l.edit_done, x, y)) return Target::EditDone;
        if (Contains(l.edit_reset, x, y)) return Target::EditReset;
        return Target::None;
    }
    if (l.mod_visible[static_cast<size_t>(BarMod::Right)]) {
        for (size_t i = 0; i < l.tray.size(); ++i) {
            if (x >= l.tray[i].left - kTraySpacing * 0.5f && x < l.tray[i].right + kTraySpacing * 0.5f) {
                if (slot) *slot = static_cast<int>(i);
                return Target::Tray;
            }
        }
        if (l.tray_more.right > l.tray_more.left && x >= l.tray_more.left - 4.0f && x < l.tray_more.right + 4.0f) return Target::TrayMore;
        const D2D1_RECT_F& rr = l.mod_rects[static_cast<size_t>(BarMod::Right)];
        if (rr.right > rr.left && x >= rr.left && x <= rr.right) return Target::RightSide;
    }
    if (l.mod_visible[static_cast<size_t>(BarMod::Left)]) {
        const D2D1_RECT_F& lr = l.mod_rects[static_cast<size_t>(BarMod::Left)];
        if (lr.right > lr.left && x >= lr.left && x <= lr.right) return Target::LeftSide;
    }
    if (l.mod_visible[static_cast<size_t>(BarMod::Workspaces)]) {
        if (l.ws_group.right > l.ws_group.left && x >= l.ws_group.left && x < l.ws_group.right) {
            const int s = static_cast<int>(std::floor((x - l.ws_x0) / kSlot));
            if (slot) *slot = std::clamp(s, 0, l.ws_slots - 1);
            return Target::Workspaces;
        }
    }
    if (l.mod_visible[static_cast<size_t>(BarMod::Clock)]) {
        for (size_t i = 0; i < l.util.size(); ++i) {
            if (l.form == 0 && show_util_ && Contains(Inset(l.util[i], -2, -4), x, y)) return i == 0 ? Target::UtilSnip : Target::UtilTheme;
        }
        if (l.right_group.right > l.right_group.left && x >= l.right_group.left && x < l.right_group.right) return Target::Clock;
    }
    if (l.mod_visible[static_cast<size_t>(BarMod::Media)]) {
        if (l.left_group.right > l.left_group.left && x >= l.left_group.left && x < l.media.left) return Target::Resources;
        if (l.left_group.right > l.left_group.left && x >= l.left_group.left && x < l.left_group.right) return Target::Media;
    }
    return Target::None;
}

// --------------------------------------------------------------------------------------
// Input

void IiBar::OnPointerMove(float x, float y) {
    if (edit_mode_) {
        edit_drag_x_ = x;
        if (edit_drag_mod_ >= 0 && (GetKeyState(VK_LBUTTON) & 0x8000)) {
            if (!edit_dragging_ && std::fabs(x - edit_drag_start_x_) > 5.0f) edit_dragging_ = true;
            if (edit_dragging_) {
                const int target_mod = HitModule(x);
                if (target_mod >= 0 && target_mod != edit_drag_mod_) {
                    auto it_a = std::find(bar_order_.begin(), bar_order_.end(), static_cast<BarMod>(edit_drag_mod_));
                    auto it_b = std::find(bar_order_.begin(), bar_order_.end(), static_cast<BarMod>(target_mod));
                    if (it_a != bar_order_.end() && it_b != bar_order_.end()) {
                        std::iter_swap(it_a, it_b);
                        RequestFrame();
                    }
                }
            }
            RequestFrame();
            return;
        }
        edit_drag_mod_ = -1;
        edit_dragging_ = false;
        edit_hover_mod_ = HitModule(x);
        hover_ = HitTest(x, y, nullptr);
        RequestFrame();
        return;
    }
    if (tray_drag_.pending && !tray_drag_.active && (GetKeyState(VK_LBUTTON) & 0x8000) &&
        std::hypot(x - tray_drag_.start_x, y - tray_drag_.start_y) > 4.0f) {
        TrayDragStart(tray_drag_.key, false);
    }
    if (tray_drag_.active && !tray_drag_.from_overflow) {
        if (!(GetKeyState(VK_LBUTTON) & 0x8000)) {
            TrayDragEnd(false);
        } else {
            POINT pt{};
            GetCursorPos(&pt);
            TrayDragMove(pt);
        }
        return;
    }
    int slot = -1;
    const Target t = HitTest(x, y, &slot);
    hover_ = t;
    left_hover_.SetTarget(t == Target::LeftSide ? 1.0f : 0.0f);
    right_hover_.SetTarget(t == Target::RightSide ? 1.0f : 0.0f);
    media_hover_.SetTarget((t == Target::Media || t == Target::Resources) ? 1.0f : 0.0f);
    clock_hover_.SetTarget(t == Target::Clock ? 1.0f : 0.0f);
    util_hover_[0].SetTarget(t == Target::UtilSnip ? 1.0f : 0.0f);
    util_hover_[1].SetTarget(t == Target::UtilTheme ? 1.0f : 0.0f);
    tray_more_hover_.SetTarget(t == Target::TrayMore ? 1.0f : 0.0f);
    if (t == Target::Tray) {
        if (slot != tray_hover_) ShowTrayTip(slot);
    } else if (tray_hover_ >= 0) {
        HideTrayTip();
    }

    if (t == Target::Workspaces) {
        if (hover_slot_ < 0) {
            hover_lead_.Snap(static_cast<float>(slot));
            hover_trail_.Snap(static_cast<float>(slot));
        }
        hover_lead_.SetTarget(static_cast<float>(slot));
        hover_trail_.SetTarget(static_cast<float>(slot));
        hover_alpha_.SetTarget(1.0f);
        hover_slot_ = slot;
    } else {
        hover_slot_ = -1;
        hover_alpha_.SetTarget(0.0f);
    }
    RequestFrame();
}

void IiBar::OnPointerLeave() {
    if (tray_drag_.active) return;
    hover_ = Target::None;
    hover_slot_ = -1;
    HideTrayTip();
    for (SpringValue* s : {&tray_more_hover_, &left_hover_, &right_hover_, &media_hover_, &clock_hover_, &hover_alpha_,
                           &util_hover_[0], &util_hover_[1]}) {
        s->SetTarget(0.0f);
    }
    RequestFrame();
}

void IiBar::OnPointerDown(PointerButton button, float x, float y) {
    if (edit_mode_) {
        pressed_ = HitTest(x, y, nullptr);
        if (pressed_ == Target::None && button == PointerButton::Left) {
            edit_drag_mod_ = HitModule(x);
            edit_drag_start_x_ = edit_drag_x_ = x;
            edit_dragging_ = false;
        }
        RequestFrame();
        return;
    }
    pressed_ = HitTest(x, y, &pressed_slot_);
    tray_drag_.pending = button == PointerButton::Left && pressed_ == Target::Tray && pressed_slot_ >= 0 &&
                         pressed_slot_ < static_cast<int>(tray_bar_.size());
    if (tray_drag_.pending) {
        tray_drag_.start_x = x;
        tray_drag_.start_y = y;
        tray_drag_.key = tray_bar_[static_cast<size_t>(pressed_slot_)].key;
    }
    if (pressed_ != Target::TrayMore && tray_overflow_ && tray_overflow_->IsOpen()) tray_overflow_->Dismiss();
    RequestFrame();
}

void IiBar::OnPointerUp(PointerButton button, float x, float y) {
    if (edit_mode_) {
        const Target t = HitTest(x, y, nullptr);
        const Target pressed = pressed_;
        const bool was_dragging = edit_dragging_;
        const int dragged = edit_drag_mod_;
        pressed_ = Target::None;
        edit_drag_mod_ = -1;
        edit_dragging_ = false;
        if (t == pressed && button == PointerButton::Left) {
            if (t == Target::EditDone) {
                SetEditMode(false);
                return;
            }
            if (t == Target::EditReset) {
                bar_order_ = {BarMod::Left, BarMod::Media, BarMod::Workspaces, BarMod::Clock, BarMod::Right};
                bar_hidden_.fill(false);
                if (on_bar_layout_changed) on_bar_layout_changed(SerializeBarOrder(), SerializeBarHidden());
                RequestFrame();
                return;
            }
        }
        if (was_dragging && dragged >= 0) {
            if (on_bar_layout_changed) on_bar_layout_changed(SerializeBarOrder(), SerializeBarHidden());
        } else if (button == PointerButton::Right) {
            const int mod = HitModule(x);
            if (mod >= 0) {
                const size_t idx = static_cast<size_t>(mod);
                const int visible_count = static_cast<int>(std::count(bar_hidden_.begin(), bar_hidden_.end(), false));
                if (bar_hidden_[idx] || visible_count > 1) {
                    bar_hidden_[idx] = !bar_hidden_[idx];
                    if (on_bar_layout_changed) on_bar_layout_changed(SerializeBarOrder(), SerializeBarHidden());
                }
            }
        }
        RequestFrame();
        return;
    }
    tray_drag_.pending = false;
    if (tray_drag_.active && !tray_drag_.from_overflow) {
        pressed_ = Target::None;
        POINT pt{};
        GetCursorPos(&pt);
        TrayDragMove(pt);
        TrayDragEnd(true);
        return;
    }
    int slot = -1;
    const Target t = HitTest(x, y, &slot);
    const Target pressed = pressed_;
    pressed_ = Target::None;
    RequestFrame();
    if (t != pressed) return;

    switch (t) {
        case Target::Tray:
            if (slot >= 0 && slot == pressed_slot_ && slot < static_cast<int>(tray_bar_.size())) {
                const std::wstring key = tray_bar_[static_cast<size_t>(slot)].key;
                HideTrayTip();
                if (button == PointerButton::Left) {
                    const ULONGLONG now = GetTickCount64();
                    const bool dbl = key == tray_last_click_ && now - tray_last_click_at_ <= GetDoubleClickTime();
                    tray_last_click_ = dbl ? std::wstring() : key;
                    tray_last_click_at_ = now;
                    SendTrayClick(key, dbl ? sys::TrayHost::Click::Double : sys::TrayHost::Click::Left);
                } else if (button == PointerButton::Right) {
                    SendTrayClick(key, sys::TrayHost::Click::Right);
                }
            }
            break;
        case Target::TrayMore:
            if (button == PointerButton::Left) ToggleTrayOverflow();
            break;
        case Target::Workspaces:
            if (bar_center_mode_ == 0) {
                if (button == PointerButton::Left) {
                    if (slot == 0 && on_open_search) on_open_search();
                    else if (slot == 1 && on_open_wallpapers) on_open_wallpapers();
                    else if (slot == 2 && on_open_settings) on_open_settings();
                    else if (slot == 3 && on_show_desktop) on_show_desktop();
                } else if (button == PointerButton::Right) {
                    SetEditMode(true);
                }
            } else {
                if (button == PointerButton::Left && slot >= 0) {
                    sys::VirtualDesktopService::SwitchTo(desktops_.current, slot, desktops_.count);
                } else if (button == PointerButton::Right) {
                    PressWinTab();  // ii opens its overview here; Task View until Loom has one
                }
            }
            break;
        case Target::Resources:
            if (button == PointerButton::Left && on_top_hub) on_top_hub(2);
            break;
        case Target::Media:
            if (button == PointerButton::Left && on_top_hub) on_top_hub(1);
            else if (button == PointerButton::Middle || button == PointerButton::Left) services_.media.TogglePlayPause();
            else if (button == PointerButton::Right || button == PointerButton::Forward) services_.media.Next();
            else if (button == PointerButton::Back) services_.media.Previous();
            break;
        case Target::UtilSnip:
            sys::LaunchShell(L"ms-screenclip:");
            break;
        case Target::UtilTheme:
            ToggleDark();
            break;
        case Target::Clock:
            if (button == PointerButton::Left && on_top_hub) on_top_hub(0);
            else if (button == PointerButton::Right && on_right_sidebar) on_right_sidebar();
            break;
        case Target::RightSide:
            if (button == PointerButton::Left && on_right_sidebar) on_right_sidebar();
            break;
        case Target::LeftSide:
            if (button == PointerButton::Left && on_left_sidebar) on_left_sidebar();
            else if (button == PointerButton::Right) SetEditMode(true);
            break;
        case Target::None:
            if (button == PointerButton::Right) SetEditMode(true);
            break;
        case Target::EditDone:
        case Target::EditReset:
            break;
    }
}

void IiBar::OnWheel(float delta, float x, float y) {
    switch (HitTest(x, y, nullptr)) {
        case Target::RightSide:
            if (on_volume_wheel) on_volume_wheel();
            services_.audio.StepVolume(delta * 0.02f);
            break;
        case Target::LeftSide:
            // ii: scrolling over the left side changes brightness.
            if (on_brightness_step) on_brightness_step(delta * 0.05f);
            break;
        case Target::Workspaces:
            if (bar_center_mode_ == 1) {
                if (delta < 0 && desktops_.current + 1 < desktops_.count) sys::VirtualDesktopService::Step(+1);
                else if (delta > 0 && desktops_.current > 0) sys::VirtualDesktopService::Step(-1);
            }
            break;
        default:
            break;
    }
}

// --------------------------------------------------------------------------------------
// Rendering

void IiBar::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    layout_ = ComputeLayout(w, h);
    Painter p(ctx);

    const float base_alpha = SurfaceOpacity();
    const ColorRgba bar_bg = colors_.layer0.WithAlpha(base_alpha);
    const ColorRgba rim = macos_mode_ ? ColorRgba{1.0f, 1.0f, 1.0f, dark_ ? 0.20f : 0.65f}
                                      : colors_.layer0_border.WithAlpha(std::max(0.35f, base_alpha));
    const ColorRgba sub_bg = colors_.layer1.WithAlpha(bar_style_ == 2 ? 0.0f : (macos_mode_ ? 0.34f * base_alpha : std::min(1.0f, base_alpha + 0.06f)));

    if (bar_style_ == 0) {
        if (macos_mode_) {
            p.GlassPanel(D2D1::RectF(-1.0f, -1.0f, w + 1.0f, h), 0.0f, colors_.layer0, dark_, 0.94f, false);
        } else {
            p.FillRect(D2D1::RectF(0, 0, w, h), bar_bg);
            if (bar_transparency_ > 0) {
                p.FillRect(D2D1::RectF(0, h - 1.0f, w, h), rim.WithAlpha(rim.a * 0.6f));
            }
        }
    } else if (bar_style_ == 1) {
        if (macos_mode_) {
            p.GlassPanel(layout_.bar_frame, iis::rounding::kFull, colors_.layer0, dark_, 0.94f, false);
        } else {
            p.FillRoundRect(layout_.bar_frame, iis::rounding::kFull, bar_bg);
            p.StrokeRoundRect(layout_.bar_frame, iis::rounding::kFull, rim, 1.0f);
        }
    }

    auto draw_mod = [&](BarMod m) {
        const size_t idx = static_cast<size_t>(m);
        if (!layout_.mod_visible[idx]) return;
        const D2D1_RECT_F& r = layout_.mod_rects[idx];
        if (r.right <= r.left) return;

        const bool hidden_in_edit = edit_mode_ && bar_hidden_[idx];
        if (hidden_in_edit) p.PushOpacity(0.38f);

        if (bar_style_ == 2) {
            if (macos_mode_) {
                p.GlassPanel(r, iis::rounding::kFull, colors_.layer0, dark_, 0.94f, false);
            } else {
                p.FillRoundRect(r, iis::rounding::kFull, bar_bg);
                p.StrokeRoundRect(r, iis::rounding::kFull, rim, 1.0f);
            }
        }

        switch (m) {
            case BarMod::Left:
                DrawLeftSide(p, layout_);
                break;
            case BarMod::Media:
                if (bar_style_ != 2 && sub_bg.a > 0.01f) p.FillRoundRect(layout_.left_group, iis::rounding::kSmall, sub_bg);
                DrawResourcesAndMedia(p, layout_);
                break;
            case BarMod::Workspaces:
                if (bar_style_ != 2 && sub_bg.a > 0.01f) p.FillRoundRect(layout_.ws_group, iis::rounding::kSmall, sub_bg);
                DrawWorkspaces(p, layout_);
                break;
            case BarMod::Clock:
                if (bar_style_ != 2 && sub_bg.a > 0.01f) p.FillRoundRect(layout_.right_group, iis::rounding::kSmall, sub_bg);
                DrawClockGroup(p, layout_);
                break;
            case BarMod::Right:
                DrawRightSide(p, layout_);
                DrawTray(p, layout_);
                break;
        }

        if (hidden_in_edit) p.PopLayer();

        if (edit_mode_) {
            const bool active_drag = edit_drag_mod_ == static_cast<int>(m);
            const bool hovered = edit_hover_mod_ == static_cast<int>(m);
            const ColorRgba border = active_drag ? colors_.primary
                                   : hovered     ? colors_.primary.WithAlpha(0.85f)
                                   : hidden_in_edit ? colors_.error.WithAlpha(0.65f)
                                                    : colors_.primary.WithAlpha(0.45f);
            p.StrokeRoundRect(Inset(r, 0.5f, 0.5f), bar_style_ == 2 ? iis::rounding::kFull : iis::rounding::kSmall,
                              border, active_drag ? 2.0f : 1.25f);
            if (hidden_in_edit) {
                p.FillCircle(r.right - 12.0f, (r.top + r.bottom) * 0.5f, 9.0f, colors_.error);
                p.Icon(L"visibility_off", r.right - 12.0f, (r.top + r.bottom) * 0.5f, 12.0f, colors_.on_error);
            }
        }
    };

    for (BarMod m : bar_order_) draw_mod(m);

    if (edit_mode_) {
        const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
        p.FillRoundRect(layout_.edit_reset, iis::rounding::kFull,
                        hover_ == Target::EditReset ? colors_.layer2_hover : colors_.layer2);
        p.Text(es ? L"Restablecer" : L"Reset", layout_.edit_reset, colors_.on_layer2, Font(11.5f, 600.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
        p.FillRoundRect(layout_.edit_done, iis::rounding::kFull,
                        hover_ == Target::EditDone ? colors_.primary.Mix(colors_.on_primary, 0.9f) : colors_.primary);
        p.Text(es ? L"Listo" : L"Done", layout_.edit_done, colors_.on_primary, Font(11.5f, 700.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    PublishTrayRects();
}

void IiBar::DrawProgressIcon(Painter& p, float cx, float cy, float fraction, const wchar_t* icon,
                             const ColorRgba& fg, const ColorRgba& bg) {
    // ii's ClippedFilledCircularProgress: a filled wedge with the icon cut out of it.
    const float r = kRing * 0.5f;
    p.FillCircle(cx, cy, r, bg);
    p.Icon(icon, cx, cy, iis::font_size::kNormal, fg, 1.0f, 600.0f);
    p.PushPieMask(cx, cy, r, fraction);
    p.FillCircle(cx, cy, r, fg);
    p.Icon(icon, cx, cy, iis::font_size::kNormal, bg, 1.0f, 600.0f);
    p.PopLayer();
}

void IiBar::DrawLeftSide(Painter& p, const Layout& l) {
    const ColorRgba hover_bg = macos_mode_
        ? ColorRgba{1.0f, 1.0f, 1.0f, (dark_ ? 0.14f : 0.35f) * left_hover_.value}
        : colors_.layer1_hover.WithAlpha(colors_.layer1_hover.a * left_hover_.value);
    p.FillRoundRect(l.left_button, macos_mode_ ? 7.0f : iis::rounding::kFull, hover_bg);
    const float bcx = (l.left_button.left + l.left_button.right) * 0.5f;
    if (macos_mode_) {
        // The glass looks show a logo: the one chosen for Start, or Apple's by default.
        DrawStartIcon(p, start_icon_ == "apps" ? "apple" : start_icon_.c_str(), bcx, l.height * 0.5f, 18.0f, colors_.on_layer0);
    } else {
        p.Icon(L"auto_awesome", bcx, l.height * 0.5f, iis::font_size::kLarger, colors_.on_layer0, 1.0f);
    }
    if (christmas_) DrawSantaHat(p, bcx - 2.0f, l.height * 0.5f - 4.0f, 13.0f, -14.0f);

    const auto& s = Strings::Get();
    std::wstring top, bottom;
    if (active_.is_desktop) {
        wchar_t ws[64]{};
        swprintf_s(ws, s.workspace_fmt, desktops_.current + 1);
        top = macos_mode_ ? L"Finder" : s.desktop;
        bottom = ws;
    } else {
        top = active_.app_name;
        bottom = active_.title;
    }
    const D2D1_RECT_F aw = l.active_window;
    const float cy = l.height * 0.5f;
    if (macos_mode_) {
        // Authentic macOS Menu Bar: bold active app name on a single clean baseline + subtle window title.
        const FontSpec app_f = Font(13.5f, 700.0f);
        const float app_w = std::min(aw.right - aw.left, Painter::TextWidth(top, app_f) + 6.0f);
        p.Text(top, D2D1::RectF(aw.left, 0.0f, aw.left + app_w, l.height), colors_.on_layer0, app_f);
        if (!bottom.empty() && aw.left + app_w + 26.0f < aw.right) {
            p.Text(bottom, D2D1::RectF(aw.left + app_w + 8.0f, 0.0f, aw.right, l.height),
                   colors_.on_layer0.WithAlpha(0.62f), Font(12.5f, 400.0f));
        }
    } else {
        p.Text(top, D2D1::RectF(aw.left, cy - 15.0f, aw.right, cy - 1.0f), colors_.subtext, Font(iis::font_size::kSmaller));
        p.Text(bottom, D2D1::RectF(aw.left, cy - 3.0f, aw.right, cy + 15.0f), colors_.on_layer0, Font(iis::font_size::kSmall));
    }
}

void IiBar::DrawResourcesAndMedia(Painter& p, const Layout& l) {
    const float cy = l.height * 0.5f;
    const float w100 = Painter::TextWidth(L"100", Font(iis::font_size::kSmall));
    const float res_w = kRing + 2.0f + w100;
    const ColorRgba ring_bg = colors_.secondary_container;

    auto resource = [&](float x, float value, const wchar_t* icon, float shown, float warn_at) {
        if (shown <= 0.01f) return;
        const float visible_w = res_w * shown;
        p.Ctx()->PushAxisAlignedClip(D2D1::RectF(x, 0, x + visible_w, l.height), D2D1_ANTIALIAS_MODE_ALIASED);
        const float slide = -res_w * (1.0f - shown);  // ii slides hidden resources out to the left
        const ColorRgba fg = value >= warn_at ? colors_.error : colors_.on_secondary_container;
        DrawProgressIcon(p, x + slide + kRing * 0.5f, cy, value, icon, fg, ring_bg);
        wchar_t pct[8]{};
        swprintf_s(pct, L"%d", static_cast<int>(std::lround(value * 100.0f)));
        p.Text(pct, D2D1::RectF(x + slide + kRing + 2.0f, 0, x + slide + res_w, l.height), colors_.on_layer1,
               Font(iis::font_size::kSmall), DWRITE_TEXT_ALIGNMENT_CENTER);
        p.Ctx()->PopAxisAlignedClip();
    };

    float x = l.resources_left;
    resource(x, resources_.memory, L"memory", 1.0f, 0.95f);
    x += res_w;
    x += 6.0f * swap_shown_.value;
    resource(x, resources_.swap, L"swap_horiz", swap_shown_.value, 0.85f);
    x += res_w * swap_shown_.value;
    x += 6.0f * cpu_shown_.value;
    resource(x, resources_.cpu, L"planner_review", cpu_shown_.value, 0.90f);

    // Media: progress ring + "title • artist", centered.
    const D2D1_RECT_F m = l.media;
    if (m.right - m.left < kRing + 8.0f) return;
    const double duration = media_.duration_s;
    const float progress = duration > 0.0 ? static_cast<float>(media_.PositionNow() / duration) : 0.0f;
    const bool playing = media_.has_session && media_.playing;
    DrawProgressIcon(p, m.left + kRing * 0.5f, cy, progress, playing ? L"pause" : L"music_note",
                     colors_.on_secondary_container, ring_bg);
    std::wstring label = media_.has_session && !media_.title.empty() ? media_.title : Strings::Get().no_media;
    if (media_.has_session && !media_.artist.empty()) label += L" • " + media_.artist;
    p.Text(label, D2D1::RectF(m.left + kRing + 4.0f, 0, m.right - 4.0f, l.height), colors_.on_layer1,
           Font(iis::font_size::kSmall), DWRITE_TEXT_ALIGNMENT_CENTER);
}

void IiBar::DrawWorkspaces(Painter& p, const Layout& l) {
    const float cy = l.height * 0.5f;
    const float x0 = l.ws_x0;

    auto trailing_rect = [&](float a, float b) {
        const float left = std::min(a, b) * kSlot + kActiveMargin;
        const float len = std::fabs(a - b) * kSlot + kActiveSize;
        return D2D1::RectF(x0 + left, cy - kActiveSize * 0.5f, x0 + left + len, cy + kActiveSize * 0.5f);
    };

    if (bar_center_mode_ == 0) {
        // Quick Actions center module: Search, Wallpapers, Settings, Show Desktop.
        static constexpr const wchar_t* kQuickIcons[4] = {L"search", L"wallpaper", L"tune", L"desktop_windows"};
        if (hover_alpha_.value > 0.01f) {
            const float strength = (pressed_ == Target::Workspaces ? 0.24f : 0.14f) * hover_alpha_.value;
            p.FillRoundRect(trailing_rect(hover_lead_.value, hover_trail_.value), iis::rounding::kFull,
                            colors_.primary.WithAlpha(strength));
        }
        for (int i = 0; i < 4; ++i) {
            const bool hov = hover_ == Target::Workspaces && hover_slot_ == i;
            const ColorRgba fg = hov ? colors_.primary : colors_.on_layer1;
            p.Icon(kQuickIcons[i], x0 + i * kSlot + kSlot * 0.5f, cy, 17.5f, fg, hov ? 1.0f : 0.0f);
        }
        return;
    }

    auto occupied = [&](int i) { return i < desktops_.count && i < 64 && (desktops_.occupied >> i) & 1ull; };

    // Occupied desktops: merged pills in secondaryContainer at 60%, drawn as one group so
    // neighbouring pills blend into a single shape (ii masks them the same way).
    p.PushOpacity(0.6f);
    for (int i = 0; i < l.ws_slots;) {
        if (!occupied(i)) {
            ++i;
            continue;
        }
        int j = i;
        while (j + 1 < l.ws_slots && occupied(j + 1)) ++j;
        p.FillRoundRect(D2D1::RectF(x0 + i * kSlot, cy - kSlot * 0.5f, x0 + (j + 1) * kSlot, cy + kSlot * 0.5f),
                        iis::rounding::kFull, colors_.secondary_container);
        i = j + 1;
    }
    p.PopLayer();

    // Active desktop: trailing pill (leading edge fast, trailing edge slow).
    const D2D1_RECT_F active = trailing_rect(ws_lead_.value, ws_trail_.value);
    p.FillRoundRect(active, iis::rounding::kFull, colors_.primary);

    // Hover/press state layer, also trailing.
    if (hover_alpha_.value > 0.01f) {
        const float strength = (pressed_ == Target::Workspaces ? 0.18f : 0.10f) * hover_alpha_.value;
        p.FillRoundRect(trailing_rect(hover_lead_.value, hover_trail_.value), iis::rounding::kFull,
                        colors_.primary.WithAlpha(strength));
    }

    // Dots, recolored to onPrimary where the active pill covers them.
    const float dot = kSlot * 0.18f * 0.5f;
    auto draw_dots = [&](bool on_primary) {
        for (int i = 0; i < l.ws_slots; ++i) {
            const ColorRgba c = on_primary ? colors_.on_primary
                              : occupied(i) ? colors_.on_secondary_container
                                            : colors_.on_layer1_inactive;
            p.FillCircle(x0 + i * kSlot + kSlot * 0.5f, cy, dot, c);
        }
    };
    draw_dots(false);
    p.PushRoundMask(active, iis::rounding::kFull);
    draw_dots(true);
    p.PopLayer();
}

void IiBar::DrawClockGroup(Painter& p, const Layout& l) {
    const float cy = l.height * 0.5f;
    const D2D1_RECT_F c = l.clock;
    const auto time_font = Font(iis::font_size::kLarge);
    const auto small_font = Font(iis::font_size::kSmall);
    const bool show_date = l.form < 2;
    const float tw = Painter::TextWidth(time_text_, time_font);
    const float bw = show_date ? Painter::TextWidth(L"•", small_font) : 0.0f;
    const float dw = show_date ? Painter::TextWidth(date_text_, small_font) : 0.0f;
    const float total = tw + (show_date ? 4.0f + bw + 4.0f + dw : 0.0f);
    float x = std::max(c.left, std::round((c.left + c.right - total) * 0.5f));
    p.Text(time_text_, D2D1::RectF(x, 0, x + tw + 1.0f, l.height), colors_.on_layer1, time_font);
    if (show_date) {
        x += tw + 4.0f;
        p.Text(L"•", D2D1::RectF(x, 0, x + bw + 1.0f, l.height), colors_.on_layer1, small_font);
        x += bw + 4.0f;
        p.Text(date_text_, D2D1::RectF(x, 0, std::min(c.right, x + dw + 1.0f), l.height), colors_.on_layer1, small_font);
    }

    if (l.form == 0 && show_util_) {
        const wchar_t* icons[2] = {L"screenshot_region", dark_ ? L"light_mode" : L"dark_mode"};
        const float fills[2] = {1.0f, 0.0f};
        for (size_t i = 0; i < 2; ++i) {
            const D2D1_RECT_F b = l.util[i];
            const float hv = util_hover_[i].value;
            const Target t = i == 0 ? Target::UtilSnip : Target::UtilTheme;
            const ColorRgba bg = pressed_ == t ? colors_.layer1_active : colors_.layer1_hover;
            p.FillRoundRect(b, iis::rounding::kFull, bg.WithAlpha(bg.a * std::max(hv, pressed_ == t ? 1.0f : 0.0f)));
            p.Icon(icons[i], (b.left + b.right) * 0.5f, cy, iis::font_size::kLarge, colors_.on_layer2, fills[i]);
        }
    }

    if (battery_.present && l.battery.right > l.battery.left) {
        const D2D1_RECT_F b = l.battery;
        const bool low = battery_.percent <= 20 && !battery_.plugged;
        const ColorRgba fg = low ? colors_.error : colors_.on_layer1;
        p.Icon(BatteryIcon(battery_), b.left + iis::font_size::kLarge * 0.5f, cy, iis::font_size::kLarge, fg, 1.0f);
        wchar_t pct[8]{};
        swprintf_s(pct, L"%d", battery_.percent);
        p.Text(pct, D2D1::RectF(b.left + iis::font_size::kLarge + 2.0f, 0, b.right, l.height), fg, Font(iis::font_size::kSmall));
    }
}

void IiBar::DrawRightSide(Painter& p, const Layout& l) {
    const float cy = l.height * 0.5f;
    const ColorRgba hover_bg = colors_.layer1_hover.WithAlpha(colors_.layer1_hover.a * right_hover_.value);
    p.FillRoundRect(l.indicators, iis::rounding::kFull, hover_bg);

    constexpr float kIcon = iis::font_size::kLarger;
    constexpr float kSpacing = 15.0f;
    float x = l.indicators.left + 10.0f;
    auto revealed = [&](const wchar_t* icon, float reveal) {
        if (reveal <= 0.01f) return;
        p.PushOpacity(reveal);
        p.Icon(icon, x + kIcon * 0.5f, cy, kIcon, colors_.on_layer0);
        p.PopLayer();
        x += (kIcon + kSpacing) * reveal;
    };
    revealed(L"volume_off", mute_reveal_.value);
    revealed(L"mic_off", mic_reveal_.value);
    p.Icon(network_.Icon(), x + kIcon * 0.5f, cy, kIcon, colors_.on_layer0);
}

// --------------------------------------------------------------------------------------
// System tray

void IiBar::SetTrayHost(sys::TrayHost* host) {
    tray_host_ = host;
    OnTrayChanged();
}

void IiBar::OnTrayChanged() {
    tray_items_ = tray_host_ && tray_host_->running() ? tray_host_->Items() : std::vector<sys::TrayItem>{};
    tray_icons_.Retain(tray_items_);
    if (tray_drag_.active && std::none_of(tray_items_.begin(), tray_items_.end(),
                                          [&](const sys::TrayItem& i) { return i.key == tray_drag_.key; })) {
        TrayDragEnd(false);  // the app removed the icon being dragged
    }
    ArrangeTray();
    if (tray_hover_ >= static_cast<int>(tray_bar_.size())) HideTrayTip();
    if (tray_items_.empty() && tray_overflow_) tray_overflow_->Dismiss();
    RequestFrame();
}

std::vector<sys::TrayItem> IiBar::OverflowItems() const {
    // Bar icons that do not fit come first, then the ones the user put here.
    const size_t in_bar = std::min(layout_.tray.size(), tray_bar_.size());
    std::vector<sys::TrayItem> out(tray_bar_.begin() + static_cast<std::ptrdiff_t>(in_bar), tray_bar_.end());
    out.insert(out.end(), tray_over_.begin(), tray_over_.end());
    return out;
}

void IiBar::ThemePopups() {
    if (tray_tip_) tray_tip_->SetColors(colors_);
    if (tray_overflow_) tray_overflow_->SetColors(colors_);
}

void IiBar::SendTrayClick(const std::wstring& key, sys::TrayHost::Click click) {
    if (!tray_host_) return;
    POINT pt{};
    GetCursorPos(&pt);
    tray_host_->Send(key, click, pt);
}

void IiBar::ShowTrayTip(int slot) {
    tray_hover_ = slot;
    if (slot < 0 || slot >= static_cast<int>(layout_.tray.size()) || slot >= static_cast<int>(tray_bar_.size())) return;
    const sys::TrayItem& item = tray_bar_[static_cast<size_t>(slot)];
    RECT wr{};
    GetWindowRect(Hwnd(), &wr);
    const float s = DpiScale();
    const D2D1_RECT_F r = layout_.tray[static_cast<size_t>(slot)];
    if (tray_tip_) tray_tip_->ShowText(item.tip, wr.left + static_cast<int>(std::lround((r.left + r.right) * 0.5f * s)), g_flipped ? wr.top : wr.bottom);
    if (tray_host_) {
        POINT pt{};
        GetCursorPos(&pt);
        tray_host_->Send(item.key, sys::TrayHost::Click::Hover, pt);
    }
}

void IiBar::HideTrayTip() {
    tray_hover_ = -1;
    if (tray_tip_) tray_tip_->Dismiss();
}

void IiBar::ToggleTrayOverflow() {
    if (!tray_overflow_) return;
    HideTrayTip();
    if (tray_overflow_->IsOpen()) {
        tray_overflow_->Dismiss();
        RequestFrame();
        return;
    }
    RECT wr{};
    GetWindowRect(Hwnd(), &wr);
    const float s = DpiScale();
    const D2D1_RECT_F r = layout_.tray_more;
    tray_overflow_->Open(OverflowItems(), wr.left + static_cast<int>(std::lround((r.left + r.right) * 0.5f * s)), g_flipped ? wr.top : wr.bottom);
    RequestFrame();
}

void IiBar::PublishTrayRects() {
    if (tray_overflow_ && tray_overflow_->IsOpen()) tray_overflow_->SetItems(OverflowItems());
    if (tray_items_.empty() || tray_drag_.active) return;
    if (!tray_host_) return;
    RECT wr{};
    GetWindowRect(Hwnd(), &wr);
    const float s = DpiScale();
    const auto to_screen = [&](D2D1_RECT_F r) {
        return RECT{wr.left + static_cast<LONG>(std::lround(r.left * s)), wr.top + static_cast<LONG>(std::lround(r.top * s)),
                    wr.left + static_cast<LONG>(std::lround(r.right * s)), wr.top + static_cast<LONG>(std::lround(r.bottom * s))};
    };
    // Icons in the overflow answer with the overflow button's place (as Windows does).
    const RECT more = layout_.tray_more.right > layout_.tray_more.left ? to_screen(layout_.tray_more) : RECT{};
    for (size_t i = 0; i < tray_bar_.size(); ++i) {
        tray_host_->SetIconRect(tray_bar_[i].key, i < layout_.tray.size() ? to_screen(layout_.tray[i]) : more);
    }
    for (const sys::TrayItem& item : tray_over_) tray_host_->SetIconRect(item.key, more);
}

void IiBar::DrawTray(Painter& p, const Layout& l) {
    if (l.tray_dot_x <= 0.0f) return;
    const float cy = l.height * 0.5f;
    for (size_t i = 0; i < l.tray.size() && i < tray_bar_.size(); ++i) {
        if (tray_drag_.active && tray_bar_[i].key == tray_drag_.key) continue;  // its place stays empty
        DrawTrayIcon(p, tray_icons_.Get(p.Ctx(), tray_bar_[i], tray_mono_), l.tray[i], tray_mono_, colors_);
    }
    if (l.tray_more.right > l.tray_more.left) {
        // ii: RippleButton toggled while the overflow is open (secondary container).
        const bool open = tray_overflow_ && tray_overflow_->IsOpen();
        const D2D1_RECT_F b = l.tray_more;
        if (open) {
            p.FillRoundRect(b, iis::rounding::kFull, colors_.secondary_container);
        } else {
            const ColorRgba bg = pressed_ == Target::TrayMore ? colors_.layer0_active : colors_.layer0_hover;
            p.FillRoundRect(b, iis::rounding::kFull, bg.WithAlpha(bg.a * std::max(tray_more_hover_.value, pressed_ == Target::TrayMore ? 1.0f : 0.0f)));
        }
        p.Icon(open ? L"expand_less" : L"expand_more", (b.left + b.right) * 0.5f, cy, iis::font_size::kLarger,
               open ? colors_.on_secondary_container : colors_.on_layer2);
    }
    const float dot_w = Painter::TextWidth(L"•", Font(iis::font_size::kLarger));
    p.Text(L"•", D2D1::RectF(l.tray_dot_x, 0, l.tray_dot_x + dot_w + 1.0f, l.height), colors_.subtext, Font(iis::font_size::kLarger));

    // The icon being dragged follows the pointer while it is over the bar.
    if (tray_drag_.active) {
        RECT wr{};
        GetWindowRect(Hwnd(), &wr);
        const float s = DpiScale();
        const float bx = static_cast<float>(tray_drag_.pt.x - wr.left) / s, by = static_cast<float>(tray_drag_.pt.y - wr.top) / s;
        const auto it = std::find_if(tray_items_.begin(), tray_items_.end(), [&](const sys::TrayItem& i) { return i.key == tray_drag_.key; });
        if (it != tray_items_.end() && by >= 0.0f && by < l.height && bx >= l.middle.right) {
            const float gx = std::clamp(bx, l.middle.right + kTrayIcon * 0.5f, l.width - kTrayIcon * 0.5f);
            const D2D1_RECT_F g = D2D1::RectF(gx - kTrayIcon * 0.5f, cy - kTrayIcon * 0.5f, gx + kTrayIcon * 0.5f, cy + kTrayIcon * 0.5f);
            p.FillRoundRect(Inset(g, -5.0f, -5.0f), iis::rounding::kFull, colors_.layer0_hover);
            DrawTrayIcon(p, tray_icons_.Get(p.Ctx(), *it, tray_mono_), g, tray_mono_, colors_);
        }
    }
}

// --------------------------------------------------------------------------------------
// System tray: the user's order (drag and drop, as in Windows 11)

void IiBar::LoadTrayPins() {
    tray_pins_loaded_ = true;
    std::wistringstream in(sys::ReadTextFile(sys::LoomDataPath(L"tray-pins.tsv")));
    std::wstring line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        const size_t tab = line.find(L'\t');
        if (tab == std::wstring::npos || tab + 1 >= line.size()) continue;
        const std::wstring where = line.substr(0, tab), ident = line.substr(tab + 1);
        if (where == L"bar") tray_pin_bar_.push_back(ident);
        else if (where == L"overflow") tray_pin_over_.push_back(ident);
    }
}

void IiBar::SaveTrayPins() {
    std::wstring out = L"# Loom's system tray, in order: bar|overflow <TAB> app (executable + icon id)\n";
    for (const auto& id : tray_pin_bar_) out += L"bar\t" + id + L"\n";
    for (const auto& id : tray_pin_over_) out += L"overflow\t" + id + L"\n";
    sys::WriteTextFile(sys::LoomDataPath(L"tray-pins.tsv"), out);
}

void IiBar::ArrangeTray() {
    if (!tray_pins_loaded_) LoadTrayPins();
    const auto rank = [](const std::vector<std::wstring>& list, const std::wstring& id) {
        const auto it = std::find(list.begin(), list.end(), id);
        return it == list.end() ? INT_MAX : static_cast<int>(it - list.begin());
    };
    // Icons the user never placed go to the bar, after the placed ones (as in ii).
    std::vector<sys::TrayItem> bar, over;
    for (const sys::TrayItem& item : tray_items_) (rank(tray_pin_over_, item.ident) != INT_MAX ? over : bar).push_back(item);
    std::stable_sort(bar.begin(), bar.end(),
                     [&](const sys::TrayItem& a, const sys::TrayItem& b) { return rank(tray_pin_bar_, a.ident) < rank(tray_pin_bar_, b.ident); });
    std::stable_sort(over.begin(), over.end(),
                     [&](const sys::TrayItem& a, const sys::TrayItem& b) { return rank(tray_pin_over_, a.ident) < rank(tray_pin_over_, b.ident); });

    tray_over_base_ = over.size();
    // Drag preview: the icon takes its new place; dragged to the other list, its old place
    // stays empty until the drop.
    if (tray_drag_.active && tray_drag_.to != TrayDrag::To::None) {
        const auto by_key = [&](const sys::TrayItem& i) { return i.key == tray_drag_.key; };
        auto in_bar = std::find_if(bar.begin(), bar.end(), by_key);
        std::vector<sys::TrayItem>& src = in_bar != bar.end() ? bar : over;
        std::vector<sys::TrayItem>& dst = tray_drag_.to == TrayDrag::To::Overflow ? over : bar;
        const auto it = std::find_if(src.begin(), src.end(), by_key);
        if (it != src.end()) {
            const sys::TrayItem moved = *it;
            if (&src == &dst) src.erase(it);
            const int at = std::clamp(tray_drag_.index, 0, static_cast<int>(dst.size()));
            dst.insert(dst.begin() + at, moved);
        }
    }
    tray_bar_ = std::move(bar);
    tray_over_ = std::move(over);
}

void IiBar::TrayDragStart(const std::wstring& key, bool from_overflow) {
    tray_drag_.pending = false;
    tray_drag_.active = true;
    tray_drag_.from_overflow = from_overflow;
    tray_drag_.key = key;
    tray_drag_.to = TrayDrag::To::None;
    tray_drag_.index = 0;
    HideTrayTip();
    hover_ = Target::None;
    tray_more_hover_.SetTarget(0.0f);
    RequestFrame();
}

void IiBar::TrayDragMove(POINT pt) {
    if (!tray_drag_.active) return;
    using To = TrayDrag::To;
    tray_drag_.pt = pt;
    RECT wr{};
    GetWindowRect(Hwnd(), &wr);
    const float s = DpiScale();
    const float bx = static_cast<float>(pt.x - wr.left) / s, by = static_cast<float>(pt.y - wr.top) / s;
    const bool over_open = tray_overflow_ && tray_overflow_->IsOpen();
    RECT orc{};
    if (over_open) GetWindowRect(tray_overflow_->Hwnd(), &orc);
    const D2D1_RECT_F more = layout_.tray_more;
    const bool in_bar = by >= -4.0f && by < layout_.height + 4.0f;
    const bool on_more = in_bar && more.right > more.left && bx >= more.left - 2.0f && bx < more.right + 2.0f;

    To to = To::None;
    int index = 0;
    if (over_open && PtInRect(&orc, pt)) {
        // Among the popup's own icons (the bar's spill comes first in it).
        to = To::Overflow;
        const int cell = tray_overflow_->CellAt(pt);
        const std::vector<sys::TrayItem> shown = OverflowItems();
        const int spill = std::max(0, static_cast<int>(shown.size()) - static_cast<int>(tray_over_.size()));
        for (int j = spill; j < std::min(cell, static_cast<int>(shown.size())); ++j) {
            if (shown[static_cast<size_t>(j)].key != tray_drag_.key) ++index;
        }
    } else if (on_more) {
        to = To::Overflow;  // onto the button: last in the popup
        for (const sys::TrayItem& i : tray_over_) {
            if (i.key != tray_drag_.key) ++index;
        }
    } else if (in_bar && bx >= layout_.middle.right && bx < layout_.indicators.left) {
        to = To::Bar;
        for (size_t i = 0; i < layout_.tray.size() && i < tray_bar_.size(); ++i) {
            if (tray_bar_[i].key == tray_drag_.key) continue;
            if ((layout_.tray[i].left + layout_.tray[i].right) * 0.5f < bx) ++index;
        }
    }
    if (to != tray_drag_.to || index != tray_drag_.index) {
        tray_drag_.to = to;
        tray_drag_.index = index;
        ArrangeTray();
    }
    if (on_more && !over_open) ToggleTrayOverflow();  // Windows 11: the popup opens under the icon
    SyncOverflowDrag();
    RequestFrame();
}

void IiBar::TrayDragEnd(bool drop) {
    if (!tray_drag_.active) {
        tray_drag_.pending = false;
        return;
    }
    if (drop && tray_drag_.to != TrayDrag::To::None) {
        ArrangeTray();  // with the drop applied
        auto& other = tray_drag_.to == TrayDrag::To::Overflow ? tray_bar_ : tray_over_;
        std::erase_if(other, [&](const sys::TrayItem& i) { return i.key == tray_drag_.key; });
        std::vector<std::wstring> bar, over;
        const auto add = [](std::vector<std::wstring>& list, const std::wstring& id) {
            if (std::find(list.begin(), list.end(), id) == list.end()) list.push_back(id);
        };
        for (const sys::TrayItem& i : tray_bar_) add(bar, i.ident);
        for (const sys::TrayItem& i : tray_over_) add(over, i.ident);
        // Apps not running now keep their place for next time.
        const auto placed = [&](const std::wstring& id) {
            return std::find(bar.begin(), bar.end(), id) != bar.end() || std::find(over.begin(), over.end(), id) != over.end();
        };
        for (const auto& id : tray_pin_bar_) {
            if (!placed(id)) bar.push_back(id);
        }
        for (const auto& id : tray_pin_over_) {
            if (!placed(id)) over.push_back(id);
        }
        tray_pin_bar_ = std::move(bar);
        tray_pin_over_ = std::move(over);
        SaveTrayPins();
    }
    tray_drag_ = TrayDrag{};
    ArrangeTray();
    SyncOverflowDrag();
    RequestFrame();
}

void IiBar::SyncOverflowDrag() {
    if (!tray_overflow_) return;
    if (!tray_drag_.active) {
        tray_overflow_->SetDrag(std::wstring(), nullptr, POINT{});
        return;
    }
    const auto it = std::find_if(tray_items_.begin(), tray_items_.end(), [&](const sys::TrayItem& i) { return i.key == tray_drag_.key; });
    tray_overflow_->SetDrag(tray_drag_.key, it != tray_items_.end() ? &*it : nullptr, tray_drag_.pt);
}

} // namespace loom::shell
