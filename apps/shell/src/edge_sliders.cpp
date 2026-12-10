#include "edge_sliders.h"

#include "sidebar_right.h"

#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr float kSliderW = 44.0f;
constexpr float kSliderH = 210.0f;
constexpr float kGap = 10.0f;
constexpr float kPad = 10.0f;
constexpr float kMargin = 18.0f;    // shadow room around the panel
constexpr float kEdgeGap = 6.0f;    // panel to screen edge
constexpr float kStripShare = 0.34f;  // the middle third of the edge triggers it
constexpr UINT_PTR kLeaveTimer = 1;

FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float MidX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }

UINT PrimaryDpi() {
    UINT dpi = 96, dpi_y = 96;
    dpi = loom::m3e::LoomDpiForMonitor(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY));
    (void)dpi_y;
    return dpi;
}

RECT WorkArea() {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    return mi.rcWork;
}

} // namespace

EdgeSliders::EdgeSliders(Services& services, SidebarRight& right) : services_(services), right_(right) {}

EdgeSliders::~EdgeSliders() = default;

bool EdgeSliders::Init(const iis::Colors& colors, const sys::AudioState& audio) {
    colors_ = colors;
    audio_ = audio;
    const UINT dpi = PrimaryDpi();
    WindowOptions opts;  // topmost, never activates
    if (!Create(L"LoomDesktop Edge Sliders", 0, 0, 1, 1, dpi, opts)) return false;
    strips_ok_ = true;
    for (int side = 0; side < 2; ++side) {
        strips_[side].on_touch = [this, side] { Touch(side); };
        strips_ok_ = strips_[side].Create(side ? L"LoomDesktop Edge Right" : L"LoomDesktop Edge Left", 0, 0, 1, 1, dpi, opts) && strips_ok_;
    }
    PlaceStrips();
    UpdateStrips();
    return true;
}

void EdgeSliders::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void EdgeSliders::SetAudio(const sys::AudioState& audio) {
    audio_ = audio;
    if (IsVisible()) RequestFrame();
}

void EdgeSliders::OnBrightness(float value) {
    brightness_ = value;
    if (IsVisible()) RequestFrame();
}

void EdgeSliders::SetEnabled(bool enabled) {
    enabled_ = enabled;
    if (!enabled) Dismiss();
    UpdateStrips();
}

void EdgeSliders::SetSuspended(bool suspended) {
    suspended_ = suspended;
    if (suspended) Dismiss();
    UpdateStrips();
}

void EdgeSliders::UpdateStrips() {
    if (!strips_ok_) return;
    for (auto& s : strips_) {
        if (enabled_ && !suspended_) s.Show();
        else s.Hide();
    }
}

void EdgeSliders::PlaceStrips() {
    if (!strips_ok_) return;
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    const RECT work = mi.rcWork;
    const int h = static_cast<int>((work.bottom - work.top) * kStripShare);
    const int top = (work.top + work.bottom - h) / 2;
    // On the monitor's own edges: that is where the pointer stops.
    strips_[0].SetBounds(mi.rcMonitor.left, top, 1, h);
    strips_[1].SetBounds(mi.rcMonitor.right - 1, top, 1, h);
}

std::vector<EdgeSliders::Kind> EdgeSliders::Kinds() const {
    // One slider per edge: volume on the right, brightness on the left (no microphone).
    std::vector<Kind> out;
    if (side_ == 1 && audio_.has_output) out.push_back(kVolume);
    if (side_ == 0 && right_.BrightnessAvailable()) out.push_back(kBrightness);
    return out;
}

void EdgeSliders::Reposition() {
    const size_t n = std::max<size_t>(1, Kinds().size());
    const float s = DpiScale();
    const float panel_h = kPad * 2 + n * kSliderH + (n - 1) * kGap;
    const int w = static_cast<int>(std::ceil((kSliderW + kPad * 2 + kMargin * 2 + kEdgeGap) * s));
    const int h = static_cast<int>(std::ceil((panel_h + kMargin * 2) * s));
    const RECT work = WorkArea();
    const int x = side_ ? work.right - w : work.left;
    SetBounds(x, (work.top + work.bottom - h) / 2, w, h);
}

void EdgeSliders::Touch(int side) {
    if (!enabled_ || suspended_) return;
    if (open_ && side == side_) return;
    const int previous = side_;
    side_ = side;
    if (Kinds().empty()) {
        // Nothing for this edge (no adjustable screen, no speakers).
        side_ = previous;
        return;
    }
    open_ = true;
    outside_ticks_ = 0;
    brightness_ = right_.BrightnessValue();
    right_.RefreshBrightness();
    Reposition();
    reveal_.SetTarget(1.0f);
    Show();
    SetTimer(Hwnd(), kLeaveTimer, 120, nullptr);
    RequestFrame();
}

void EdgeSliders::Dismiss() {
    if (!open_) return;
    open_ = false;
    drag_ = -1;
    hover_ = -1;
    KillTimer(Hwnd(), kLeaveTimer);
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

void EdgeSliders::OnTimer(UINT_PTR id) {
    if (id != kLeaveTimer || !open_) return;
    if (drag_ >= 0 && (GetKeyState(VK_LBUTTON) & 0x8000)) return;
    POINT pt;
    GetCursorPos(&pt);
    RECT r;
    GetWindowRect(Hwnd(), &r);
    InflateRect(&r, 12, 24);
    // Leaves a moment after the pointer does (crossing the shadow margin doesn't count).
    outside_ticks_ = PtInRect(&r, pt) ? 0 : outside_ticks_ + 1;
    if (outside_ticks_ >= 3) Dismiss();
}

bool EdgeSliders::OnMessage(UINT msg, WPARAM, LPARAM, LRESULT&) {
    if (msg == WM_DISPLAYCHANGE || msg == WM_SETTINGCHANGE) {
        PlaceStrips();
        if (open_) Reposition();
    }
    return false;
}

bool EdgeSliders::OnTick(float dt) {
    const bool active = reveal_.Step(dt);
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return active;
}

float EdgeSliders::ValueOf(Kind kind) const {
    switch (kind) {
        case kVolume: return audio_.volume;  // muted shows its level in grey
        case kMic: return audio_.mic_volume;
        default: return brightness_;
    }
}

void EdgeSliders::Apply(Kind kind, float value) {
    value = std::clamp(value, 0.0f, 1.0f);
    switch (kind) {
        case kVolume:
            services_.audio.SetVolume(value);
            audio_.volume = value;
            if (audio_.muted && value > 0.0f) {
                services_.audio.ToggleMute();
                audio_.muted = false;
            }
            break;
        case kMic:
            services_.audio.SetMicVolume(value);
            audio_.mic_volume = value;
            if (audio_.mic_muted && value > 0.0f) {
                services_.audio.ToggleMicMute();
                audio_.mic_muted = false;
            }
            break;
        case kBrightness:
            right_.SetBrightness(value);
            brightness_ = value;
            break;
    }
    RequestFrame();
}

int EdgeSliders::RowAt(float x, float y) const {
    for (size_t i = 0; i < rows_.size(); ++i) {
        const D2D1_RECT_F t = rows_[i].track;
        if (x >= t.left - 6.0f && x <= t.right + 6.0f && y >= t.top - 4.0f && y <= t.bottom + 4.0f) return static_cast<int>(i);
    }
    return -1;
}

void EdgeSliders::OnPointerMove(float x, float y) {
    outside_ticks_ = 0;
    if (drag_ >= 0 && static_cast<size_t>(drag_) < rows_.size()) {
        if (!drag_moved_ && std::fabs(y - press_y_) < 4.0f) return;
        drag_moved_ = true;
        const D2D1_RECT_F t = rows_[static_cast<size_t>(drag_)].track;
        drag_value_ = std::clamp((t.bottom - y) / (t.bottom - t.top), 0.0f, 1.0f);
        Apply(rows_[static_cast<size_t>(drag_)].kind, drag_value_);
        return;
    }
    const int hover = RowAt(x, y);
    if (hover != hover_) {
        hover_ = hover;
        RequestFrame();
    }
}

void EdgeSliders::OnPointerDown(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    const int row = RowAt(x, y);
    if (row < 0) return;
    const D2D1_RECT_F t = rows_[static_cast<size_t>(row)].track;
    drag_ = row;
    press_y_ = y;
    // The icon square at the bottom mutes on a plain click; anywhere else sets the value at once.
    press_on_icon_ = rows_[static_cast<size_t>(row)].kind != kBrightness && y >= t.bottom - (t.right - t.left);
    drag_moved_ = !press_on_icon_;
    if (!press_on_icon_) {
        drag_value_ = std::clamp((t.bottom - y) / (t.bottom - t.top), 0.0f, 1.0f);
        Apply(rows_[static_cast<size_t>(row)].kind, drag_value_);
    }
}

void EdgeSliders::OnPointerUp(PointerButton button, float, float) {
    if (button != PointerButton::Left || drag_ < 0) return;
    const int row = drag_;
    drag_ = -1;
    if (press_on_icon_ && !drag_moved_ && static_cast<size_t>(row) < rows_.size()) {
        if (rows_[static_cast<size_t>(row)].kind == kVolume) {
            services_.audio.ToggleMute();
            audio_.muted = !audio_.muted;
        } else if (rows_[static_cast<size_t>(row)].kind == kMic) {
            services_.audio.ToggleMicMute();
            audio_.mic_muted = !audio_.mic_muted;
        }
    }
    RequestFrame();
}

void EdgeSliders::OnWheel(float delta, float x, float y) {
    int row = RowAt(x, y);
    if (row < 0 && rows_.size() == 1) row = 0;
    if (row < 0) return;
    const Kind kind = rows_[static_cast<size_t>(row)].kind;
    Apply(kind, ValueOf(kind) + delta * 0.05f);
}

void EdgeSliders::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    rows_.clear();
    const std::vector<Kind> kinds = Kinds();
    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const float panel_w = kSliderW + kPad * 2;
    const float slide = (panel_w + kEdgeGap + kMargin) * (1.0f - v);
    const float left = side_ ? w - kMargin - kEdgeGap - panel_w + slide : kMargin + kEdgeGap - slide;
    const D2D1_RECT_F panel = D2D1::RectF(left, kMargin, left + panel_w, h - kMargin);
    const float radius = panel_w * 0.5f;

    p.PushOpacity(std::min(1.0f, v * 1.6f));
    if (macos_mode_) {
        p.GlassPanel(panel, radius, colors_.layer0, dark_, 0.88f, true);
    } else {
        p.Shadow(panel, radius, ColorRgba{0, 0, 0, 0.4f});
        p.FillRoundRect(panel, radius, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(panel, radius, colors_.layer0_border, 1.0f);
    }

    float y = panel.top + kPad;
    for (size_t i = 0; i < kinds.size(); ++i) {
        const Kind kind = kinds[i];
        const D2D1_RECT_F t = D2D1::RectF(panel.left + kPad, y, panel.right - kPad, y + kSliderH);
        rows_.push_back({kind, t});
        const bool muted = (kind == kVolume && audio_.muted) || (kind == kMic && audio_.mic_muted);
        const float value = drag_ == static_cast<int>(i) && drag_moved_ ? drag_value_ : ValueOf(kind);
        const float tw = t.right - t.left;
        const float fill_h = std::max(tw, tw + (kSliderH - tw) * std::clamp(value, 0.0f, 1.0f));
        const wchar_t* icon = kind == kBrightness ? L"light_mode"
                              : kind == kMic      ? (muted ? L"mic_off" : L"mic")
                              : muted             ? L"volume_off"
                              : value < 0.01f     ? L"volume_mute"
                              : value < 0.5f      ? L"volume_down"
                                                  : L"volume_up";
        const std::wstring pct = std::to_wstring(std::lround(std::clamp(value, 0.0f, 1.0f) * 100.0f));
        const bool covered = fill_h > kSliderH - 26.0f;
        if (macos_mode_) {
            const ColorRgba track_bg = dark_ ? ColorRgba{1.0f, 1.0f, 1.0f, hover_ == static_cast<int>(i) ? 0.18f : 0.13f}
                                             : ColorRgba{0.0f, 0.0f, 0.0f, hover_ == static_cast<int>(i) ? 0.14f : 0.09f};
            p.FillRoundRect(t, tw * 0.5f, track_bg);
            p.FillRoundRect(D2D1::RectF(t.left, t.bottom - fill_h, t.right, t.bottom), tw * 0.5f,
                            muted ? colors_.subtext.WithAlpha(0.7f) : ColorRgba{0.97f, 0.98f, 1.0f, 0.94f});
            p.Icon(icon, MidX(t), t.bottom - tw * 0.5f, 22.0f, ColorRgba{0.12f, 0.14f, 0.18f, 0.90f}, 1.0f);
            p.Text(pct, D2D1::RectF(t.left, t.top + 6.0f, t.right, t.top + 24.0f),
                   covered ? ColorRgba{0.12f, 0.14f, 0.18f, 0.90f} : colors_.on_layer0,
                   Font(iis::font_size::kSmaller, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        } else {
            // Caelestia's FilledSlider: the fill rises from the bottom, the icon rides inside it.
            p.FillRoundRect(t, tw * 0.5f, hover_ == static_cast<int>(i) ? colors_.secondary_container_hover : colors_.secondary_container);
            p.FillRoundRect(D2D1::RectF(t.left, t.bottom - fill_h, t.right, t.bottom), tw * 0.5f, muted ? colors_.subtext : colors_.primary);
            p.Icon(icon, MidX(t), t.bottom - tw * 0.5f, 22.0f, muted ? colors_.layer0 : colors_.on_primary, 1.0f);
            p.Text(pct, D2D1::RectF(t.left, t.top + 6.0f, t.right, t.top + 24.0f), covered ? colors_.on_primary : colors_.on_secondary_container,
                   Font(iis::font_size::kSmaller, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        y += kSliderH + kGap;
    }
    p.PopLayer();
}

} // namespace loom::shell
