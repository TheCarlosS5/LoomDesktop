#include "tray_popup.h"
#include "shell_layout.h"

#include "loom/m3e/render/gpu.h"

#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

// ii: SysTrayItem 20x20, overflow GridLayout spacing 10 inside StyledPopup (margin 10, radius small).
constexpr float kIcon = 20.0f;
constexpr float kGap = 10.0f;
constexpr float kMargin = 10.0f;
constexpr float kElev = iis::sizes::kElevationMargin;
// ii: StyledToolTipContent padding 10/5, font smaller, radius verysmall.
constexpr float kTipPadH = 10.0f;
constexpr float kTipPadV = 5.0f;
constexpr float kTipLine = 16.0f;
constexpr float kTipGap = 4.0f;
constexpr float kTipMaxW = 420.0f;

FontSpec TipFont() { return FontSpec{fonts::kMain, iis::font_size::kSmaller, 400.0f, -1.0f}; }

UINT PrimaryDpi() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = 96, dpi_y = 96;
    dpi = loom::m3e::LoomDpiForMonitor(monitor);
    (void)dpi_y;
    return dpi;
}

RECT MonitorAt(int x, int y) {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{x, y}, MONITOR_DEFAULTTOPRIMARY), &mi);
    return mi.rcMonitor;
}

} // namespace

// --------------------------------------------------------------------------------------
// icons

ID2D1Bitmap1* TrayIconCache::Get(ID2D1DeviceContext5* ctx, const sys::TrayItem& item, bool mono) {
    if (!item.icon || item.icon->width <= 0) return nullptr;
    Slot& slot = slots_[item.key];
    const uint64_t gen = GpuContext::Get().Generation();
    if (!slot.bitmap || slot.pixels != item.icon || slot.mono != mono || slot.generation != gen) {
        slot.bitmap.Reset();
        slot.pixels = item.icon;
        slot.mono = mono;
        slot.generation = gen;
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        const D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT32>(item.icon->width), static_cast<UINT32>(item.icon->height));
        const auto& px = mono ? item.icon->mono : item.icon->color;
        ctx->CreateBitmap(size, px.data(), size.width * 4, props, &slot.bitmap);
    }
    return slot.bitmap.Get();
}

void TrayIconCache::Retain(const std::vector<sys::TrayItem>& items) {
    for (auto it = slots_.begin(); it != slots_.end();) {
        const bool alive = std::any_of(items.begin(), items.end(), [&](const sys::TrayItem& i) { return i.key == it->first; });
        it = alive ? std::next(it) : slots_.erase(it);
    }
}

void DrawTrayIcon(Painter& p, ID2D1Bitmap1* bitmap, D2D1_RECT_F r, bool mono, const iis::Colors& colors) {
    if (!bitmap) return;
    p.DrawBitmap(bitmap, r);
    // ii: ColorOverlay { color: transparentize(colOnLayer0, 0.9) } over the desaturated icon.
    if (mono) p.TintBitmap(bitmap, r, colors.on_layer0.WithAlpha(0.1f));
}

// --------------------------------------------------------------------------------------
// tooltip

bool TrayTooltip::Init(const iis::Colors& colors) {
    colors_ = colors;
    WindowOptions opts;
    opts.click_through = true;
    return Create(L"LoomDesktop Tray Tooltip", 0, 0, 1, 1, PrimaryDpi(), opts);
}

void TrayTooltip::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void TrayTooltip::SetMacOsMode(bool on, bool dark) {
    if (macos_mode_ == on && dark_ == dark) return;
    macos_mode_ = on;
    dark_ = dark;
    if (IsVisible()) RequestFrame();
}

void TrayTooltip::ShowText(const std::wstring& text, int anchor_x, int top) {
    lines_.clear();
    size_t start = 0;
    while (start <= text.size()) {
        const size_t nl = text.find(L'\n', start);
        std::wstring line = text.substr(start, nl == std::wstring::npos ? std::wstring::npos : nl - start);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        if (!line.empty()) lines_.push_back(std::move(line));
        if (nl == std::wstring::npos) break;
        start = nl + 1;
    }
    if (lines_.empty()) {
        Dismiss();
        return;
    }
    float text_w = 0.0f;
    for (const auto& line : lines_) text_w = std::max(text_w, Painter::TextWidth(line, TipFont()));
    text_w = std::min(std::ceil(text_w) + 1.0f, kTipMaxW);
    const float s = DpiScale();
    const int w = static_cast<int>(std::ceil((text_w + kTipPadH * 2) * s));
    const int h = static_cast<int>(std::ceil((kTipLine * static_cast<float>(lines_.size()) + kTipPadV * 2) * s));
    const RECT mon = MonitorAt(anchor_x, top);
    const int x = std::clamp(anchor_x - w / 2, static_cast<int>(mon.left + 4 * s), static_cast<int>(mon.right - w - 4 * s));
    // `top` is the edge of what it points at that faces the work area: the tip goes under a top
    // bar and over a bottom one.
    const int gap = static_cast<int>(std::lround(kTipGap * s));
    SetBounds(x, g_flipped ? top - gap - h : top + gap, w, h);
    if (!shown_) {
        shown_ = true;
        reveal_.SetTarget(1.0f);
        Show();
    }
    RequestFrame();
}

void TrayTooltip::Dismiss() {
    if (!shown_) return;
    shown_ = false;
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

bool TrayTooltip::OnTick(float dt) {
    const bool active = reveal_.Step(dt);
    if (!shown_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return active;
}

void TrayTooltip::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    p.PushOpacity(std::clamp(reveal_.value, 0.0f, 1.0f));
    p.FillRoundRect(D2D1::RectF(0, 0, w, h), iis::rounding::kVerySmall, colors_.tooltip);
    float y = kTipPadV;
    for (const auto& line : lines_) {
        p.Text(line, D2D1::RectF(kTipPadH, y, w - kTipPadH + 1.0f, y + kTipLine), colors_.on_tooltip, TipFont());
        y += kTipLine;
    }
    p.PopLayer();
}

// --------------------------------------------------------------------------------------
// overflow

bool TrayOverflow::Init(const iis::Colors& colors) {
    colors_ = colors;
    WindowOptions opts;
    opts.no_activate = false;  // closes when the user clicks elsewhere
    return Create(L"LoomDesktop Tray", 0, 0, 1, 1, PrimaryDpi(), opts);
}

void TrayOverflow::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void TrayOverflow::SetMacOsMode(bool on, bool dark) {
    if (macos_mode_ == on && dark_ == dark) return;
    macos_mode_ = on;
    dark_ = dark;
    if (IsVisible()) RequestFrame();
}

void TrayOverflow::SetMonochrome(bool mono) {
    mono_ = mono;
    if (IsVisible()) RequestFrame();
}

void TrayOverflow::Reposition() {
    const int n = std::max<int>(1, static_cast<int>(items_.size()));
    columns_ = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(n))));  // ii: ceil(sqrt(count))
    const int rows = (n + columns_ - 1) / columns_;
    const float pw = kMargin * 2 + columns_ * kIcon + (columns_ - 1) * kGap;
    const float ph = kMargin * 2 + rows * kIcon + (rows - 1) * kGap;
    const float s = DpiScale();
    const int w = static_cast<int>(std::ceil((pw + kElev * 2) * s));
    const int h = static_cast<int>(std::ceil((ph + kElev * 2) * s));
    const RECT mon = MonitorAt(anchor_x_, top_);
    const int x = std::clamp(anchor_x_ - w / 2, static_cast<int>(mon.left), static_cast<int>(mon.right - w));
    SetBounds(x, g_flipped ? top_ - h : top_, w, h);
}

void TrayOverflow::Open(std::vector<sys::TrayItem> items, int anchor_x, int top) {
    items_ = std::move(items);
    anchor_x_ = anchor_x;
    top_ = top;
    hover_ = pressed_ = -1;
    Reposition();
    open_ = true;
    reveal_.SetTarget(1.0f);
    ShowActivated();
    RequestFrame();
}

void TrayOverflow::SetItems(std::vector<sys::TrayItem> items) {
    if (items.size() == items_.size() &&
        std::equal(items.begin(), items.end(), items_.begin(), [](const sys::TrayItem& a, const sys::TrayItem& b) {
            return a.key == b.key && a.icon == b.icon && a.tip == b.tip;
        })) {
        return;
    }
    const bool resize = items.size() != items_.size();
    items_ = std::move(items);
    icons_.Retain(items_);
    hover_ = pressed_ = -1;
    if (items_.empty() && !dragging_) {
        Dismiss();
        return;
    }
    if (resize && open_) Reposition();
    if (IsVisible()) RequestFrame();
}

void TrayOverflow::SetDrag(const std::wstring& hidden_key, const sys::TrayItem* ghost, POINT screen) {
    hidden_key_ = hidden_key;
    ghost_ = ghost ? std::make_shared<sys::TrayItem>(*ghost) : nullptr;
    ghost_pt_ = screen;
    if (IsVisible()) RequestFrame();
}

int TrayOverflow::CellAt(POINT screen) const {
    RECT wr{};
    GetWindowRect(Hwnd(), &wr);
    const float s = DpiScale();
    const float x = static_cast<float>(screen.x - wr.left) / s - (kElev + kMargin);
    const float y = static_cast<float>(screen.y - wr.top) / s - (kElev + kMargin);
    const int n = static_cast<int>(items_.size());
    const int rows = std::max(1, (n + columns_ - 1) / columns_);
    const int row = std::clamp(static_cast<int>(std::floor((y + kGap * 0.5f) / (kIcon + kGap))), 0, rows - 1);
    const int col = std::clamp(static_cast<int>(std::floor((x + kGap * 0.5f) / (kIcon + kGap))), 0, columns_ - 1);
    return std::clamp(row * columns_ + col, 0, n);
}

void TrayOverflow::Dismiss() {
    if (!open_) return;
    open_ = false;
    hover_ = pressed_ = -1;
    if (on_hover) on_hover(std::wstring(), std::wstring(), 0, 0);
    reveal_.SetTarget(0.0f);
    RequestFrame();
    if (on_closed) on_closed();
}

bool TrayOverflow::OnTick(float dt) {
    const bool active = reveal_.Step(dt);
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        icons_.Clear();
        return false;
    }
    return active;
}

D2D1_RECT_F TrayOverflow::CellRect(int index) const {
    const int col = index % columns_, row = index / columns_;
    const float x = kElev + kMargin + col * (kIcon + kGap);
    const float y = kElev + kMargin + row * (kIcon + kGap);
    return D2D1::RectF(x, y, x + kIcon, y + kIcon);
}

int TrayOverflow::HitTest(float x, float y) const {
    for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
        if (Contains(Inset(CellRect(i), -kGap * 0.5f, -kGap * 0.5f), x, y)) return i;
    }
    return -1;
}

void TrayOverflow::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const D2D1_RECT_F panel = D2D1::RectF(kElev, kElev - 8.0f * (1.0f - v), w - kElev, h - kElev - 8.0f * (1.0f - v));
    p.PushOpacity(v);
    if (macos_mode_) {
        p.GlassPanel(panel, 14.0f, colors_.layer0, dark_, 0.86f, true);
    } else {
        p.Shadow(panel, iis::rounding::kSmall, ColorRgba{0, 0, 0, 0.4f});
        p.FillRoundRect(panel, iis::rounding::kSmall, SurfaceFill(colors_.layer2));
        p.StrokeRoundRect(Inset(panel, 0.5f, 0.5f), iis::rounding::kSmall, colors_.layer0_border, 1.0f);
    }
    const float dy = panel.top - kElev;
    for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
        D2D1_RECT_F r = CellRect(i);
        r.top += dy;
        r.bottom += dy;
        const auto& item = items_[static_cast<size_t>(i)];
        if (!hidden_key_.empty() && item.key == hidden_key_) continue;  // the dragged icon's place
        if (i == hover_ && hidden_key_.empty()) p.FillRoundRect(Inset(r, -4.0f, -4.0f), iis::rounding::kVerySmall, colors_.layer2_hover);
        DrawTrayIcon(p, icons_.Get(ctx, item, mono_), r, mono_, colors_);
    }
    if (ghost_) {
        RECT wr{};
        GetWindowRect(Hwnd(), &wr);
        const float s = DpiScale();
        const float gx = static_cast<float>(ghost_pt_.x - wr.left) / s, gy = static_cast<float>(ghost_pt_.y - wr.top) / s;
        if (Contains(panel, gx, gy)) {
            const D2D1_RECT_F g = D2D1::RectF(gx - kIcon * 0.5f, gy - kIcon * 0.5f, gx + kIcon * 0.5f, gy + kIcon * 0.5f);
            p.FillRoundRect(Inset(g, -4.0f, -4.0f), iis::rounding::kVerySmall, colors_.layer2_hover);
            DrawTrayIcon(p, icons_.Get(ctx, *ghost_, mono_), g, mono_, colors_);
        }
    }
    p.PopLayer();
}

void TrayOverflow::OnPointerMove(float x, float y) {
    if (drag_pending_ && !dragging_ && (GetKeyState(VK_LBUTTON) & 0x8000) && std::hypot(x - drag_x_, y - drag_y_) > 4.0f) {
        dragging_ = true;
        hover_ = -1;
        if (on_hover) on_hover(std::wstring(), std::wstring(), 0, 0);
        POINT pt{};
        GetCursorPos(&pt);
        if (on_drag) on_drag(drag_key_, pt, DragPhase::Start);
    }
    if (dragging_) {
        POINT pt{};
        GetCursorPos(&pt);
        if (!(GetKeyState(VK_LBUTTON) & 0x8000)) {
            dragging_ = drag_pending_ = false;
            if (on_drag) on_drag(drag_key_, pt, DragPhase::Cancel);
        } else if (on_drag) {
            on_drag(drag_key_, pt, DragPhase::Move);
        }
        return;
    }
    const int hit = HitTest(x, y);
    if (hit == hover_) return;
    hover_ = hit;
    RequestFrame();
    if (!on_hover) return;
    if (hit < 0) {
        on_hover(std::wstring(), std::wstring(), 0, 0);
        return;
    }
    RECT wr{};
    GetWindowRect(Hwnd(), &wr);
    const float s = DpiScale();
    const D2D1_RECT_F r = CellRect(hit);
    const auto& item = items_[static_cast<size_t>(hit)];
    on_hover(item.key, item.tip, wr.left + static_cast<int>(std::lround((r.left + r.right) * 0.5f * s)),
             g_flipped ? wr.top + static_cast<int>(std::lround(kElev * s)) : wr.bottom - static_cast<int>(std::lround(kElev * s)));
}

void TrayOverflow::OnPointerLeave() {
    if (dragging_ || hover_ < 0) return;
    hover_ = -1;
    if (on_hover) on_hover(std::wstring(), std::wstring(), 0, 0);
    RequestFrame();
}

void TrayOverflow::OnPointerDown(PointerButton button, float x, float y) {
    pressed_ = HitTest(x, y);
    drag_pending_ = button == PointerButton::Left && pressed_ >= 0;
    if (drag_pending_) {
        drag_x_ = x;
        drag_y_ = y;
        drag_key_ = items_[static_cast<size_t>(pressed_)].key;
    }
}

void TrayOverflow::OnPointerUp(PointerButton button, float x, float y) {
    drag_pending_ = false;
    if (dragging_) {
        dragging_ = false;
        pressed_ = -1;
        POINT pt{};
        GetCursorPos(&pt);
        if (on_drag) on_drag(drag_key_, pt, DragPhase::Drop);
        if (items_.empty()) Dismiss();
        return;
    }
    const int hit = HitTest(x, y);
    const int pressed = pressed_;
    pressed_ = -1;
    if (hit < 0 || hit != pressed || !on_click) return;
    const std::wstring key = items_[static_cast<size_t>(hit)].key;
    if (on_hover) on_hover(std::wstring(), std::wstring(), 0, 0);
    if (button == PointerButton::Left) {
        const ULONGLONG now = GetTickCount64();
        const bool dbl = key == last_click_key_ && now - last_click_at_ <= GetDoubleClickTime();
        last_click_key_ = dbl ? std::wstring() : key;
        last_click_at_ = now;
        on_click(key, dbl ? sys::TrayHost::Click::Double : sys::TrayHost::Click::Left);
    } else if (button == PointerButton::Right) {
        on_click(key, sys::TrayHost::Click::Right);
    }
}

bool TrayOverflow::OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    switch (msg) {
        case WM_CLOSE:
            Dismiss();
            result = 0;
            return true;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && open_ && !dragging_) Dismiss();
            return false;
        case WM_CAPTURECHANGED:
            // Another window took the mouse mid-drag: give up (a plain release ends in OnPointerUp).
            if (dragging_ && reinterpret_cast<HWND>(lp) != nullptr && reinterpret_cast<HWND>(lp) != Hwnd()) {
                dragging_ = drag_pending_ = false;
                POINT pt{};
                GetCursorPos(&pt);
                if (on_drag) on_drag(drag_key_, pt, DragPhase::Cancel);
            }
            return false;
        default:
            return false;
    }
}

} // namespace loom::shell
