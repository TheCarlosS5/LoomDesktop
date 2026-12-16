#include "notification_toasts.h"

#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/m3e/text/type_engine.h"
#include "loom/sys/window_utils.h"

#include <algorithm>
#include <cmath>
#include <cwctype>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr float kElev = 14.0f;
constexpr float kCardW = 388.0f;
constexpr float kGap = 10.0f;
constexpr float kEdgePad = 14.0f;
constexpr size_t kMaxToasts = 4;
constexpr float kTextW = kCardW - 66.0f - 20.0f;  // text column: after the icon, before the edge
constexpr float kTextTop = 27.0f;                 // title starts under the "App · Now" row

NotificationToasts* g_toasts_instance = nullptr;

std::wstring LowerW(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return s;
}

/// Identifies Windows 11's native toast banner window (`ShellExperienceHost.exe` CoreWindow
/// titled "New notification" / "Notificación nueva" / etc.) without ever matching Quick Settings,
/// Action Center, Calendar, Volume flyout or Start/Search hosts.
bool IsNativeToastWindow(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return false;
    wchar_t cls[64]{};
    if (!GetClassNameW(hwnd, cls, 64) || wcscmp(cls, L"Windows.UI.Core.CoreWindow") != 0) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid || pid == GetCurrentProcessId()) return false;
    const std::wstring exe = LowerW(sys::ImagePathOf(pid));
    if (!exe.ends_with(L"\\shellexperiencehost.exe") && !exe.ends_with(L"\\shellhost.exe")) return false;

    const std::wstring title = LowerW(sys::TitleOf(hwnd));
    if (title.empty()) return false;
    for (const wchar_t* deny : {L"host", L"centro", L"center", L"configuraci", L"quick", L"calend",
                                L"network", L"red", L"volum", L"bater", L"battery", L"inicio", L"start", L"jump"}) {
        if (title.find(deny) != std::wstring::npos) return false;
    }
    if (title.find(L"notific") != std::wstring::npos || title.find(L"benachrichtig") != std::wstring::npos ||
        title.find(L"уведомл") != std::wstring::npos || title.find(L"通知") != std::wstring::npos) {
        return true;
    }
    RECT r{};
    if (!GetWindowRect(hwnd, &r)) return false;
    const int rw = r.right - r.left;
    const int rh = r.bottom - r.top;
    HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(mon, &mi)) return false;
    const float sc = static_cast<float>(loom::m3e::LoomDpiForMonitor(mon)) / 96.0f;
    const float w_dip = static_cast<float>(rw) / std::max(1.0f, sc);
    const float h_dip = static_cast<float>(rh) / std::max(1.0f, sc);
    return w_dip >= 260.0f && w_dip <= 460.0f && h_dip <= 440.0f && r.right >= mi.rcMonitor.right - 32;
}

void CALLBACK OnNativeToastWinEvent(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG id_object, LONG, DWORD, DWORD) {
    if (id_object != OBJID_WINDOW || !g_toasts_instance) return;
    if (event != EVENT_OBJECT_SHOW && event != EVENT_OBJECT_LOCATIONCHANGE && event != EVENT_OBJECT_UNCLOAKED) return;
    g_toasts_instance->HandleNativeToastEvent(hwnd, event);
}

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
FontSpec TitleFont() { return Font(13.8f, 700.0f); }
FontSpec BodyFont() { return Font(12.2f); }
float CenterY(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }
float CenterX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }

} // namespace

NotificationToasts::~NotificationToasts() {
    if (native_hook_) {
        UnhookWinEvent(native_hook_);
        native_hook_ = nullptr;
    }
    RestoreNativeToasts();
    if (g_toasts_instance == this) g_toasts_instance = nullptr;
}

bool NotificationToasts::Init(const iis::Colors& colors, bool dark) {
    colors_ = colors;
    dark_ = dark;
    HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = loom::m3e::LoomDpiForMonitor(mon);
    WindowOptions opts;
    opts.no_activate = true;
    opts.topmost = true;
    if (!Create(L"LoomDesktop Notifications", 0, 0, 1, 1, dpi, opts)) return false;
    g_toasts_instance = this;
    native_hook_ = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_UNCLOAKED, nullptr, OnNativeToastWinEvent,
                                   0, 0, WINEVENT_OUTOFCONTEXT);
    Reposition();
    SyncNativeSuppression();
    return true;
}

void NotificationToasts::HandleNativeToastEvent(HWND hwnd, DWORD event) {
    if (!hwnd) return;
    const bool known = (hwnd == suppressed_native_);
    if (!known && !IsNativeToastWindow(hwnd)) return;
    suppressed_native_ = hwnd;
    if (enabled_ && !fullscreen_hidden_) {
        if (IsWindowVisible(hwnd)) ShowWindowAsync(hwnd, SW_HIDE);
        RECT r{};
        const bool resized_open = GetWindowRect(hwnd, &r) && (r.bottom - r.top) > 4;
        if (event == EVENT_OBJECT_SHOW || event == EVENT_OBJECT_UNCLOAKED || resized_open) {
            const ULONGLONG now = GetTickCount64();
            if (now - last_native_wake_ >= 80) {
                last_native_wake_ = now;
                if (on_native_toast) on_native_toast();
            }
        }
    }
}

void NotificationToasts::SyncNativeSuppression() {
    if (!enabled_ || fullscreen_hidden_) {
        RestoreNativeToasts();
        return;
    }
    HWND cur = nullptr;
    while ((cur = FindWindowExW(nullptr, cur, L"Windows.UI.Core.CoreWindow", nullptr)) != nullptr) {
        if (IsNativeToastWindow(cur)) {
            suppressed_native_ = cur;
            if (IsWindowVisible(cur)) ShowWindowAsync(cur, SW_HIDE);
            break;
        }
    }
}

void NotificationToasts::RestoreNativeToasts() {
    if (suppressed_native_ && IsWindow(suppressed_native_)) {
        ShowWindowAsync(suppressed_native_, SW_SHOWNOACTIVATE);
    }
    suppressed_native_ = nullptr;
}

void NotificationToasts::SetColors(const iis::Colors& colors, bool dark) {
    colors_ = colors;
    dark_ = dark;
    if (IsVisible()) RequestFrame();
}

void NotificationToasts::SetMacOsMode(bool on, bool dark) {
    if (macos_mode_ == on && dark_ == dark) return;
    macos_mode_ = on;
    dark_ = dark;
    if (IsVisible()) RequestFrame();
}

void NotificationToasts::SetEnabled(bool enabled) {
    enabled_ = enabled;
    if (!enabled_) ClearAll();
    SyncNativeSuppression();
}

void NotificationToasts::SetPosition(int pos) {
    const Position next = static_cast<Position>(std::clamp(pos, 0, 2));
    if (next == pos_) return;
    pos_ = next;
    Reposition();
    LayoutTargets();
    if (IsVisible()) RequestFrame();
}

void NotificationToasts::SetFullscreenHidden(bool hidden) {
    if (fullscreen_hidden_ == hidden) return;
    fullscreen_hidden_ = hidden;
    SyncNativeSuppression();
    if (fullscreen_hidden_ && IsVisible()) {
        Hide();
    } else if (!fullscreen_hidden_ && !toasts_.empty() && enabled_) {
        Reposition();
        Show();
        RequestFrame();
    }
}

void NotificationToasts::Reposition() {
    if (!Hwnd()) return;
    HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(mon, &mi)) return;
    const float s = DpiScale();
    const float win_w_dip = kCardW + kElev * 2.0f + (pos_ == Position::TopCenter ? 160.0f : 60.0f);
    const float win_h_dip = 680.0f;  // four cards of up to ~150 DIP (2-line title, 4-line body)
    const int w = static_cast<int>(std::ceil(win_w_dip * s));
    const int h = std::min<int>(static_cast<int>(std::ceil(win_h_dip * s)),
                                std::max<int>(120, mi.rcWork.bottom - mi.rcWork.top - 16));
    const int pad = static_cast<int>(std::lround(kEdgePad * s));
    int x = mi.rcWork.right - w - pad + static_cast<int>(std::lround(kElev * s));
    int y = mi.rcWork.top + pad - static_cast<int>(std::lround(kElev * s));
    if (pos_ == Position::TopCenter) {
        x = (mi.rcWork.left + mi.rcWork.right - w) / 2;
        y = mi.rcWork.top + static_cast<int>(std::lround(6.0f * s));
    } else if (pos_ == Position::BottomRight) {
        y = mi.rcWork.bottom - h - static_cast<int>(std::lround(56.0f * s));
    }
    SetBounds(x, y, w, h);
    ApplyHitRegion();
}

void NotificationToasts::LayoutTargets() {
    const float h_dip = LogicalHeight();
    if (pos_ == Position::BottomRight) {
        float y = h_dip - kElev;
        for (Toast& t : toasts_) {
            if (t.closing) continue;
            y -= t.height;
            t.y.SetTarget(y);
            y -= kGap;
        }
    } else {
        float y = kElev;
        for (Toast& t : toasts_) {
            if (t.closing) continue;
            t.y.SetTarget(y);
            y += t.height + kGap;
        }
    }
}

void NotificationToasts::ApplyHitRegion() {
    if (!Hwnd() || !IsVisible()) return;
    const float s = DpiScale();
    HRGN combined = nullptr;
    for (const Toast& t : toasts_) {
        if (t.closing || t.card_rect.right <= t.card_rect.left) continue;
        RECT rr{
            static_cast<LONG>(std::floor((t.card_rect.left - 4.0f) * s)),
            static_cast<LONG>(std::floor((t.card_rect.top - 4.0f) * s)),
            static_cast<LONG>(std::ceil((t.card_rect.right + 4.0f) * s)),
            static_cast<LONG>(std::ceil((t.card_rect.bottom + 4.0f) * s)),
        };
        HRGN rgn = CreateRectRgnIndirect(&rr);
        if (!combined) {
            combined = rgn;
        } else {
            CombineRgn(combined, combined, rgn, RGN_OR);
            DeleteObject(rgn);
        }
    }
    if (!combined) combined = CreateRectRgn(0, 0, 1, 1);
    SetWindowRgn(Hwnd(), combined, TRUE);
}

void NotificationToasts::Push(const sys::NotificationItem& item) {
    if (!enabled_ || fullscreen_hidden_ || !Hwnd()) return;

    Toast t;
    t.id = item.id;
    t.app_id = item.app_id;
    t.app_name = item.app_name.empty() ? L"LoomDesktop" : item.app_name;
    t.title = item.title;
    t.body = item.body;
    t.icon = item.icon;

    // Whole lines only: up to 2 of title and 4 of body; anything longer ends in "…" (#51).
    if (!t.title.empty()) TypeEngine::Get().ClampedLayout(t.title, TitleFont(), kTextW, 2, &t.title_h);
    if (!t.body.empty()) TypeEngine::Get().ClampedLayout(t.body, BodyFont(), kTextW, 4, &t.body_h);
    t.height = std::max(80.0f, kTextTop + t.title_h + (t.body_h > 0.0f ? 2.0f + t.body_h : 0.0f) + 18.0f);
    t.enter.Snap(0.0f);
    t.enter.SetTarget(1.0f);
    t.drag_x.Snap(0.0f);

    toasts_.insert(toasts_.begin(), std::move(t));
    // Soft-dismiss oldest if stack exceeds limit
    size_t live = 0;
    for (size_t i = 0; i < toasts_.size(); ++i) {
        if (!toasts_[i].closing) {
            ++live;
            if (live > kMaxToasts) DismissToast(i, 1.0f);
        }
    }

    Reposition();
    LayoutTargets();
    // Start the newly inserted toast right at its target Y so it slides smoothly horizontally/downward.
    if (!toasts_.empty()) {
        // Snap() also moves the target: put it back, or the card stays 26 DIP too high and the
        // window's top edge cuts it (#51).
        const float target = toasts_.front().y.target;
        toasts_.front().y.Snap(pos_ == Position::TopCenter ? target - 26.0f : target);
        toasts_.front().y.SetTarget(target);
    }
    if (!IsVisible()) Show();
    SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    RequestFrame();
}

void NotificationToasts::PushDemo() {
    sys::NotificationItem demo;
    demo.id = demo_seq_--;
    demo.app_name = L"LoomDesktop";
    demo.title = T(L"Pixel-style notifications active", L"Notificaciones estilo Pixel activas");
    demo.body = T(L"Hover to pause, swipe sideways to dismiss, or customize style & transparency in Settings.",
                  L"Pasa el ratón para pausar, desliza a un lado para descartar o personaliza transparencia y posición en Ajustes.");
    Push(demo);
}

void NotificationToasts::ClearAll() {
    for (size_t i = 0; i < toasts_.size(); ++i) {
        if (!toasts_[i].closing) DismissToast(i, 1.0f);
    }
    if (IsVisible()) RequestFrame();
}

void NotificationToasts::DismissToast(size_t index, float fling_dir, bool fling_up) {
    if (index >= toasts_.size() || toasts_[index].closing) return;
    Toast& t = toasts_[index];
    t.closing = true;
    t.enter.SetTarget(0.0f);
    if (fling_up || (pos_ == Position::TopCenter && std::fabs(t.drag_x.value) < 20.0f)) {
        t.drag_y.SetTarget(-70.0f);
    } else {
        t.drag_x.SetTarget(fling_dir >= 0.0f ? 180.0f : -180.0f);
    }
    LayoutTargets();
    RequestFrame();
}

ID2D1Bitmap1* NotificationToasts::IconBitmap(ID2D1DeviceContext5* ctx, Toast& t) {
    if (!t.icon || t.icon->width <= 0) return nullptr;
    const uint64_t gen = GpuContext::Get().Generation();
    if (t.bitmap && t.bitmap_gen == gen) return t.bitmap.Get();
    t.bitmap.Reset();
    t.bitmap_gen = gen;
    const auto props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(t.icon->width), static_cast<UINT32>(t.icon->height)),
                      t.icon->color.data(), static_cast<UINT32>(t.icon->width) * 4, props, &t.bitmap);
    return t.bitmap.Get();
}

bool NotificationToasts::OnTick(float dt) {
    bool active = false;
    const float clamped_dt = std::min(dt, 0.05f);
    for (size_t i = 0; i < toasts_.size(); ++i) {
        Toast& t = toasts_[i];
        active |= t.enter.Step(clamped_dt);
        active |= t.y.Step(clamped_dt);
        active |= t.drag_x.Step(clamped_dt);
        active |= t.drag_y.Step(clamped_dt);
        if (!t.closing) {
            const bool paused = t.hovered || (dragging_ && drag_idx_ == static_cast<int>(i));
            if (!paused) {
                t.elapsed += clamped_dt;
                if (t.elapsed >= t.duration) {
                    DismissToast(i, 1.0f);
                }
            }
            active = true;  // keep countdown bar silky smooth while visible
        }
    }
    const size_t before = toasts_.size();
    toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(),
                                 [](const Toast& t) { return t.closing && t.enter.value <= 0.02f; }),
                  toasts_.end());
    if (toasts_.size() != before) {
        hover_idx_ = -1;
        drag_idx_ = -1;
        dragging_ = false;
        LayoutTargets();
    }
    if (toasts_.empty()) {
        if (IsVisible()) {
            Hide();
            ReleaseGpuSurface();
        }
        return false;
    }
    return active;
}

void NotificationToasts::OnPointerMove(float x, float y) {
    if (drag_idx_ >= 0 && static_cast<size_t>(drag_idx_) < toasts_.size()) {
        const float dx = x - drag_start_x_;
        const float dy = y - drag_start_y_;
        if (!dragging_ && (std::fabs(dx) > 6.0f || (pos_ == Position::TopCenter && dy < -6.0f))) {
            dragging_ = true;
            dragging_up_ = (pos_ == Position::TopCenter && std::fabs(dy) > std::fabs(dx) && dy < 0.0f);
        }
        if (dragging_) {
            if (dragging_up_) {
                toasts_[static_cast<size_t>(drag_idx_)].drag_y.Snap(std::min(0.0f, dy));
            } else {
                toasts_[static_cast<size_t>(drag_idx_)].drag_x.Snap(dx);
            }
            RequestFrame();
            return;
        }
    }
    int hi = -1;
    bool hc = false;
    for (size_t i = 0; i < toasts_.size(); ++i) {
        const Toast& t = toasts_[i];
        if (t.closing) continue;
        if (Contains(t.card_rect, x, y)) {
            hi = static_cast<int>(i);
            hc = Contains(t.close_rect, x, y);
            break;
        }
    }
    for (size_t i = 0; i < toasts_.size(); ++i) {
        toasts_[i].hovered = (static_cast<int>(i) == hi);
    }
    if (hi != hover_idx_ || hc != hover_close_) {
        hover_idx_ = hi;
        hover_close_ = hc;
        RequestFrame();
    }
}

void NotificationToasts::OnPointerLeave() {
    if (dragging_) return;
    hover_idx_ = -1;
    hover_close_ = false;
    for (Toast& t : toasts_) t.hovered = false;
    RequestFrame();
}

void NotificationToasts::OnPointerDown(PointerButton button, float x, float y) {
    int hit = -1;
    for (size_t i = 0; i < toasts_.size(); ++i) {
        if (!toasts_[i].closing && Contains(toasts_[i].card_rect, x, y)) {
            hit = static_cast<int>(i);
            break;
        }
    }
    if (hit < 0) return;
    if (button == PointerButton::Right) {
        DismissToast(static_cast<size_t>(hit), 1.0f);
        return;
    }
    if (button == PointerButton::Left) {
        drag_idx_ = hit;
        drag_start_x_ = x;
        drag_start_y_ = y;
        dragging_ = false;
        dragging_up_ = false;
    }
}

void NotificationToasts::OnPointerUp(PointerButton button, float x, float y) {
    if (button != PointerButton::Left || drag_idx_ < 0 || static_cast<size_t>(drag_idx_) >= toasts_.size()) {
        drag_idx_ = -1;
        dragging_ = false;
        dragging_up_ = false;
        return;
    }
    const size_t idx = static_cast<size_t>(drag_idx_);
    const bool was_drag = dragging_;
    const bool was_up = dragging_up_;
    drag_idx_ = -1;
    dragging_ = false;
    dragging_up_ = false;

    if (was_drag) {
        if (was_up) {
            if (toasts_[idx].drag_y.value < -32.0f) {
                DismissToast(idx, 0.0f, true);
            } else {
                toasts_[idx].drag_y.SetTarget(0.0f);
                RequestFrame();
            }
            return;
        }
        const float dx = toasts_[idx].drag_x.value;
        if (std::fabs(dx) > 78.0f) {
            DismissToast(idx, dx >= 0.0f ? 1.0f : -1.0f, false);
        } else {
            toasts_[idx].drag_x.SetTarget(0.0f);
            RequestFrame();
        }
        return;
    }

    if (Contains(toasts_[idx].close_rect, x, y)) {
        DismissToast(idx, 1.0f);
        return;
    }
    if (Contains(toasts_[idx].card_rect, x, y)) {
        const std::wstring app_id = toasts_[idx].app_id;
        DismissToast(idx, 1.0f);
        if (on_activate) on_activate(app_id);
    }
}

bool NotificationToasts::OnMessage(UINT msg, WPARAM wp, LPARAM, LRESULT& result) {
    if (msg == WM_DISPLAYCHANGE || msg == WM_DPICHANGED) {
        if (msg == WM_DPICHANGED) SetDpi(loom::m3e::LoomDpi(HIWORD(wp)));
        Reposition();
        LayoutTargets();
        result = 0;
        return msg == WM_DPICHANGED;
    }
    return false;
}

void NotificationToasts::OnRender(ID2D1DeviceContext5* ctx, float w, float) {
    Painter p(ctx);
    const float base_x = (pos_ == Position::TopCenter) ? std::round((w - kCardW) * 0.5f) : (w - kElev - kCardW);

    for (size_t i = 0; i < toasts_.size(); ++i) {
        Toast& t = toasts_[i];
        const float v = std::clamp(t.enter.value, 0.0f, 1.0f);
        const float swipe_fade = std::clamp(1.0f - std::fabs(t.drag_x.value) / 220.0f, 0.0f, 1.0f) *
                                 std::clamp(1.0f - std::fabs(t.drag_y.value) / 90.0f, 0.0f, 1.0f);
        const float alpha = v * swipe_fade;
        if (alpha <= 0.01f) {
            t.card_rect = D2D1::RectF(0, 0, 0, 0);
            continue;
        }

        const float enter_slide_x = (pos_ == Position::TopCenter) ? 0.0f : (1.0f - v) * 46.0f;
        const float enter_slide_y = (pos_ == Position::TopCenter) ? -(1.0f - v) * 32.0f : 0.0f;
        const float x0 = base_x + enter_slide_x + t.drag_x.value;
        const float y0 = t.y.value + enter_slide_y + t.drag_y.value;
        const D2D1_RECT_F card = D2D1::RectF(x0, y0, x0 + kCardW, y0 + t.height);
        t.card_rect = card;

        const float sc = 0.93f + 0.07f * v;
        ctx->SetTransform(D2D1::Matrix3x2F::Scale(sc, sc, D2D1::Point2F(CenterX(card), CenterY(card))));
        p.PushOpacity(alpha);

        const float rad = macos_mode_ ? 22.0f : 28.0f;
        if (macos_mode_) {
            p.GlassPanel(card, rad, colors_.layer0, dark_, 0.90f, true);
        } else {
            p.Shadow(card, rad, ColorRgba{0, 0, 0, t.hovered ? 0.56f : 0.44f}, t.hovered ? 16.0f : 12.0f, 5.0f);
            ColorRgba bg = SurfaceFill(colors_.layer0);
            bg.a = std::clamp(0.78f + 0.21f * SurfaceOpacity(), 0.78f, 0.99f);
            p.FillRoundRect(card, rad, bg);
            // Subtle Pixel M3E tonal wash + crisp rim
            p.FillRoundRect(card, rad, colors_.primary.WithAlpha(dark_ ? 0.06f : 0.04f));
            p.StrokeRoundRect(card, rad, t.hovered ? colors_.primary.WithAlpha(0.72f) : colors_.outline_variant.WithAlpha(0.75f), 1.15f);
        }

        // App icon badge: Pixel circular tonal badge in M3E, Apple squircle in macOS mode
        const float icx = card.left + 33.0f;
        // Tall cards keep the icon beside the title, as Android does.
        const float icy = std::min(CenterY(card), card.top + 40.0f);
        if (macos_mode_) {
            const D2D1_RECT_F badge = D2D1::RectF(icx - 21.0f, icy - 21.0f, icx + 21.0f, icy + 21.0f);
            p.FillRoundRect(badge, 11.0f, ColorRgba{1, 1, 1, dark_ ? 0.14f : 0.78f});
            p.StrokeRoundRect(badge, 11.0f, ColorRgba{1, 1, 1, dark_ ? 0.16f : 0.85f}, 0.8f);
        } else {
            p.FillCircle(icx, icy, 22.0f, colors_.primary_container);
        }
        if (ID2D1Bitmap1* bmp = IconBitmap(ctx, t)) {
            const D2D1_RECT_F ir = D2D1::RectF(icx - 13.5f, icy - 13.5f, icx + 13.5f, icy + 13.5f);
            p.DrawBitmap(bmp, ir, 1.0f);
        } else {
            p.Icon(L"notifications_active", icx, icy, 21.0f,
                   macos_mode_ ? colors_.on_layer0 : colors_.on_primary_container, 1.0f);
        }

        // Header row: "AppName · Ahora" + subtle always-accessible close pill on top-right
        const float tx = card.left + 66.0f;
        const D2D1_RECT_F close_r = D2D1::RectF(card.right - 34.0f, card.top + 10.0f, card.right - 10.0f, card.top + 34.0f);
        t.close_rect = close_r;
        const float meta_r = close_r.left - 6.0f;

        const std::wstring meta = t.app_name + L" · " + T(L"Now", L"Ahora");
        p.Text(meta, D2D1::RectF(tx, card.top + 10.0f, meta_r, card.top + 26.0f),
               colors_.primary, Font(11.0f, 700.0f));

        const bool chov = (hover_idx_ == static_cast<int>(i) && hover_close_);
        if (t.hovered || chov) {
            p.FillRoundRect(close_r, iis::rounding::kFull, chov ? colors_.layer2_hover : colors_.layer1.WithAlpha(0.85f));
            p.Icon(L"close", CenterX(close_r), CenterY(close_r), 14.5f, chov ? colors_.on_layer0 : colors_.subtext);
        } else {
            p.Icon(L"close", CenterX(close_r), CenterY(close_r), 13.5f, colors_.subtext.WithAlpha(0.45f));
        }

        // Title (2 lines) + body (4 lines), whole lines measured in Push.
        float text_y = card.top + kTextTop;
        if (!t.title.empty()) {
            if (auto lay = TypeEngine::Get().ClampedLayout(t.title, TitleFont(), kTextW, 2)) {
                p.DrawLayout(lay.Get(), tx, text_y, colors_.on_layer0);
            }
            text_y += t.title_h + 2.0f;
        }
        if (!t.body.empty()) {
            if (auto lay = TypeEngine::Get().ClampedLayout(t.body, BodyFont(), kTextW, 4)) {
                p.DrawLayout(lay.Get(), tx, text_y, colors_.subtext);
            }
        }

        // Subtle Pixel countdown bar along the bottom inside the rounded clip
        const float rem_frac = std::clamp(1.0f - t.elapsed / std::max(0.1f, t.duration), 0.0f, 1.0f);
        if (!t.closing && rem_frac > 0.01f) {
            p.PushRoundMask(card, rad);
            const float bar_l = card.left + 26.0f;
            const float bar_r = card.right - 26.0f;
            const float bar_w = (bar_r - bar_l) * rem_frac;
            p.FillRoundRect(D2D1::RectF(bar_l, card.bottom - 5.5f, bar_r, card.bottom - 2.5f),
                            iis::rounding::kFull, colors_.layer2.WithAlpha(0.42f));
            p.FillRoundRect(D2D1::RectF(bar_l, card.bottom - 5.5f, bar_l + bar_w, card.bottom - 2.5f),
                            iis::rounding::kFull, colors_.primary.WithAlpha(t.hovered ? 0.95f : 0.80f));
            p.PopLayer();
        }

        p.PopLayer();
        ctx->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    ApplyHitRegion();
}

} // namespace loom::shell
