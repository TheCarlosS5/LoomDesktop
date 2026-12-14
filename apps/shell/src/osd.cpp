#include "osd.h"

#include "loom/sys/start_blocker.h"

#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr float kElev = 14.0f;
constexpr float kTopRest = 8.0f;
constexpr float kHeight = 50.0f;
constexpr float kValueW = 212.0f;
constexpr float kMinStatusW = 168.0f;
constexpr float kMaxStatusW = 340.0f;
constexpr float kBadgeR = 17.0f;

constexpr UINT_PTR kHideTimer = 1;
constexpr UINT_PTR kLockTimer = 2;
constexpr UINT kValueTimeoutMs = 1050;
constexpr UINT kStatusTimeoutMs = 1750;
constexpr ULONGLONG kExpectMs = 800;

// Enter drops smoothly out of the top bar with gentle M3E spring life;
// Retract pulls cleanly back up into the top bar edge with zero bounce (iOS banner feel).
constexpr SpringSpec kEnterSpring{440.0f, 0.76f};
constexpr SpringSpec kRetractSpring{340.0f, 1.0f};

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }

std::wstring Truncate(const std::wstring& s, size_t max_chars) {
    if (s.size() <= max_chars) return s;
    return s.substr(0, max_chars - 1) + L"…";
}

} // namespace

bool Osd::Init(const iis::Colors& colors) {
    colors_ = colors;
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    const UINT dpi = loom::m3e::LoomDpiForMonitor(monitor);
    WindowOptions opts;
    opts.click_through = true;  // never intercepts clicks
    return Create(L"LoomDesktop OSD", 0, 0, 1, 1, dpi, opts);
}

void Osd::OnCreated() {
    caps_on_ = (GetKeyState(VK_CAPITAL) & 1) != 0;
    num_on_ = (GetKeyState(VK_NUMLOCK) & 1) != 0;
    scroll_on_ = (GetKeyState(VK_SCROLL) & 1) != 0;
}

void Osd::SetRawKeyboardWatch(bool enabled) {
    if (!Hwnd() || raw_keyboard_registered_ == enabled) return;
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01;  // HID_USAGE_PAGE_GENERIC
    rid.usUsage = 0x06;      // HID_USAGE_GENERIC_KEYBOARD
    rid.dwFlags = enabled ? RIDEV_INPUTSINK : RIDEV_REMOVE;
    rid.hwndTarget = enabled ? Hwnd() : nullptr;
    if (RegisterRawInputDevices(&rid, 1, sizeof(rid))) {
        raw_keyboard_registered_ = enabled;
    }
}

void Osd::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void Osd::SetMacOsMode(bool on, bool dark) {
    if (macos_mode_ == on && dark_ == dark) return;
    macos_mode_ = on;
    dark_ = dark;
    if (IsVisible()) RequestFrame();
}

void Osd::SeedState(const sys::BatteryState& battery, const sys::NetworkState&, const sys::AudioState&) {
    // Battery is read synchronously at bar init; network/audio/radios arrive asynchronously
    // on the service thread, so each of those records its own first snapshot silently.
    last_battery_ = battery;
    has_battery_ = true;
}

void Osd::Reposition() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const float s = DpiScale();
    const int w = static_cast<int>(std::ceil((kMaxStatusW + kElev * 2.0f) * s));
    const int h = static_cast<int>(std::ceil((kTopRest + kHeight + kElev + 16.0f) * s));
    // Flush against the bottom edge of the top bar so the pill emerges from and tucks into it.
    SetBounds((mi.rcWork.left + mi.rcWork.right - w) / 2, mi.rcWork.top, w, h);
}

void Osd::ExpectVolume() {
    expect_volume_until_ = GetTickCount64() + kExpectMs;
}

void Osd::ExpectBrightness() {
    expect_brightness_until_ = GetTickCount64() + kExpectMs;
}

void Osd::OnAudio(const sys::AudioState& audio) {
    const bool expecting = GetTickCount64() <= expect_volume_until_;
    if (expecting) {
        PresentValue(audio.muted ? L"volume_off" : audio.volume < 0.01f ? L"volume_mute" : audio.volume < 0.5f ? L"volume_down" : L"volume_up",
                     T(L"Volume", L"Volumen"), audio.muted ? 0.0f : audio.volume);
    } else if (has_audio_) {
        if (audio.has_input && last_audio_.has_input && audio.mic_muted != last_audio_.mic_muted) {
            ShowStatus(audio.mic_muted ? L"mic_off" : L"mic",
                       audio.mic_muted ? T(L"Microphone muted", L"Micrófono silenciado") : T(L"Microphone on", L"Micrófono activado"),
                       audio.mic_muted ? L"OFF" : L"ON", audio.mic_muted ? Tone::Alert : Tone::Active);
        } else if (audio.has_output && last_audio_.has_output && audio.muted != last_audio_.muted) {
            ShowStatus(audio.muted ? L"volume_off" : L"volume_up",
                       audio.muted ? T(L"Sound muted", L"Sonido silenciado") : T(L"Sound on", L"Sonido activado"),
                       audio.muted ? L"OFF" : std::to_wstring(static_cast<int>(std::lround(audio.volume * 100.0f))) + L"%",
                       audio.muted ? Tone::Alert : Tone::Active);
        }
    }
    last_audio_ = audio;
    if (audio.has_output || audio.has_input) has_audio_ = true;
}

void Osd::OnBrightness(float value) {
    if (GetTickCount64() > expect_brightness_until_) return;
    PresentValue(L"light_mode", T(L"Brightness", L"Brillo"), value);
}

void Osd::OnBattery(const sys::BatteryState& battery) {
    if (!has_battery_) {
        last_battery_ = battery;
        has_battery_ = true;
        return;
    }
    const bool plugged_changed = battery.plugged != last_battery_.plugged;
    const bool saver_changed = battery.saver != last_battery_.saver;
    last_battery_ = battery;

    if (plugged_changed) {
        const std::wstring pct = battery.present ? (std::to_wstring(battery.percent) + L"%") : L"AC";
        if (battery.plugged) {
            ShowStatus(L"bolt", T(L"Power connected", L"Energía conectada"), pct, Tone::Active, 2100);
        } else {
            ShowStatus(L"battery_std", T(L"On battery", L"Usando batería"), pct, Tone::Muted, 2100);
        }
    } else if (saver_changed) {
        ShowStatus(L"battery_saver", T(L"Battery saver", L"Ahorro de batería"), battery.saver ? L"ON" : L"OFF",
                   battery.saver ? Tone::Active : Tone::Muted, 1850);
    }
}

void Osd::OnRadio(const sys::RadioState& radio) {
    if (!has_radio_) {
        last_radio_ = radio;
        has_radio_ = true;
        return;
    }
    const bool wifi_changed = radio.wifi_present && last_radio_.wifi_present && radio.wifi_on != last_radio_.wifi_on;
    const bool bt_changed = radio.bluetooth_present && last_radio_.bluetooth_present && radio.bluetooth_on != last_radio_.bluetooth_on;
    last_radio_ = radio;

    if (wifi_changed) {
        last_wifi_radio_at_ = GetTickCount64();
        ShowStatus(radio.wifi_on ? L"wifi" : L"wifi_off",
                   radio.wifi_on ? T(L"Wi-Fi enabled", L"Wi-Fi activado") : T(L"Wi-Fi disabled", L"Wi-Fi desactivado"),
                   radio.wifi_on ? L"ON" : L"OFF", radio.wifi_on ? Tone::Active : Tone::Muted, 1900);
    } else if (bt_changed) {
        ShowStatus(radio.bluetooth_on ? L"bluetooth" : L"bluetooth_disabled",
                   radio.bluetooth_on ? T(L"Bluetooth enabled", L"Bluetooth activado") : T(L"Bluetooth disabled", L"Bluetooth desactivado"),
                   radio.bluetooth_on ? L"ON" : L"OFF", radio.bluetooth_on ? Tone::Active : Tone::Muted, 1900);
    }
}

void Osd::OnNetwork(const sys::NetworkState& network) {
    if (!has_network_) {
        last_network_ = network;
        has_network_ = true;
        return;
    }
    const bool conn_changed = network.connected != last_network_.connected;
    const bool ssid_changed = network.connected && network.wifi && !network.ssid.empty() && network.ssid != last_network_.ssid;
    const bool was_wifi = last_network_.wifi;
    last_network_ = network;

    const bool just_toggled_wifi = GetTickCount64() - last_wifi_radio_at_ < 2500;
    if (ssid_changed || (conn_changed && network.connected && network.wifi)) {
        ShowStatus(L"wifi", T(L"Wi-Fi connected", L"Wi-Fi conectado"), Truncate(network.ssid, 16), Tone::Active, 2000);
    } else if (conn_changed && !network.connected) {
        if (was_wifi && !just_toggled_wifi) {
            ShowStatus(L"wifi_off", T(L"Wi-Fi disconnected", L"Wi-Fi desconectado"), L"OFF", Tone::Muted, 1900);
        } else if (!was_wifi) {
            ShowStatus(L"lan", T(L"Ethernet disconnected", L"Ethernet desconectado"), L"OFF", Tone::Muted, 1900);
        }
    } else if (conn_changed && network.connected && !network.wifi) {
        ShowStatus(L"lan", T(L"Ethernet connected", L"Ethernet conectado"), L"ON", Tone::Active, 1900);
    }
}

void Osd::OnDarkMode(bool dark) {
    ShowStatus(dark ? L"dark_mode" : L"light_mode", dark ? T(L"Dark mode", L"Modo oscuro") : T(L"Light mode", L"Modo claro"),
               dark ? T(L"Dark", L"Oscuro") : T(L"Light", L"Claro"), Tone::Active, 1500);
}

void Osd::OnGameMode(bool on) {
    ShowStatus(L"sports_esports", on ? T(L"Game mode on", L"Modo juego activado") : T(L"Game mode off", L"Modo juego desactivado"),
               on ? L"ON" : L"OFF", on ? Tone::Active : Tone::Muted, 1750);
}

void Osd::CheckLockKeys() {
    const bool caps = (GetKeyState(VK_CAPITAL) & 1) != 0;
    const bool num = (GetKeyState(VK_NUMLOCK) & 1) != 0;
    const bool scroll = (GetKeyState(VK_SCROLL) & 1) != 0;

    if (caps != caps_on_) {
        caps_on_ = caps;
        ShowStatus(L"keyboard_capslock", T(L"Caps Lock", L"Bloq Mayús"), caps ? L"ON" : L"OFF",
                   caps ? Tone::Active : Tone::Muted, 1500);
    } else if (num != num_on_) {
        num_on_ = num;
        ShowStatus(L"pin", T(L"Num Lock", L"Bloq Num"), num ? L"ON" : L"OFF",
                   num ? Tone::Active : Tone::Muted, 1500);
    } else if (scroll != scroll_on_) {
        scroll_on_ = scroll;
        ShowStatus(L"swap_vert", T(L"Scroll Lock", L"Bloq Despl"), scroll ? L"ON" : L"OFF",
                   scroll ? Tone::Active : Tone::Muted, 1500);
    }
}

void Osd::PresentValue(const wchar_t* icon, const std::wstring& name, float value) {
    const bool same = shown_ && mode_ == Mode::Value && name == title_;
    mode_ = Mode::Value;
    tone_ = Tone::Active;
    icon_ = icon;
    title_ = name;
    badge_.clear();
    if (same) value_.SetTarget(std::clamp(value, 0.0f, 1.0f));
    else value_.Snap(std::clamp(value, 0.0f, 1.0f));
    OpenOrMorph(kValueW, kValueTimeoutMs, !same && shown_);
}

void Osd::ShowStatus(const wchar_t* icon, const std::wstring& title, const std::wstring& badge, Tone tone, UINT timeout_ms) {
    const bool was_shown = shown_;
    mode_ = Mode::Status;
    tone_ = tone;
    icon_ = icon;
    title_ = title;
    badge_ = badge;

    const float title_w = std::ceil(Painter::TextWidth(title_, Font(13.5f, 600.0f)));
    const float badge_w = badge_.empty() ? 0.0f : std::min(116.0f, std::max(38.0f, std::ceil(Painter::TextWidth(badge_, Font(11.0f, 700.0f))) + 18.0f));
    // Match OnRender geometry exactly: left badge (52) + title + breathing room (8) + right chip (10 + bw + 10).
    const float needed = 52.0f + title_w + 8.0f + (badge_.empty() ? 14.0f : (10.0f + badge_w + 10.0f));
    const float target_w = std::clamp(needed, kMinStatusW, kMaxStatusW);
    OpenOrMorph(target_w, timeout_ms, was_shown);
}

void Osd::OpenOrMorph(float target_width, UINT timeout_ms, bool pulse) {
    reveal_.spec = kEnterSpring;
    reveal_.SetTarget(1.0f);
    if (!IsVisible()) {
        pill_w_.Snap(target_width);
        bump_.Snap(0.0f);
        Reposition();
        Show();
    } else {
        pill_w_.SetTarget(target_width);
        if (pulse) bump_.velocity = 1.8f;
    }
    shown_ = true;
    SetTimer(Hwnd(), kHideTimer, timeout_ms, nullptr);
    RequestFrame();
}

void Osd::OnTimer(UINT_PTR id) {
    if (id == kHideTimer) {
        KillTimer(Hwnd(), kHideTimer);
        shown_ = false;
        reveal_.spec = kRetractSpring;
        reveal_.SetTarget(0.0f);
        RequestFrame();
    } else if (id == kLockTimer) {
        KillTimer(Hwnd(), kLockTimer);
        CheckLockKeys();
    }
}

bool Osd::OnMessage(UINT msg, WPARAM, LPARAM lp, LRESULT& result) {
    switch (msg) {
        case sys::StartBlocker::kWmLockKey:
            // Brief delay so Windows commits the toggled lock state before GetKeyState().
            SetTimer(Hwnd(), kLockTimer, 25, nullptr);
            result = 0;
            return true;
        case WM_INPUT: {
            RAWINPUT raw{};
            UINT size = sizeof(raw);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) !=
                    static_cast<UINT>(-1) &&
                raw.header.dwType == RIM_TYPEKEYBOARD) {
                const USHORT vk = raw.data.keyboard.VKey;
                if (vk == VK_CAPITAL || vk == VK_NUMLOCK || vk == VK_SCROLL) {
                    // Brief delay so Windows commits the toggled lock state before GetKeyState().
                    SetTimer(Hwnd(), kLockTimer, 25, nullptr);
                }
            }
            return false;
        }
        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED:
            if (IsVisible()) Reposition();
            result = 0;
            return msg == WM_DPICHANGED;
        default:
            return false;
    }
}

bool Osd::OnTick(float dt) {
    bool active = false;
    for (SpringValue* s : {&reveal_, &value_, &pill_w_, &bump_}) active |= s->Step(dt);
    if (!shown_ && reveal_.value <= 0.004f && std::fabs(reveal_.velocity) <= 0.05f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return active;
}

void Osd::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    const float rv = reveal_.value;
    const float rv01 = std::clamp(rv, 0.0f, 1.0f);
    if (rv <= -0.05f) return;

    // Clip at y = 0 (bottom edge of the top bar) so the pill visibly drops out from and
    // retracts smoothly back up into the top bar like an iOS notification / Dynamic Island.
    ctx->PushAxisAlignedClip(D2D1::RectF(0.0f, 0.0f, w, h), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    const float y_hidden = -(kHeight + 10.0f);
    const float y_pill = y_hidden + (kTopRest - y_hidden) * rv;
    const float pw = std::clamp(pill_w_.value, 150.0f, kMaxStatusW);
    const float cx = w * 0.5f;
    const D2D1_RECT_F pill = D2D1::RectF(cx - pw * 0.5f, y_pill, cx + pw * 0.5f, y_pill + kHeight);

    // Subtle Dynamic-Island gather/expand anchored at top-center (cx, 0) as it retracts upward.
    const float sx = (0.76f + 0.24f * rv01) * (1.0f + 0.028f * bump_.value);
    const float sy = (0.84f + 0.16f * rv01) * (1.0f + 0.020f * bump_.value);
    ctx->SetTransform(D2D1::Matrix3x2F::Scale(sx, sy, D2D1::Point2F(cx, 0.0f)));

    // Keep full legibility while sliding up; only soften alpha right at the top-bar lip.
    const float alpha = std::clamp(rv * 4.2f, 0.0f, 1.0f);
    p.PushOpacity(alpha);

    if (rv01 > 0.12f) {
        p.Shadow(pill, iis::rounding::kFull, ColorRgba{0, 0, 0, 0.42f * rv01}, 10.0f, 3.0f);
    }
    const ColorRgba pill_bg = macos_mode_
        ? SurfaceFill(dark_ ? ColorRgba{0.05f, 0.06f, 0.08f, 0.94f} : ColorRgba{0.96f, 0.97f, 0.99f, 0.92f})
        : SurfaceFill(colors_.layer0);
    const ColorRgba pill_border = macos_mode_
        ? (dark_ ? ColorRgba{1.0f, 1.0f, 1.0f, 0.16f} : ColorRgba{0.0f, 0.0f, 0.0f, 0.10f})
        : colors_.layer0_border;
    const ColorRgba pill_fg = macos_mode_
        ? (dark_ ? ColorRgba{0.96f, 0.97f, 1.0f, 1.0f} : ColorRgba{0.10f, 0.12f, 0.16f, 1.0f})
        : colors_.on_layer0;
    const ColorRgba pill_sub = macos_mode_
        ? (dark_ ? ColorRgba{0.72f, 0.75f, 0.82f, 1.0f} : ColorRgba{0.38f, 0.42f, 0.48f, 1.0f})
        : colors_.subtext;
    p.FillRoundRect(pill, iis::rounding::kFull, pill_bg);
    p.StrokeRoundRect(pill, iis::rounding::kFull, pill_border, 1.0f);

    const float cy = (pill.top + pill.bottom) * 0.5f;
    const float icx = pill.left + 8.0f + kBadgeR;

    if (mode_ == Mode::Value) {
        p.FillCircle(icx, cy, kBadgeR, colors_.primary_container);
        p.Icon(icon_, icx, cy, 19.0f, colors_.on_primary_container, 1.0f);

        const float bar_h = 5.0f;
        const float col_l = pill.left + 8.0f + kBadgeR * 2.0f + 10.0f;
        const float col_r = pill.right - 18.0f;
        const FontSpec f = Font(13.0f, 600.0f);
        const float value = std::clamp(value_.value, 0.0f, 1.0f);
        p.Text(title_, D2D1::RectF(col_l, pill.top + 8.0f, col_r - 36.0f, cy + 3.0f), pill_fg, f);
        p.Text(std::to_wstring(static_cast<int>(std::lround(value * 100.0f))) + L"%",
               D2D1::RectF(col_r - 44.0f, pill.top + 8.0f, col_r, cy + 3.0f), pill_sub, Font(12.0f, 600.0f),
               DWRITE_TEXT_ALIGNMENT_TRAILING);
        const float by = cy + 8.0f;
        p.FillRoundRect(D2D1::RectF(col_l, by, col_r, by + bar_h), iis::rounding::kFull, colors_.secondary_container);
        if (value > 0.0f) {
            p.FillRoundRect(D2D1::RectF(col_l, by, std::max(col_l + bar_h, col_l + (col_r - col_l) * value), by + bar_h),
                            iis::rounding::kFull, colors_.primary);
        }
    } else {
        // Status banner pill: tonal icon badge + crisp title + status capsule.
        ColorRgba badge_bg = colors_.primary_container;
        ColorRgba badge_fg = colors_.on_primary_container;
        ColorRgba chip_bg = colors_.primary;
        ColorRgba chip_fg = colors_.on_primary;
        float icon_fill = 1.0f;
        if (tone_ == Tone::Muted) {
            badge_bg = macos_mode_ ? ColorRgba{0.16f, 0.18f, 0.22f, 1.0f} : colors_.layer2;
            badge_fg = pill_sub;
            chip_bg = macos_mode_ ? ColorRgba{0.16f, 0.18f, 0.22f, 1.0f} : colors_.layer2;
            chip_fg = pill_sub;
            icon_fill = 0.0f;
        } else if (tone_ == Tone::Alert) {
            badge_bg = colors_.error.WithAlpha(0.18f);
            badge_fg = colors_.error;
            chip_bg = colors_.error;
            chip_fg = colors_.on_error;
            icon_fill = 1.0f;
        }

        p.FillCircle(icx, cy, kBadgeR, badge_bg);
        p.Icon(icon_, icx, cy, 19.0f, badge_fg, icon_fill);

        float text_r = pill.right - 16.0f;
        if (!badge_.empty()) {
            const FontSpec bf = Font(11.0f, 700.0f);
            const float bw = std::min(116.0f, std::max(38.0f, Painter::TextWidth(badge_, bf) + 18.0f));
            const D2D1_RECT_F chip = D2D1::RectF(pill.right - 10.0f - bw, cy - 12.0f, pill.right - 10.0f, cy + 12.0f);
            p.FillRoundRect(chip, iis::rounding::kFull, chip_bg);
            p.Text(badge_, chip, chip_fg, bf, DWRITE_TEXT_ALIGNMENT_CENTER);
            text_r = chip.left - 10.0f;
        }
        p.Text(title_, D2D1::RectF(pill.left + 52.0f, pill.top, text_r, pill.bottom), pill_fg, Font(13.5f, 600.0f));
    }

    p.PopLayer();
    ctx->SetTransform(D2D1::Matrix3x2F::Identity());
    ctx->PopAxisAlignedClip();
}

} // namespace loom::shell
