#include "osd.h"

#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

// ii: OsdValueIndicator.qml (sizes.osdWidth 180, paddings 10/9/20, icon 30), osd.timeout 1000 ms.
constexpr float kElev = iis::sizes::kElevationMargin;
constexpr float kWidth = 180.0f;
constexpr float kIconBox = 30.0f;
constexpr float kPadV = 9.0f;
constexpr float kPadL = 10.0f;
constexpr float kPadR = 20.0f;
constexpr float kHeight = kIconBox + kPadV * 2;
constexpr UINT_PTR kHideTimer = 1;
constexpr UINT kTimeoutMs = 1000;
constexpr ULONGLONG kExpectMs = 800;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }

} // namespace

bool Osd::Init(const iis::Colors& colors) {
    colors_ = colors;
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = 96, dpi_y = 96;
    dpi = loom::m3e::LoomDpiForMonitor(monitor);
    (void)dpi_y;
    WindowOptions opts;
    opts.click_through = true;  // never in the way of the mouse
    return Create(L"LoomDesktop OSD", 0, 0, 1, 1, dpi, opts);
}

void Osd::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void Osd::Reposition() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const float s = DpiScale();
    const int w = static_cast<int>(std::ceil((kWidth + kElev * 2) * s));
    const int h = static_cast<int>(std::ceil((kHeight + kElev * 2) * s));
    // Under the bar: the work area starts below it.
    SetBounds((mi.rcWork.left + mi.rcWork.right - w) / 2, mi.rcWork.top, w, h);
}

void Osd::ExpectVolume() {
    expect_volume_until_ = GetTickCount64() + kExpectMs;
}

void Osd::ExpectBrightness() {
    expect_brightness_until_ = GetTickCount64() + kExpectMs;
}

void Osd::OnVolume(float value, bool muted) {
    if (GetTickCount64() > expect_volume_until_) return;
    Present(muted ? L"volume_off" : value < 0.01f ? L"volume_mute" : value < 0.5f ? L"volume_down" : L"volume_up",
            Spanish() ? L"Volumen" : L"Volume", muted ? 0.0f : value);
}

void Osd::OnBrightness(float value) {
    if (GetTickCount64() > expect_brightness_until_) return;
    Present(L"light_mode", Spanish() ? L"Brillo" : L"Brightness", value);
}

void Osd::Present(const wchar_t* icon, const std::wstring& name, float value) {
    const bool same = shown_ && name == name_;
    icon_ = icon;
    name_ = name;
    if (same) value_.SetTarget(std::clamp(value, 0.0f, 1.0f));
    else value_.Snap(std::clamp(value, 0.0f, 1.0f));
    if (!shown_) {
        shown_ = true;
        Reposition();
        reveal_.SetTarget(1.0f);
        Show();
    }
    SetTimer(Hwnd(), kHideTimer, kTimeoutMs, nullptr);
    RequestFrame();
}

void Osd::OnTimer(UINT_PTR id) {
    if (id != kHideTimer) return;
    KillTimer(Hwnd(), kHideTimer);
    shown_ = false;
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

bool Osd::OnTick(float dt) {
    bool active = false;
    for (SpringValue* s : {&reveal_, &value_}) active |= s->Step(dt);
    if (!shown_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return active;
}

void Osd::OnRender(ID2D1DeviceContext5* ctx, float w, float) {
    Painter p(ctx);
    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const float y0 = kElev - 12.0f * (1.0f - v);  // slides down from under the bar
    const D2D1_RECT_F pill = D2D1::RectF(kElev, y0, w - kElev, y0 + kHeight);
    p.PushOpacity(v);
    p.Shadow(pill, iis::rounding::kFull, ColorRgba{0, 0, 0, 0.45f});
    p.FillRoundRect(pill, iis::rounding::kFull, colors_.layer0);
    p.StrokeRoundRect(pill, iis::rounding::kFull, colors_.layer0_border, 1.0f);

    const float cy = (pill.top + pill.bottom) * 0.5f;
    p.Icon(icon_, pill.left + kPadL + kIconBox * 0.5f, cy, 26.0f, colors_.on_layer0, 1.0f);

    // Column: name and value on one line, progress bar below (text aligned to its round ends).
    const float bar_h = 5.0f;
    const float col_l = pill.left + kPadL + kIconBox + 10.0f;
    const float col_r = pill.right - kPadR;
    const FontSpec f = Font(iis::font_size::kSmall, 500.0f);
    const float value = std::clamp(value_.value, 0.0f, 1.0f);
    p.Text(name_, D2D1::RectF(col_l + bar_h * 0.5f, pill.top + 5.0f, col_r - 34.0f, cy + 4.0f), colors_.on_layer0, f);
    p.Text(std::to_wstring(static_cast<int>(std::lround(value * 100.0f))), D2D1::RectF(col_r - 40.0f, pill.top + 5.0f, col_r - bar_h * 0.5f, cy + 4.0f),
           colors_.on_layer0, f, DWRITE_TEXT_ALIGNMENT_TRAILING);
    const float by = cy + 8.0f;
    const D2D1_RECT_F track = D2D1::RectF(col_l, by, col_r, by + bar_h);
    p.FillRoundRect(track, iis::rounding::kFull, colors_.secondary_container);
    if (value > 0.0f) {
        p.FillRoundRect(D2D1::RectF(col_l, by, std::max(col_l + bar_h, col_l + (col_r - col_l) * value), by + bar_h), iis::rounding::kFull,
                        colors_.primary);
    }
    p.PopLayer();
}

} // namespace loom::shell
