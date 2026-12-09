#include "window_fx.h"

#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/sys/window_utils.h"

#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

WindowFX* g_fx_instance = nullptr;

constexpr int kMaxCaptureSide = 960;
constexpr int kGenieStrips = 44;
constexpr size_t kMaxConcurrentAnims = 6;

float Clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }
float Lerp(float a, float b, float t) { return a + (b - a) * t; }
float SmoothStep(float t) {
    t = Clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}
float EaseOutCubic(float t) {
    t = 1.0f - Clamp01(t);
    return 1.0f - t * t * t;
}
float EaseOutBack(float t, float overshoot = 1.35f) {
    t = Clamp01(t) - 1.0f;
    return 1.0f + (overshoot + 1.0f) * t * t * t + overshoot * t * t;
}
float EaseInOutCubic(float t) {
    t = Clamp01(t);
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) * 0.5f;
}

D2D1_RECT_F LerpRect(const D2D1_RECT_F& a, const D2D1_RECT_F& b, float t) {
    return D2D1::RectF(Lerp(a.left, b.left, t), Lerp(a.top, b.top, t), Lerp(a.right, b.right, t), Lerp(a.bottom, b.bottom, t));
}

D2D1_RECT_F ScaleRectAroundCenter(const D2D1_RECT_F& r, float sx, float sy, float dy = 0.0f) {
    const float cx = (r.left + r.right) * 0.5f;
    const float cy = (r.top + r.bottom) * 0.5f + dy;
    const float hw = (r.right - r.left) * 0.5f * sx;
    const float hh = (r.bottom - r.top) * 0.5f * sy;
    return D2D1::RectF(cx - hw, cy - hh, cx + hw, cy + hh);
}

RECT GetFrameRect(HWND hwnd) {
    RECT r{};
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))) && r.right > r.left && r.bottom > r.top) {
        return r;
    }
    GetWindowRect(hwnd, &r);
    return r;
}

bool IsValidRect(const RECT& r) {
    return (r.right - r.left) >= 60 && (r.bottom - r.top) >= 50;
}

bool IsPrimaryMonitorWindow(const RECT& r, const RECT& mon) {
    const LONG cx = (r.left + r.right) / 2;
    const LONG cy = (r.top + r.bottom) / 2;
    return cx >= mon.left - 80 && cx <= mon.right + 80 && cy >= mon.top - 80 && cy <= mon.bottom + 80;
}

} // namespace

WindowFX::~WindowFX() {
    RemoveHooks();
    RestoreSystemMinAnimate();
    if (g_fx_instance == this) g_fx_instance = nullptr;
}

bool WindowFX::Init(const iis::Colors& colors) {
    colors_ = colors;
    g_fx_instance = this;
    HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    monitor_ = mi.rcMonitor;

    UINT dpi = loom::m3e::LoomDpiForMonitor(mon);
    WindowOptions opts;
    opts.click_through = true;
    opts.topmost = true;
    opts.no_activate = true;
    // One pixel short of the monitor (just like Snowfall): a topmost window at exact monitor
    // size triggers Windows' ABN_FULLSCREENAPP, hiding the bar/dock and releasing shortcuts.
    if (!Create(L"LoomDesktop WindowFX", monitor_.left, monitor_.top,
                monitor_.right - monitor_.left, std::max(1L, monitor_.bottom - monitor_.top - 1), dpi, opts)) {
        g_fx_instance = nullptr;
        return false;
    }

    ANIMATIONINFO ai{sizeof(ai), 0};
    if (SystemParametersInfoW(SPI_GETANIMATION, sizeof(ai), &ai, 0)) {
        orig_min_animate_ = ai.iMinAnimate;
        min_anim_saved_ = true;
    }
    SeedExistingWindows();
    InstallHooks();
    ApplySystemMinAnimate();
    return true;
}

void WindowFX::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void WindowFX::SetMacOsMode(bool on, bool dark) {
    macos_mode_ = on;
    dark_ = dark;
    if (IsVisible()) RequestFrame();
}

void WindowFX::SetStyle(const std::string& id) {
    if (id == "none") style_ = Style::None;
    else if (id == "m3e") style_ = Style::M3E;
    else if (id == "hypr") style_ = Style::Hypr;
    else if (id == "fade") style_ = Style::Fade;
    else style_ = Style::Genie;
    if (style_ == Style::None && !anims_.empty()) {
        anims_.clear();
        Hide();
        ReleaseGpuSurface();
    }
    ApplySystemMinAnimate();
}

void WindowFX::SetSuspended(bool suspended) {
    if (suspended_ == suspended) return;
    suspended_ = suspended;
    if (suspended_ && !anims_.empty()) {
        anims_.clear();
        Hide();
        ReleaseGpuSurface();
    }
    ApplySystemMinAnimate();
}

void WindowFX::ApplySystemMinAnimate() {
    if (!min_anim_saved_) return;
    const bool want_disable = (style_ != Style::None) && !suspended_;
    if (want_disable && !min_anim_disabled_) {
        ANIMATIONINFO ai{sizeof(ai), 0};
        if (SystemParametersInfoW(SPI_SETANIMATION, sizeof(ai), &ai, 0)) {
            min_anim_disabled_ = true;
        }
    } else if (!want_disable && min_anim_disabled_) {
        RestoreSystemMinAnimate();
    }
}

void WindowFX::RestoreSystemMinAnimate() {
    if (!min_anim_saved_ || !min_anim_disabled_) return;
    ANIMATIONINFO ai{sizeof(ai), orig_min_animate_};
    SystemParametersInfoW(SPI_SETANIMATION, sizeof(ai), &ai, 0);
    min_anim_disabled_ = false;
}

void WindowFX::RepositionOverlay() {
    HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    monitor_ = mi.rcMonitor;
    SetBounds(monitor_.left, monitor_.top, monitor_.right - monitor_.left, std::max(1L, monitor_.bottom - monitor_.top - 1));
}

void WindowFX::SeedExistingWindows() {
    tracked_.clear();
    EnumWindows(
        [](HWND hwnd, LPARAM lp) -> BOOL {
            auto* self = reinterpret_cast<WindowFX*>(lp);
            if (!sys::IsAppWindow(hwnd)) return TRUE;
            TrackedWin tw;
            tw.minimized = IsIconic(hwnd) != FALSE;
            tw.zoomed = IsZoomed(hwnd) != FALSE;
            if (!tw.minimized) tw.rect = GetFrameRect(hwnd);
            self->tracked_[hwnd] = tw;
            return TRUE;
        },
        reinterpret_cast<LPARAM>(this));
}

void WindowFX::NoteForeground(HWND hwnd) {
    if (!hwnd || !sys::IsAppWindow(hwnd)) return;
    if (tracked_.find(hwnd) == tracked_.end()) {
        TrackedWin tw;
        tw.minimized = IsIconic(hwnd) != FALSE;
        tw.zoomed = IsZoomed(hwnd) != FALSE;
        if (!tw.minimized) tw.rect = GetFrameRect(hwnd);
        tracked_[hwnd] = tw;
    }
}

void WindowFX::InstallHooks() {
    if (hooks_installed_) return;
    const DWORD flags = WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS;
    auto add = [&](DWORD ev_min, DWORD ev_max) {
        if (HWINEVENTHOOK h = SetWinEventHook(ev_min, ev_max, nullptr, &WindowFX::WinEventProc, 0, 0, flags)) {
            hooks_.push_back(h);
        }
    };
    add(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND);
    add(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW);
    add(EVENT_OBJECT_DESTROY, EVENT_OBJECT_DESTROY);
    add(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE);
    hooks_installed_ = !hooks_.empty();
}

void WindowFX::RemoveHooks() {
    for (HWINEVENTHOOK h : hooks_) UnhookWinEvent(h);
    hooks_.clear();
    hooks_installed_ = false;
}

void CALLBACK WindowFX::WinEventProc(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG id_object, LONG id_child, DWORD, DWORD) {
    if (!g_fx_instance || !hwnd) return;
    if (id_object != OBJID_WINDOW || id_child != CHILDID_SELF) return;
    g_fx_instance->HandleWinEvent(event, hwnd);
}

bool WindowFX::CaptureWindow(HWND hwnd, const RECT& rect_px, CapturedImage& out) const {
    const int src_w = rect_px.right - rect_px.left;
    const int src_h = rect_px.bottom - rect_px.top;
    if (src_w < 32 || src_h < 32) return false;

    const float down = std::min(1.0f, static_cast<float>(kMaxCaptureSide) / static_cast<float>(std::max(src_w, src_h)));
    const int cap_w = std::max(16, static_cast<int>(std::lround(src_w * down)));
    const int cap_h = std::max(16, static_cast<int>(std::lround(src_h * down)));

    // Render full window into a compatible DIB at native size, then stretch-blit down if oversized.
    HDC screen_dc = GetDC(nullptr);
    if (!screen_dc) return false;

    HDC full_dc = CreateCompatibleDC(screen_dc);
    HBITMAP full_bmp = CreateCompatibleBitmap(screen_dc, src_w, src_h);
    HGDIOBJ old_full = full_bmp ? SelectObject(full_dc, full_bmp) : nullptr;
    bool captured = false;
    if (full_dc && full_bmp) {
        captured = PrintWindow(hwnd, full_dc, PW_RENDERFULLCONTENT) != FALSE;
        if (!captured) captured = PrintWindow(hwnd, full_dc, 0) != FALSE;
    }

    bool ok = false;
    if (captured) {
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = cap_w;
        bmi.bmiHeader.biHeight = -cap_h;  // top-down BGRA
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        HDC dst_dc = CreateCompatibleDC(screen_dc);
        HBITMAP dst_bmp = CreateDIBSection(screen_dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (dst_dc && dst_bmp && bits) {
            HGDIOBJ old_dst = SelectObject(dst_dc, dst_bmp);
            SetStretchBltMode(dst_dc, HALFTONE);
            StretchBlt(dst_dc, 0, 0, cap_w, cap_h, full_dc, 0, 0, src_w, src_h, SRCCOPY);
            SelectObject(dst_dc, old_dst);

            const size_t total = static_cast<size_t>(cap_w) * static_cast<size_t>(cap_h) * 4;
            out.width = cap_w;
            out.height = cap_h;
            out.pixels.resize(total);
            std::memcpy(out.pixels.data(), bits, total);
            // Force opaque alpha (PrintWindow leaves alpha channel zero on Win32 windows).
            bool any_nonblack = false;
            for (size_t i = 0; i < total; i += 4) {
                if (!any_nonblack && (out.pixels[i] | out.pixels[i + 1] | out.pixels[i + 2]) != 0) any_nonblack = true;
                out.pixels[i + 3] = 255;
            }
            ok = any_nonblack;
        }
        if (dst_bmp) DeleteObject(dst_bmp);
        if (dst_dc) DeleteDC(dst_dc);
    }

    if (old_full) SelectObject(full_dc, old_full);
    if (full_bmp) DeleteObject(full_bmp);
    if (full_dc) DeleteDC(full_dc);
    ReleaseDC(nullptr, screen_dc);
    return ok;
}

D2D1_RECT_F WindowFX::ScreenToOverlayDip(const RECT& px) const {
    const float s = DpiScale();
    return D2D1::RectF(
        static_cast<float>(px.left - monitor_.left) / s,
        static_cast<float>(px.top - monitor_.top) / s,
        static_cast<float>(px.right - monitor_.left) / s,
        static_cast<float>(px.bottom - monitor_.top) / s);
}

void WindowFX::StartAnim(HWND hwnd, AnimKind kind, const RECT& from_px, const RECT& to_px, const RECT& capture_px) {
    if (style_ == Style::None || suspended_) return;
    if (!IsPrimaryMonitorWindow(capture_px, monitor_)) return;

    // Replace any existing animation for this window so rapid minimize/restore never stacks.
    anims_.erase(std::remove_if(anims_.begin(), anims_.end(), [hwnd](const Anim& a) { return a.hwnd == hwnd; }), anims_.end());
    if (anims_.size() >= kMaxConcurrentAnims) anims_.erase(anims_.begin());

    Anim a;
    a.hwnd = hwnd;
    a.kind = kind;
    a.style = style_;
    a.from = ScreenToOverlayDip(from_px);
    a.to = ScreenToOverlayDip(to_px);
    a.elapsed = 0.0f;
    switch (kind) {
        case AnimKind::Minimize:
            a.duration = (style_ == Style::Genie) ? 0.42f : (style_ == Style::Fade ? 0.22f : 0.32f);
            break;
        case AnimKind::Unminimize:
            a.duration = (style_ == Style::Genie) ? 0.40f : (style_ == Style::Fade ? 0.22f : 0.30f);
            break;
        case AnimKind::Maximize:
        case AnimKind::Restore:
            a.duration = (style_ == Style::Fade) ? 0.22f : 0.30f;
            break;
        case AnimKind::Open:
            a.duration = (style_ == Style::Fade) ? 0.22f : 0.28f;
            break;
    }

    CaptureWindow(hwnd, capture_px, a.image);
    anims_.push_back(std::move(a));

    if (!IsVisible()) {
        RepositionOverlay();
        Show();
    }
    SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    RequestFrame();
}

void WindowFX::HandleWinEvent(DWORD event, HWND hwnd) {
    if (event == EVENT_OBJECT_DESTROY) {
        tracked_.erase(hwnd);
        return;
    }

    if (style_ == Style::None || suspended_) return;

    if (event == EVENT_OBJECT_SHOW) {
        if (!sys::IsAppWindow(hwnd) || IsIconic(hwnd)) return;
        const bool already = tracked_.find(hwnd) != tracked_.end();
        const RECT r = GetFrameRect(hwnd);
        if (!IsValidRect(r)) return;
        TrackedWin& tw = tracked_[hwnd];
        tw.rect = r;
        tw.zoomed = IsZoomed(hwnd) != FALSE;
        tw.minimized = false;
        const ULONGLONG now = GetTickCount64();
        if (!already && now - tw.last_anim_at > 250) {
            tw.last_anim_at = now;
            StartAnim(hwnd, AnimKind::Open, r, r, r);
        }
        return;
    }

    if (event == EVENT_SYSTEM_MINIMIZESTART) {
        auto it = tracked_.find(hwnd);
        if (it == tracked_.end() && !sys::IsAppWindow(hwnd)) return;
        RECT src = GetFrameRect(hwnd);
        if ((!IsValidRect(src) || src.left < -10000) && it != tracked_.end()) src = it->second.rect;
        if (!IsValidRect(src)) return;
        RECT dst = dock_icon_rect ? dock_icon_rect(hwnd)
                                  : RECT{(monitor_.left + monitor_.right) / 2 - 24, monitor_.bottom - 52,
                                         (monitor_.left + monitor_.right) / 2 + 24, monitor_.bottom - 6};
        TrackedWin& tw = tracked_[hwnd];
        tw.rect = src;
        tw.minimized = true;
        tw.last_anim_at = GetTickCount64();
        StartAnim(hwnd, AnimKind::Minimize, src, dst, src);
        return;
    }

    if (event == EVENT_SYSTEM_MINIMIZEEND) {
        if (!sys::IsAppWindow(hwnd)) return;
        const RECT dst = GetFrameRect(hwnd);
        if (!IsValidRect(dst)) return;
        RECT src = dock_icon_rect ? dock_icon_rect(hwnd)
                                  : RECT{(monitor_.left + monitor_.right) / 2 - 24, monitor_.bottom - 52,
                                         (monitor_.left + monitor_.right) / 2 + 24, monitor_.bottom - 6};
        TrackedWin& tw = tracked_[hwnd];
        tw.rect = dst;
        tw.zoomed = IsZoomed(hwnd) != FALSE;
        tw.minimized = false;
        tw.last_anim_at = GetTickCount64();
        StartAnim(hwnd, AnimKind::Unminimize, src, dst, dst);
        return;
    }

    if (event == EVENT_OBJECT_LOCATIONCHANGE) {
        auto it = tracked_.find(hwnd);
        if (it == tracked_.end()) {
            if (!sys::IsAppWindow(hwnd) || IsIconic(hwnd)) return;
            TrackedWin tw;
            tw.rect = GetFrameRect(hwnd);
            tw.zoomed = IsZoomed(hwnd) != FALSE;
            tw.minimized = false;
            if (IsValidRect(tw.rect)) tracked_[hwnd] = tw;
            return;
        }
        if (IsIconic(hwnd)) {
            it->second.minimized = true;
            return;
        }
        const RECT cur = GetFrameRect(hwnd);
        if (!IsValidRect(cur)) return;
        const bool zoomed = IsZoomed(hwnd) != FALSE;
        const bool was_zoomed = it->second.zoomed;
        const RECT prev = it->second.rect;
        const bool was_min = it->second.minimized;
        it->second.rect = cur;
        it->second.zoomed = zoomed;
        it->second.minimized = false;

        const ULONGLONG now = GetTickCount64();
        if (!was_min && was_zoomed != zoomed && IsValidRect(prev) && now - it->second.last_anim_at > 180) {
            it->second.last_anim_at = now;
            StartAnim(hwnd, zoomed ? AnimKind::Maximize : AnimKind::Restore, prev, cur, cur);
        }
    }
}

bool WindowFX::OnTick(float dt) {
    if (anims_.empty()) {
        if (IsVisible()) {
            Hide();
            ReleaseGpuSurface();
        }
        return false;
    }
    for (Anim& a : anims_) a.elapsed += std::min(dt, 0.05f);
    anims_.erase(std::remove_if(anims_.begin(), anims_.end(), [](const Anim& a) { return a.elapsed >= a.duration; }), anims_.end());
    if (anims_.empty()) {
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return true;
}

bool WindowFX::OnMessage(UINT msg, WPARAM, LPARAM, LRESULT& result) {
    if (msg == WM_DISPLAYCHANGE || msg == WM_DPICHANGED) {
        RepositionOverlay();
        result = 0;
        return true;
    }
    return false;
}

ID2D1Bitmap1* WindowFX::EnsureBitmap(ID2D1DeviceContext5* ctx, Anim& a) {
    if (a.image.pixels.empty() || a.image.width <= 0 || a.image.height <= 0) return nullptr;
    const uint64_t gen = GpuContext::Get().Generation();
    if (!a.bitmap || a.generation != gen) {
        a.bitmap.Reset();
        a.generation = gen;
        const auto props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(a.image.width), static_cast<UINT32>(a.image.height)),
                          a.image.pixels.data(), static_cast<UINT32>(a.image.width) * 4, props, &a.bitmap);
    }
    return a.bitmap.Get();
}

void WindowFX::DrawCardRect(Painter& p, ID2D1Bitmap1* bmp, D2D1_RECT_F r, float radius, float alpha, float glow) {
    if (r.right - r.left < 2.0f || r.bottom - r.top < 2.0f || alpha <= 0.01f) return;
    const ColorRgba accent = macos_mode_ ? (dark_ ? ColorRgba{0.04f, 0.52f, 1.0f, 1.0f} : ColorRgba{0.0f, 0.48f, 1.0f, 1.0f})
                                         : colors_.primary;
    p.PushOpacity(Clamp01(alpha));
    if (bmp) {
        p.PushRoundMask(r, radius);
        p.DrawBitmap(bmp, r, 1.0f);
        p.PopLayer();
    } else {
        // Fallback for DRM / protected windows that block PrintWindow: frosted tonal glass card.
        p.FillRoundRect(r, radius, colors_.layer1.WithAlpha(0.76f));
    }
    if (glow > 0.01f) {
        p.StrokeRoundRect(Inset(r, 1.0f, 1.0f), radius, accent.WithAlpha(Clamp01(glow * 0.85f)), 2.4f);
        p.StrokeRoundRect(Inset(r, 2.5f, 2.5f), std::max(0.0f, radius - 1.5f),
                          ColorRgba{1.0f, 1.0f, 1.0f, Clamp01(glow * (dark_ ? 0.32f : 0.55f))}, 1.0f);
    }
    p.PopLayer();
}

void WindowFX::DrawGenie(Painter& p, Anim& a, ID2D1Bitmap1* bmp, float t, bool reverse) {
    // Magic Lamp (macOS Genie): 44 horizontal strips curving smoothly along a cubic S-funnel into/out of the Dock icon.
    const float progress = reverse ? (1.0f - Clamp01(t)) : Clamp01(t);
    const D2D1_RECT_F src = reverse ? a.to : a.from;
    const D2D1_RECT_F dst = reverse ? a.from : a.to;

    const float pinch = SmoothStep(Clamp01(progress / 0.52f));
    const float slide = SmoothStep(Clamp01((progress - 0.14f) / 0.86f));
    const float top_y = Lerp(src.top, dst.top, std::pow(slide, 1.38f));
    const float bot_y = Lerp(src.bottom, dst.bottom, std::pow(slide, 0.68f));
    const float alpha = reverse ? (t < 0.78f ? SmoothStep(t / 0.18f) : 1.0f - SmoothStep((t - 0.78f) / 0.22f))
                                : (1.0f - 0.82f * std::pow(slide, 2.2f));
    if (alpha <= 0.01f || bot_y - top_y < 2.0f) return;

    const ColorRgba accent = macos_mode_ ? ColorRgba{0.04f, 0.52f, 1.0f, 1.0f} : colors_.primary;
    // Subtle luminous pulse around the Dock icon while the window enters/exits it.
    const float icon_cx = (dst.left + dst.right) * 0.5f;
    const float icon_cy = (dst.top + dst.bottom) * 0.5f;
    const float pulse = std::sin(progress * 3.14159f);
    if (pulse > 0.05f) {
        p.FillCircle(icon_cx, icon_cy, 22.0f + 12.0f * pulse, accent.WithAlpha(0.22f * pulse));
    }

    if (!bmp) {
        const D2D1_RECT_F cur = LerpRect(src, dst, slide);
        DrawCardRect(p, nullptr, cur, 14.0f, alpha, 0.55f * (1.0f - slide));
        return;
    }

    const float bw = static_cast<float>(a.image.width);
    const float bh = static_cast<float>(a.image.height);
    const float span_y = std::max(1.0f, dst.bottom - src.top);
    ID2D1DeviceContext5* ctx = p.Ctx();

    for (int i = 0; i < kGenieStrips; ++i) {
        const float v0 = static_cast<float>(i) / static_cast<float>(kGenieStrips);
        const float v1 = static_cast<float>(i + 1) / static_cast<float>(kGenieStrips);
        const float y0 = Lerp(top_y, bot_y, v0);
        const float y1 = Lerp(top_y, bot_y, v1) + 0.65f;  // +0.65 DIP overlap prevents hairline seams
        const float ym = (y0 + y1) * 0.5f;
        const float u = Clamp01((ym - src.top) / span_y);
        const float s_curve = u * u * (3.0f - 2.0f * u);
        const float w = Clamp01(pinch * s_curve + slide * 0.28f);
        const float x0 = Lerp(src.left, dst.left, w);
        const float x1 = Lerp(src.right, dst.right, w);
        if (x1 - x0 < 1.0f || y1 - y0 < 0.5f) continue;

        const D2D1_RECT_F s_rect = D2D1::RectF(0.0f, v0 * bh, bw, v1 * bh);
        const D2D1_RECT_F d_rect = D2D1::RectF(x0, y0, x1, y1);
        ctx->DrawBitmap(bmp, d_rect, Clamp01(alpha), D2D1_INTERPOLATION_MODE_LINEAR, s_rect);
    }
}

void WindowFX::OnRender(ID2D1DeviceContext5* ctx, float, float) {
    if (anims_.empty()) return;
    Painter p(ctx);

    for (Anim& a : anims_) {
        const float t = Clamp01(a.elapsed / std::max(0.05f, a.duration));
        ID2D1Bitmap1* bmp = EnsureBitmap(ctx, a);

        if (a.kind == AnimKind::Minimize) {
            if (a.style == Style::Genie) {
                DrawGenie(p, a, bmp, t, false);
            } else if (a.style == Style::M3E) {
                const float e = EaseInOutCubic(t);
                const D2D1_RECT_F cur = LerpRect(a.from, a.to, e);
                DrawCardRect(p, bmp, cur, Lerp(12.0f, 24.0f, e), 1.0f - std::pow(t, 1.8f), 0.7f * std::sin(t * 3.14159f));
            } else if (a.style == Style::Hypr) {
                const float e = EaseOutCubic(t);
                const D2D1_RECT_F cur = ScaleRectAroundCenter(a.from, Lerp(1.0f, 0.72f, e), Lerp(1.0f, 0.72f, e), e * 96.0f);
                DrawCardRect(p, bmp, cur, 14.0f, 1.0f - e, 0.9f * (1.0f - e));
            } else {
                const float e = EaseOutCubic(t);
                const D2D1_RECT_F cur = ScaleRectAroundCenter(a.from, Lerp(1.0f, 0.92f, e), Lerp(1.0f, 0.92f, e), e * 28.0f);
                DrawCardRect(p, bmp, cur, 12.0f, 1.0f - e, 0.0f);
            }
        } else if (a.kind == AnimKind::Unminimize) {
            if (a.style == Style::Genie) {
                DrawGenie(p, a, bmp, t, true);
            } else if (a.style == Style::M3E) {
                const float e = EaseOutBack(t, 0.55f);
                const D2D1_RECT_F cur = LerpRect(a.from, a.to, Clamp01(e));
                const float fade = t < 0.72f ? SmoothStep(t / 0.18f) : 1.0f - SmoothStep((t - 0.72f) / 0.28f);
                DrawCardRect(p, bmp, cur, Lerp(24.0f, 10.0f, Clamp01(t)), fade * 0.92f, 0.75f * (1.0f - t));
            } else if (a.style == Style::Hypr) {
                const float e = EaseOutCubic(t);
                const D2D1_RECT_F cur = ScaleRectAroundCenter(a.to, Lerp(0.76f, 1.0f, e), Lerp(0.76f, 1.0f, e), (1.0f - e) * 76.0f);
                const float fade = 1.0f - SmoothStep(Clamp01((t - 0.55f) / 0.45f));
                DrawCardRect(p, bmp, cur, 14.0f, fade * 0.88f, 0.95f * (1.0f - t));
            } else {
                const float e = EaseOutCubic(t);
                const D2D1_RECT_F cur = ScaleRectAroundCenter(a.to, Lerp(0.93f, 1.0f, e), Lerp(0.93f, 1.0f, e), (1.0f - e) * 20.0f);
                DrawCardRect(p, bmp, cur, 12.0f, (1.0f - e) * 0.72f, 0.25f * (1.0f - e));
            }
        } else if (a.kind == AnimKind::Maximize || a.kind == AnimKind::Restore) {
            // Smooth elastic morph from previous rect -> new maximized/restored rect + luminous perimeter bloom.
            const float e = (a.style == Style::M3E || a.style == Style::Genie) ? EaseOutBack(t, 0.32f) : EaseOutCubic(t);
            const D2D1_RECT_F cur = LerpRect(a.from, a.to, e);
            const float alpha = (1.0f - SmoothStep(Clamp01((t - 0.35f) / 0.65f))) * (a.style == Style::Fade ? 0.55f : 0.78f);
            const float glow = (1.0f - t) * (a.style == Style::Fade ? 0.35f : 1.0f);
            const float rad = (a.kind == AnimKind::Maximize) ? Lerp(14.0f, 4.0f, Clamp01(t)) : Lerp(4.0f, 14.0f, Clamp01(t));
            DrawCardRect(p, bmp, cur, rad, alpha, glow);
        } else {
            // AnimKind::Open — elastic pop-in / slide-up with luminous settling ring.
            const float e = (a.style == Style::M3E) ? EaseOutBack(t, 0.9f)
                          : (a.style == Style::Genie) ? EaseOutBack(t, 0.55f)
                                                      : EaseOutCubic(t);
            const float start_scale = (a.style == Style::Hypr) ? 0.80f : (a.style == Style::Fade ? 0.94f : 0.88f);
            const float dy = (a.style == Style::Hypr) ? (1.0f - Clamp01(e)) * 42.0f
                           : (a.style == Style::Genie) ? (1.0f - Clamp01(e)) * 18.0f
                                                       : (1.0f - Clamp01(e)) * 12.0f;
            const float sc = Lerp(start_scale, 1.0f, e);
            const D2D1_RECT_F cur = ScaleRectAroundCenter(a.to, sc, sc, dy);
            const float alpha = (1.0f - SmoothStep(Clamp01((t - 0.32f) / 0.68f))) * 0.82f;
            const float glow = (1.0f - t) * (a.style == Style::Fade ? 0.3f : 0.95f);
            DrawCardRect(p, bmp, cur, 14.0f, alpha, glow);
        }
    }
}

} // namespace loom::shell
