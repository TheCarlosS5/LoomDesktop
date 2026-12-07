#include "ii_bar.h"
#include "strings.h"

#include "loom/core/log.h"
#include "loom/sys/wallpaper.h"

#include <shellapi.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr UINT_PTR kClockTimer = 1;
constexpr UINT_PTR kMediaTimer = 2;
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
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi_x, &dpi_y);
    const float scale = static_cast<float>(dpi_x) / 96.0f;
    const int bar_px = static_cast<int>(std::lround(iis::sizes::kBarHeight * scale));
    const int corner_px = static_cast<int>(std::lround(iis::rounding::kScreen * scale));

    if (!Create(L"LoomDesktop Bar", monitor_.left, monitor_.top, monitor_.right - monitor_.left, bar_px, dpi_x)) {
        return false;
    }

    WindowOptions corner_opts;
    corner_opts.click_through = true;
    corner_left_ = std::make_unique<ScreenCornerWindow>(Corner::TopLeft);
    corner_right_ = std::make_unique<ScreenCornerWindow>(Corner::TopRight);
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

void IiBar::Reposition() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    monitor_ = mi.rcMonitor;
    UINT dpi_x = 96, dpi_y = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi_x, &dpi_y);
    SetDpi(dpi_x);
    const float scale = DpiScale();
    const int bar_px = static_cast<int>(std::lround(iis::sizes::kBarHeight * scale));
    const int corner_px = static_cast<int>(std::lround(iis::rounding::kScreen * scale));

    const RECT granted = appbar_.ReserveTop(monitor_, bar_px);
    SetBounds(granted.left, granted.top, granted.right - granted.left, granted.bottom - granted.top);

    if (corner_left_) {
        corner_left_->SetDpi(dpi_x);
        corner_left_->SetBounds(monitor_.left, granted.bottom, corner_px, corner_px);
    }
    if (corner_right_) {
        corner_right_->SetDpi(dpi_x);
        corner_right_->SetBounds(monitor_.right - corner_px, granted.bottom, corner_px, corner_px);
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
    if (show_corners_ != s.screen_corners) {
        show_corners_ = s.screen_corners;
        if (corner_left_ && corner_right_) {
            if (show_corners_ && !hidden_for_fullscreen_) {
                corner_left_->Show();
                corner_right_->Show();
            } else {
                corner_left_->Hide();
                corner_right_->Hide();
            }
        }
    }
    RequestFrame();
}

void IiBar::SetFullscreenHidden(bool hidden) {
    if (hidden == hidden_for_fullscreen_) return;
    hidden_for_fullscreen_ = hidden;
    if (on_fullscreen) on_fullscreen(hidden);
    // Step aside for full-screen apps and games, as ii-windows did, without fighting them.
    if (hidden) {
        HideTrayTip();
        if (tray_overflow_) tray_overflow_->Dismiss();
        Hide();
        corner_left_->Hide();
        corner_right_->Hide();
    } else {
        Show();
        if (show_corners_) {
            corner_left_->Show();
            corner_right_->Show();
        }
    }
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
    switch (msg) {
        case sys::AppBar::kCallbackMessage:
            if (wp == ABN_POSCHANGED) {
                Reposition();
            } else if (wp == ABN_FULLSCREENAPP) {
                SetFullscreenHidden(lp != 0);
            }
            result = 0;
            return true;

        case WM_WINDOWPOSCHANGED:
            appbar_.OnWindowPosChanged();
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
    if (auto r = services_.resources.state.Consume()) resources_ = *r;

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

    l.ws_slots = std::clamp(std::max(desktops_.count + 1, kMinWorkspaceSlots), 1, kMaxWorkspaceSlots);
    const float ws_w = l.ws_slots * kSlot + kWsPadding * 2.0f;
    const float total = side + kMiddleSpacing + ws_w + kMiddleSpacing + side;
    const float x0 = std::round((width - total) * 0.5f);
    const float gt = kGroupInset, gb = height - kGroupInset;

    l.middle = D2D1::RectF(x0, 0, x0 + total, height);
    l.left_group = D2D1::RectF(x0, gt, x0 + side, gb);
    l.ws_group = D2D1::RectF(l.left_group.right + kMiddleSpacing, gt, l.left_group.right + kMiddleSpacing + ws_w, gb);
    l.right_group = D2D1::RectF(l.ws_group.right + kMiddleSpacing, gt, l.ws_group.right + kMiddleSpacing + side, gb);
    l.ws_x0 = l.ws_group.left + kWsPadding;

    // Left side: sidebar button, then the active window's two lines.
    const float rs = iis::rounding::kScreen;
    l.left_button = D2D1::RectF(rs, height * 0.5f - 15.0f, rs + 34.0f, height * 0.5f + 15.0f);
    l.active_window = D2D1::RectF(l.left_button.right + 10.0f, 0, std::max(l.left_button.right + 10.0f, l.middle.left - rs), height);

    // Resources + media (left center group).
    const float w100 = Painter::TextWidth(L"100", Font(iis::font_size::kSmall));
    const float res_w = kRing + 2.0f + w100;
    float x = l.left_group.left + kGroupPadding + 4.0f;
    l.resources_left = x;
    x += res_w;                                         // memory
    x += (6.0f + res_w) * swap_shown_.value;           // swap
    x += (6.0f + res_w) * cpu_shown_.value;            // cpu
    x += 4.0f;
    l.media = D2D1::RectF(x, gt, l.left_group.right - kGroupPadding, gb);

    // Clock group: [clock fill][util buttons][battery]
    float right = l.right_group.right - kGroupPadding;
    if (battery_.present && l.form < 2) {
        const float bw = iis::font_size::kLarge + 2.0f + Painter::TextWidth(L"100", Font(iis::font_size::kSmall)) + 6.0f;
        l.battery = D2D1::RectF(right - bw, gt, right, gb);
        right = l.battery.left - 4.0f;
    }
    if (l.form == 0 && show_util_) {
        right -= 4.0f;  // UtilButtons' outer spacing
        for (int i = 1; i >= 0; --i) {
            const float cy = height * 0.5f;
            l.util[static_cast<size_t>(i)] = D2D1::RectF(right - kUtilButton, cy - kUtilButton * 0.5f, right, cy + kUtilButton * 0.5f);
            right -= kUtilButton + 4.0f;
        }
    }
    l.clock = D2D1::RectF(l.right_group.left + kGroupPadding, gt, right, gb);

    // Right side: the indicators button hugs the right edge.
    const float iw = IndicatorsContentWidth() + 20.0f;
    l.indicators = D2D1::RectF(width - rs - iw, height * 0.5f - 15.0f, width - rs, height * 0.5f + 15.0f);

    // System tray (ii's SysTray, only in the full form): [overflow][icons][•] left of the
    // indicators. What does not fit goes to the overflow popup.
    const int count = static_cast<int>(tray_items_.size());
    if (count > 0 && l.form == 0) {
        const float dot_w = Painter::TextWidth(L"•", Font(iis::font_size::kLarger));
        l.tray_dot_x = l.indicators.left - kTrayToIndicators - dot_w;
        const float right = l.tray_dot_x - kTraySpacing;
        const float avail = right - (l.middle.right + rs);
        const float step = kTrayIcon + kTraySpacing;
        int fit = static_cast<int>(std::floor((avail + kTraySpacing) / step));
        if (fit < count) fit = static_cast<int>(std::floor((avail - kTrayMore) / step));
        fit = std::clamp(fit, 0, count);
        float x = right - (fit > 0 ? fit * step - kTraySpacing : 0.0f);
        const float cy = height * 0.5f;
        if (fit < count) {
            const float mx = x - (fit > 0 ? kTraySpacing : 0.0f) - kTrayMore;
            l.tray_more = D2D1::RectF(mx, cy - kTrayMore * 0.5f, mx + kTrayMore, cy + kTrayMore * 0.5f);
        }
        for (int i = 0; i < fit; ++i) {
            l.tray.push_back(D2D1::RectF(x, cy - kTrayIcon * 0.5f, x + kTrayIcon, cy + kTrayIcon * 0.5f));
            x += step;
        }
    }
    return l;
}

IiBar::Target IiBar::HitTest(float x, float y, int* slot) const {
    const Layout& l = layout_;
    if (slot) *slot = -1;
    if (x < l.middle.left) return Target::LeftSide;
    for (size_t i = 0; i < l.tray.size(); ++i) {
        if (x >= l.tray[i].left - kTraySpacing * 0.5f && x < l.tray[i].right + kTraySpacing * 0.5f) {
            if (slot) *slot = static_cast<int>(i);
            return Target::Tray;
        }
    }
    if (l.tray_more.right > l.tray_more.left && x >= l.tray_more.left - 4.0f && x < l.tray_more.right + 4.0f) return Target::TrayMore;
    if (x >= l.middle.right) return Target::RightSide;
    if (Contains(l.ws_group, x, y) || (x >= l.ws_group.left && x < l.ws_group.right)) {
        const int s = static_cast<int>(std::floor((x - l.ws_x0) / kSlot));
        if (slot) *slot = std::clamp(s, 0, l.ws_slots - 1);
        return Target::Workspaces;
    }
    for (size_t i = 0; i < l.util.size(); ++i) {
        if (l.form == 0 && show_util_ && Contains(Inset(l.util[i], -2, -4), x, y)) return i == 0 ? Target::UtilSnip : Target::UtilTheme;
    }
    if (x >= l.right_group.left && x < l.right_group.right) return Target::Clock;
    if (x >= l.left_group.left && x < l.left_group.right) return Target::Media;
    return Target::None;
}

// --------------------------------------------------------------------------------------
// Input

void IiBar::OnPointerMove(float x, float y) {
    int slot = -1;
    const Target t = HitTest(x, y, &slot);
    hover_ = t;
    left_hover_.SetTarget(t == Target::LeftSide ? 1.0f : 0.0f);
    right_hover_.SetTarget(t == Target::RightSide ? 1.0f : 0.0f);
    media_hover_.SetTarget(t == Target::Media ? 1.0f : 0.0f);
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
    hover_ = Target::None;
    hover_slot_ = -1;
    HideTrayTip();
    for (SpringValue* s : {&tray_more_hover_, &left_hover_, &right_hover_, &media_hover_, &clock_hover_, &hover_alpha_,
                           &util_hover_[0], &util_hover_[1]}) {
        s->SetTarget(0.0f);
    }
    RequestFrame();
}

void IiBar::OnPointerDown(PointerButton, float x, float y) {
    pressed_ = HitTest(x, y, &pressed_slot_);
    if (pressed_ != Target::TrayMore && tray_overflow_ && tray_overflow_->IsOpen()) tray_overflow_->Dismiss();
    RequestFrame();
}

void IiBar::OnPointerUp(PointerButton button, float x, float y) {
    int slot = -1;
    const Target t = HitTest(x, y, &slot);
    const Target pressed = pressed_;
    pressed_ = Target::None;
    RequestFrame();
    if (t != pressed) return;

    switch (t) {
        case Target::Tray:
            if (slot >= 0 && slot == pressed_slot_ && slot < static_cast<int>(tray_items_.size())) {
                const std::wstring key = tray_items_[static_cast<size_t>(slot)].key;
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
            if (button == PointerButton::Left && slot >= 0) {
                sys::VirtualDesktopService::SwitchTo(desktops_.current, slot, desktops_.count);
            } else if (button == PointerButton::Right) {
                PressWinTab();  // ii opens its overview here; Task View until Loom has one
            }
            break;
        case Target::Media:
            if (button == PointerButton::Middle || button == PointerButton::Left) services_.media.TogglePlayPause();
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
            if (button == PointerButton::Left && on_right_sidebar) on_right_sidebar();
            break;
        case Target::RightSide:
            if (button == PointerButton::Left && on_right_sidebar) on_right_sidebar();
            break;
        case Target::LeftSide:
            if (button == PointerButton::Left && on_left_sidebar) on_left_sidebar();
            break;
        case Target::None:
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
            if (delta < 0 && desktops_.current + 1 < desktops_.count) sys::VirtualDesktopService::Step(+1);
            else if (delta > 0 && desktops_.current > 0) sys::VirtualDesktopService::Step(-1);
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
    p.FillRect(D2D1::RectF(0, 0, w, h), colors_.layer0);

    DrawLeftSide(p, layout_);
    p.FillRoundRect(layout_.left_group, iis::rounding::kSmall, colors_.layer1);
    p.FillRoundRect(layout_.ws_group, iis::rounding::kSmall, colors_.layer1);
    p.FillRoundRect(layout_.right_group, iis::rounding::kSmall, colors_.layer1);
    DrawResourcesAndMedia(p, layout_);
    DrawWorkspaces(p, layout_);
    DrawClockGroup(p, layout_);
    DrawRightSide(p, layout_);
    DrawTray(p, layout_);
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
    const ColorRgba hover_bg = colors_.layer1_hover.WithAlpha(colors_.layer1_hover.a * left_hover_.value);
    p.FillRoundRect(l.left_button, iis::rounding::kFull, hover_bg);
    const float bcx = (l.left_button.left + l.left_button.right) * 0.5f;
    p.Icon(L"auto_awesome", bcx, l.height * 0.5f, iis::font_size::kLarger, colors_.on_layer0, 1.0f);

    const auto& s = Strings::Get();
    std::wstring top, bottom;
    if (active_.is_desktop) {
        wchar_t ws[64]{};
        swprintf_s(ws, s.workspace_fmt, desktops_.current + 1);
        top = s.desktop;
        bottom = ws;
    } else {
        top = active_.app_name;
        bottom = active_.title;
    }
    const D2D1_RECT_F aw = l.active_window;
    const float cy = l.height * 0.5f;
    p.Text(top, D2D1::RectF(aw.left, cy - 15.0f, aw.right, cy - 1.0f), colors_.subtext, Font(iis::font_size::kSmaller));
    p.Text(bottom, D2D1::RectF(aw.left, cy - 3.0f, aw.right, cy + 15.0f), colors_.on_layer0, Font(iis::font_size::kSmall));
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
    auto trailing_rect = [&](float a, float b) {
        const float left = std::min(a, b) * kSlot + kActiveMargin;
        const float len = std::fabs(a - b) * kSlot + kActiveSize;
        return D2D1::RectF(x0 + left, cy - kActiveSize * 0.5f, x0 + left + len, cy + kActiveSize * 0.5f);
    };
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
    if (tray_hover_ >= static_cast<int>(tray_items_.size())) HideTrayTip();
    if (tray_items_.empty() && tray_overflow_) tray_overflow_->Dismiss();
    RequestFrame();
}

std::vector<sys::TrayItem> IiBar::OverflowItems() const {
    const size_t in_bar = std::min(layout_.tray.size(), tray_items_.size());
    return std::vector<sys::TrayItem>(tray_items_.begin() + static_cast<std::ptrdiff_t>(in_bar), tray_items_.end());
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
    if (slot < 0 || slot >= static_cast<int>(layout_.tray.size()) || slot >= static_cast<int>(tray_items_.size())) return;
    const sys::TrayItem& item = tray_items_[static_cast<size_t>(slot)];
    RECT wr{};
    GetWindowRect(Hwnd(), &wr);
    const float s = DpiScale();
    const D2D1_RECT_F r = layout_.tray[static_cast<size_t>(slot)];
    if (tray_tip_) tray_tip_->ShowText(item.tip, wr.left + static_cast<int>(std::lround((r.left + r.right) * 0.5f * s)), wr.bottom);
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
    tray_overflow_->Open(OverflowItems(), wr.left + static_cast<int>(std::lround((r.left + r.right) * 0.5f * s)), wr.bottom);
    RequestFrame();
}

void IiBar::PublishTrayRects() {
    if (tray_items_.empty()) return;
    if (tray_overflow_ && tray_overflow_->IsOpen()) tray_overflow_->SetItems(OverflowItems());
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
    for (size_t i = 0; i < tray_items_.size(); ++i) {
        tray_host_->SetIconRect(tray_items_[i].key, i < layout_.tray.size() ? to_screen(layout_.tray[i]) : more);
    }
}

void IiBar::DrawTray(Painter& p, const Layout& l) {
    if (l.tray_dot_x <= 0.0f) return;
    const float cy = l.height * 0.5f;
    for (size_t i = 0; i < l.tray.size() && i < tray_items_.size(); ++i) {
        DrawTrayIcon(p, tray_icons_.Get(p.Ctx(), tray_items_[i], tray_mono_), l.tray[i], tray_mono_, colors_);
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
}

} // namespace loom::shell
