#include "window_fx.h"

#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/sys/window_utils.h"

#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwctype>
#include <filesystem>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

WindowFX* g_fx_instance = nullptr;

constexpr int kMaxCaptureSide = 1080;
constexpr int kCacheSnapSide = 540;
constexpr int kGenieStrips = 72;
constexpr size_t kMaxConcurrentAnims = 6;
constexpr size_t kMaxCachedSnaps = 10;
constexpr ULONGLONG kMaxCloakMs = 650;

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
float EaseOutQuint(float t) {
    t = 1.0f - Clamp01(t);
    return 1.0f - t * t * t * t * t;
}
float EaseOutExpo(float t) {
    t = Clamp01(t);
    return t >= 1.0f ? 1.0f : 1.0f - std::pow(2.0f, -9.5f * t);
}
// Android M3 Emphasized Decelerate feel: swift launch, buttery slow landing.
float EaseEmphasizedOut(float t) {
    t = Clamp01(t);
    const float u = 1.0f - t;
    return 1.0f - u * u * u * u;
}
// Android app-close curve: brisk pull into the Dock icon with crisp acceleration into landing.
float EaseAndroidClose(float t) {
    t = Clamp01(t);
    return 1.0f - std::pow(1.0f - t, 3.2f);
}
float EaseOutBack(float t, float overshoot = 0.72f) {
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

/// The window's UI thread answers within a few frames. Cloaking (SetWindowLongPtr) and
/// PrintWindow talk to it synchronously: a busy or hung app (common on slow PCs right when it
/// starts) would freeze Loom's own UI thread with it.
bool Responsive(HWND hwnd) {
    if (!IsWindow(hwnd) || IsHungAppWindow(hwnd)) return false;
    DWORD_PTR ignored = 0;
    return SendMessageTimeoutW(hwnd, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 80, &ignored) != 0;
}

/// Windows Loom must not make layered: consoles (conhost draws them itself).
bool NeverCloak(HWND hwnd) {
    const std::wstring cls = loom::sys::ClassNameOf(hwnd);
    return cls == L"ConsoleWindowClass" || cls == L"PseudoConsoleWindow";
}

bool IsPrimaryMonitorWindow(const RECT& r, const RECT& mon) {
    const LONG cx = (r.left + r.right) / 2;
    const LONG cy = (r.top + r.bottom) / 2;
    return cx >= mon.left - 80 && cx <= mon.right + 80 && cy >= mon.top - 80 && cy <= mon.bottom + 80;
}

} // namespace

WindowFX::~WindowFX() {
    RemoveHooks();
    UncloakAll();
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
    // One pixel short of the monitor (just like Snowfall) so Windows never fires ABN_FULLSCREENAPP.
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
    else if (id == "macos" || id == "genie") style_ = Style::MacOs;
    else if (id == "m3e") style_ = Style::M3E;
    else if (id == "hypr" || id == "fade") style_ = Style::Hypr;
    else style_ = Style::Android;
    if (style_ == Style::None) {
        UncloakAll();
        if (!anims_.empty()) {
            anims_.clear();
            Hide();
            ReleaseGpuSurface();
        }
    }
    ApplySystemMinAnimate();
}

void WindowFX::SetSuspended(bool suspended) {
    if (suspended_ == suspended) return;
    suspended_ = suspended;
    if (suspended_) {
        UncloakAll();
        if (!anims_.empty()) {
            anims_.clear();
            Hide();
            ReleaseGpuSurface();
        }
    }
    ApplySystemMinAnimate();
}

bool WindowFX::CloakWindow(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return false;
    if (hidden_.find(hwnd) != hidden_.end()) return true;
    if (NeverCloak(hwnd)) return false;

    SetLastError(0);
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (ex == 0 && GetLastError() != 0) return false;

    const bool already_layered = (ex & WS_EX_LAYERED) != 0;
    BYTE orig_alpha = 255;
    DWORD orig_flags = LWA_ALPHA;
    COLORREF orig_key = 0;

    if (already_layered) {
        if (!GetLayeredWindowAttributes(hwnd, &orig_key, &orig_alpha, &orig_flags)) return false;
        if ((orig_flags & LWA_COLORKEY) != 0 || orig_alpha < 250) return false;
    } else {
        SetLastError(0);
        if (SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED) == 0 && GetLastError() != 0) {
            return false;
        }
    }

    if (!SetLayeredWindowAttributes(hwnd, 0, 0, LWA_ALPHA)) {
        if (!already_layered) SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
        return false;
    }

    hidden_[hwnd] = HiddenWin{ex, !already_layered, orig_alpha, GetTickCount64()};
    SaveGuard();
    SetTimer(Hwnd(), kSafetyTimer, 200, nullptr);
    return true;
}

void WindowFX::UncloakWindow(HWND hwnd) {
    const auto it = hidden_.find(hwnd);
    if (it == hidden_.end()) return;
    const HiddenWin hw = it->second;
    hidden_.erase(it);

    if (IsWindow(hwnd)) {
        SetLayeredWindowAttributes(hwnd, 0, hw.orig_alpha, LWA_ALPHA);
        if (hw.added_layered) {
            const LONG_PTR cur_ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, cur_ex & ~static_cast<LONG_PTR>(WS_EX_LAYERED));
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
        // RDW_UPDATENOW would paint synchronously in our thread's wait: let the app repaint itself.
        RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
    SaveGuard();
    if (hidden_.empty() && Hwnd()) KillTimer(Hwnd(), kSafetyTimer);
}

void WindowFX::UncloakAll() {
    std::vector<HWND> list;
    list.reserve(hidden_.size());
    for (const auto& [h, _] : hidden_) list.push_back(h);
    for (HWND h : list) UncloakWindow(h);
    if (Hwnd()) KillTimer(Hwnd(), kSafetyTimer);
}

void WindowFX::SaveGuard() {
    std::vector<std::pair<HWND, bool>> list;
    list.reserve(hidden_.size());
    for (const auto& [h, hw] : hidden_) list.emplace_back(h, hw.added_layered);
    sys::SaveFxGuard(list, min_anim_disabled_ ? orig_min_animate_ : -1);
}

void WindowFX::SetFilters(bool open_close, bool minimize, bool maximize, const std::wstring& exclude) {
    fx_open_close_ = open_close;
    fx_minimize_ = minimize;
    fx_maximize_ = maximize;
    exclude_.clear();
    std::wstring item;
    auto flush = [&] {
        while (!item.empty() && (item.back() == L' ' || item.back() == L'"')) item.pop_back();
        size_t i = 0;
        while (i < item.size() && (item[i] == L' ' || item[i] == L'"')) ++i;
        item.erase(0, i);
        if (!item.empty()) {
            for (auto& c : item) c = static_cast<wchar_t>(std::towlower(c));
            if (item.size() < 4 || item.substr(item.size() - 4) != L".exe") item += L".exe";
            exclude_.push_back(item);
        }
        item.clear();
    };
    for (wchar_t c : exclude) {
        if (c == L',' || c == L';' || c == L'\n') flush();
        else item += c;
    }
    flush();
    for (auto& [_, tw] : tracked_) tw.excluded = -1;
    ApplySystemMinAnimate();
}

bool WindowFX::Excluded(HWND hwnd, TrackedWin* tw) {
    if (exclude_.empty()) return false;
    if (tw && tw->excluded >= 0) return tw->excluded == 1;
    std::wstring exe = std::filesystem::path(sys::ImagePathOf(sys::RealPidOf(hwnd))).filename().wstring();
    for (auto& c : exe) c = static_cast<wchar_t>(std::towlower(c));
    const bool out = !exe.empty() && std::find(exclude_.begin(), exclude_.end(), exe) != exclude_.end();
    if (tw) tw->excluded = out ? 1 : 0;
    return out;
}

void WindowFX::ApplySystemMinAnimate() {
    if (!min_anim_saved_) return;
    // Windows' own minimize animation comes back whenever Loom's does not replace it.
    const bool want_disable = (style_ != Style::None) && !suspended_ && fx_minimize_;
    if (want_disable && !min_anim_disabled_) {
        ANIMATIONINFO ai{sizeof(ai), 0};
        if (SystemParametersInfoW(SPI_SETANIMATION, sizeof(ai), &ai, 0)) {
            min_anim_disabled_ = true;
            SaveGuard();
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
    SaveGuard();
}

void WindowFX::RepositionOverlay() {
    HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    monitor_ = mi.rcMonitor;
    SetBounds(monitor_.left, monitor_.top, monitor_.right - monitor_.left, std::max(1L, monitor_.bottom - monitor_.top - 1));
}

RECT WindowFX::ResolveDockRect(HWND hwnd, const TrackedWin* tw) const {
    if (dock_icon_rect) {
        const RECT r = dock_icon_rect(hwnd);
        if (r.right > r.left && r.bottom > r.top) return r;
    }
    if (tw && tw->last_dock_rect.right > tw->last_dock_rect.left) return tw->last_dock_rect;
    const LONG cx = (monitor_.left + monitor_.right) / 2;
    return RECT{cx - 22, monitor_.bottom - 50, cx + 22, monitor_.bottom - 6};
}

void WindowFX::RefreshCachedSnap(HWND hwnd, TrackedWin& tw) {
    if (style_ == Style::None || suspended_ || hidden_.count(hwnd) || IsIconic(hwnd)) return;
    if ((!fx_open_close_ && !fx_minimize_) || Excluded(hwnd, &tw)) return;
    const ULONGLONG now = GetTickCount64();
    if (now - tw.last_snap_at < 2000 && !tw.snap.pixels.empty()) return;
    if (!Responsive(hwnd)) return;
    const RECT r = GetFrameRect(hwnd);
    if (!IsValidRect(r)) return;
    tw.rect = r;
    tw.last_dock_rect = ResolveDockRect(hwnd, &tw);
    if (dock_icon_pixels) {
        if (auto ic = dock_icon_pixels(hwnd)) tw.icon = std::move(ic);
    }
    if (CaptureWindow(hwnd, r, tw.snap, kCacheSnapSide)) {
        tw.last_snap_at = now;
        PruneSnapCache();
    }
}

void WindowFX::PruneSnapCache() {
    size_t count = 0;
    for (const auto& [_, tw] : tracked_) {
        if (!tw.snap.pixels.empty()) ++count;
    }
    while (count > kMaxCachedSnaps) {
        HWND oldest = nullptr;
        ULONGLONG oldest_t = ULLONG_MAX;
        for (const auto& [h, tw] : tracked_) {
            if (!tw.snap.pixels.empty() && tw.last_snap_at < oldest_t) {
                oldest_t = tw.last_snap_at;
                oldest = h;
            }
        }
        if (!oldest) break;
        tracked_[oldest].snap = CapturedImage{};
        --count;
    }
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
            self->tracked_[hwnd] = std::move(tw);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(this));
}

void WindowFX::NoteForeground(HWND hwnd) {
    if (!hwnd || !sys::IsAppWindow(hwnd)) return;
    TrackedWin& tw = tracked_[hwnd];
    tw.minimized = IsIconic(hwnd) != FALSE;
    tw.zoomed = IsZoomed(hwnd) != FALSE;
    if (!tw.minimized) {
        tw.rect = GetFrameRect(hwnd);
        RefreshCachedSnap(hwnd, tw);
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
    add(EVENT_OBJECT_SHOW, EVENT_OBJECT_HIDE);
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

bool WindowFX::CaptureWindow(HWND hwnd, const RECT& rect_px, CapturedImage& out, int max_side) const {
    const int src_w = rect_px.right - rect_px.left;
    const int src_h = rect_px.bottom - rect_px.top;
    if (src_w < 32 || src_h < 32) return false;

    const float down = std::min(1.0f, static_cast<float>(max_side) / static_cast<float>(std::max(src_w, src_h)));
    const int cap_w = std::max(16, static_cast<int>(std::lround(src_w * down)));
    const int cap_h = std::max(16, static_cast<int>(std::lround(src_h * down)));

    HDC screen_dc = GetDC(nullptr);
    if (!screen_dc) return false;

    // PrintWindow draws the whole window rect, invisible resize borders included (about 7 px
    // left, right and bottom on Windows 10/11). Capture all of it and keep only the visible
    // frame, or the animation ends 7 px off and the real window seems to jump left.
    RECT wr{};
    if (!GetWindowRect(hwnd, &wr) || wr.right - wr.left < src_w || wr.bottom - wr.top < src_h) wr = rect_px;
    const int full_w = wr.right - wr.left;
    const int full_h = wr.bottom - wr.top;
    const int off_x = std::clamp(static_cast<int>(rect_px.left - wr.left), 0, std::max(0, full_w - src_w));
    const int off_y = std::clamp(static_cast<int>(rect_px.top - wr.top), 0, std::max(0, full_h - src_h));

    HDC full_dc = CreateCompatibleDC(screen_dc);
    HBITMAP full_bmp = CreateCompatibleBitmap(screen_dc, full_w, full_h);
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
        bmi.bmiHeader.biHeight = -cap_h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        HDC dst_dc = CreateCompatibleDC(screen_dc);
        HBITMAP dst_bmp = CreateDIBSection(screen_dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (dst_dc && dst_bmp && bits) {
            HGDIOBJ old_dst = SelectObject(dst_dc, dst_bmp);
            SetStretchBltMode(dst_dc, HALFTONE);
            StretchBlt(dst_dc, 0, 0, cap_w, cap_h, full_dc, off_x, off_y, src_w, src_h, SRCCOPY);
            SelectObject(dst_dc, old_dst);

            const size_t total = static_cast<size_t>(cap_w) * static_cast<size_t>(cap_h) * 4;
            out.width = cap_w;
            out.height = cap_h;
            out.pixels.resize(total);
            std::memcpy(out.pixels.data(), bits, total);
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

void WindowFX::StartAnim(HWND hwnd, AnimKind kind, const RECT& from_px, const RECT& to_px, const RECT& capture_px,
                         const CapturedImage* pre_captured, std::shared_ptr<const sys::IconPixels> icon, int dock_cx_px) {
    if (style_ == Style::None || suspended_) return;
    if (!IsPrimaryMonitorWindow(capture_px, monitor_)) return;

    for (auto it = anims_.begin(); it != anims_.end();) {
        if (it->hwnd == hwnd) {
            UncloakWindow(hwnd);
            it = anims_.erase(it);
        } else {
            ++it;
        }
    }
    if (anims_.size() >= kMaxConcurrentAnims) {
        UncloakWindow(anims_.front().hwnd);
        anims_.erase(anims_.begin());
    }

    Anim a;
    a.hwnd = hwnd;
    a.kind = kind;
    a.style = style_;
    a.from = ScreenToOverlayDip(from_px);
    a.to = ScreenToOverlayDip(to_px);
    a.capture_px = capture_px;
    a.dock_cx_px = dock_cx_px;
    a.icon = std::move(icon);
    if (!a.icon && dock_icon_pixels) a.icon = dock_icon_pixels(hwnd);
    a.elapsed = 0.0f;

    switch (kind) {
        case AnimKind::Minimize:
        case AnimKind::Close:
            a.duration = (style_ == Style::MacOs) ? 0.39f : (style_ == Style::Android ? 0.34f : 0.29f);
            break;
        case AnimKind::Unminimize:
            a.duration = (style_ == Style::MacOs) ? 0.37f : (style_ == Style::Android ? 0.34f : 0.28f);
            break;
        case AnimKind::Maximize:
        case AnimKind::Restore:
            a.duration = (style_ == Style::Hypr) ? 0.23f : 0.27f;
            break;
        case AnimKind::Open:
            a.duration = (style_ == Style::Android) ? 0.32f : (style_ == Style::MacOs ? 0.27f : 0.26f);
            break;
    }

    // Closing windows are already gone: everything else talks to the app first.
    const bool responsive = kind == AnimKind::Close || Responsive(hwnd);
    const bool have_pixels = pre_captured && !pre_captured->pixels.empty();
    if (!responsive && !have_pixels) return;  // a busy app is left alone (no frozen Loom)

    const bool needs_cloak = (kind != AnimKind::Minimize && kind != AnimKind::Close);
    if (needs_cloak && responsive) {
        a.cloaked = CloakWindow(hwnd);
    }

    bool got_pixels = false;
    if (have_pixels) {
        a.image = *pre_captured;
        got_pixels = true;
    } else if (kind != AnimKind::Close) {
        got_pixels = CaptureWindow(hwnd, capture_px, a.image, kMaxCaptureSide);
    }
    if (a.cloaked && !got_pixels && kind != AnimKind::Open) {
        UncloakWindow(hwnd);
        a.cloaked = false;
    }

    // Launch impulse: give the Dock icon a subtle spring pop when launching/restoring out of it.
    if ((kind == AnimKind::Open || kind == AnimKind::Unminimize) && on_dock_bounce &&
        (style_ == Style::Android || style_ == Style::MacOs)) {
        on_dock_bounce(hwnd, dock_cx_px, 0.55f);
    }

    anims_.push_back(std::move(a));

    if (!IsVisible()) {
        RepositionOverlay();
        Show();
    }
    SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    RequestFrame();
}

void WindowFX::HandleWinEvent(DWORD event, HWND hwnd) {
    if (event == EVENT_OBJECT_HIDE || event == EVENT_OBJECT_DESTROY) {
        UncloakWindow(hwnd);
        auto it = tracked_.find(hwnd);
        if (it != tracked_.end()) {
            const TrackedWin tw = std::move(it->second);
            tracked_.erase(it);
            const ULONGLONG now = GetTickCount64();
            // Trigger smooth Close-to-Dock animation (Android / macOS / M3E) if the window was genuinely closed
            // (not minimized right before) and we have its cached rectangle & snapshot.
            if (style_ != Style::None && !suspended_ && fx_open_close_ && tw.excluded != 1 && !tw.minimized && (now - tw.minimized_at > 500) &&
                IsValidRect(tw.rect) && !tw.snap.pixels.empty() && (now - tw.last_anim_at > 180)) {
                const RECT dst = ResolveDockRect(hwnd, &tw);
                const int dock_cx = (dst.left + dst.right) / 2;
                StartAnim(hwnd, AnimKind::Close, tw.rect, dst, tw.rect, &tw.snap, tw.icon, dock_cx);
            }
        }
        return;
    }

    if (style_ == Style::None || suspended_) return;

    if (event == EVENT_OBJECT_SHOW) {
        if (!sys::IsAppWindow(hwnd) || IsIconic(hwnd)) return;
        if (!fx_open_close_) {
            // Still tracked (for minimize/maximize), just not animated.
            if (tracked_.find(hwnd) == tracked_.end()) {
                TrackedWin tw;
                tw.rect = GetFrameRect(hwnd);
                tw.zoomed = IsZoomed(hwnd) != FALSE;
                tracked_[hwnd] = std::move(tw);
            }
            return;
        }
        const bool already = tracked_.find(hwnd) != tracked_.end();
        const RECT r = GetFrameRect(hwnd);
        if (!IsValidRect(r)) return;
        TrackedWin& tw = tracked_[hwnd];
        tw.rect = r;
        tw.zoomed = IsZoomed(hwnd) != FALSE;
        tw.minimized = false;
        const RECT dock_r = ResolveDockRect(hwnd, &tw);
        tw.last_dock_rect = dock_r;
        const ULONGLONG now = GetTickCount64();
        if (!already && now - tw.last_anim_at > 250 && !Excluded(hwnd, &tw)) {
            tw.last_anim_at = now;
            // In Android mode, apps launch right out of their Dock icon!
            const RECT from_r = (style_ == Style::Android) ? dock_r : r;
            StartAnim(hwnd, AnimKind::Open, from_r, r, r, nullptr, tw.icon, (dock_r.left + dock_r.right) / 2);
        }
        return;
    }

    if ((event == EVENT_SYSTEM_MINIMIZESTART || event == EVENT_SYSTEM_MINIMIZEEND) &&
        (!fx_minimize_ || Excluded(hwnd, tracked_.count(hwnd) ? &tracked_[hwnd] : nullptr))) {
        auto it = tracked_.find(hwnd);
        if (it != tracked_.end()) it->second.minimized = event == EVENT_SYSTEM_MINIMIZESTART;
        return;
    }

    if (event == EVENT_SYSTEM_MINIMIZESTART) {
        auto it = tracked_.find(hwnd);
        if (it == tracked_.end() && !sys::IsAppWindow(hwnd)) return;
        RECT src = GetFrameRect(hwnd);
        if ((!IsValidRect(src) || src.left < -10000) && it != tracked_.end()) src = it->second.rect;
        if (!IsValidRect(src)) return;
        TrackedWin& tw = tracked_[hwnd];
        const RECT dst = ResolveDockRect(hwnd, &tw);
        tw.rect = src;
        tw.last_dock_rect = dst;
        tw.minimized = true;
        tw.minimized_at = tw.last_anim_at = GetTickCount64();
        if (dock_icon_pixels) {
            if (auto ic = dock_icon_pixels(hwnd)) tw.icon = std::move(ic);
        }
        // Try live capture first; fall back to cached snap if the window already hid its surface.
        CapturedImage live;
        const CapturedImage* use = (Responsive(hwnd) && CaptureWindow(hwnd, src, live, kMaxCaptureSide)) ? &live
                                 : (!tw.snap.pixels.empty() ? &tw.snap : nullptr);
        if (!use) return;
        StartAnim(hwnd, AnimKind::Minimize, src, dst, src, use, tw.icon, (dst.left + dst.right) / 2);
        return;
    }

    if (event == EVENT_SYSTEM_MINIMIZEEND) {
        if (!sys::IsAppWindow(hwnd)) return;
        const RECT dst = GetFrameRect(hwnd);
        if (!IsValidRect(dst)) return;
        TrackedWin& tw = tracked_[hwnd];
        const RECT src = ResolveDockRect(hwnd, &tw);
        tw.rect = dst;
        tw.last_dock_rect = src;
        tw.zoomed = IsZoomed(hwnd) != FALSE;
        tw.minimized = false;
        tw.last_anim_at = GetTickCount64();
        if (dock_icon_pixels) {
            if (auto ic = dock_icon_pixels(hwnd)) tw.icon = std::move(ic);
        }
        StartAnim(hwnd, AnimKind::Unminimize, src, dst, dst, nullptr, tw.icon, (src.left + src.right) / 2);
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
            if (IsValidRect(tw.rect)) tracked_[hwnd] = std::move(tw);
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
        if (fx_maximize_ && !was_min && was_zoomed != zoomed && IsValidRect(prev) && now - it->second.last_anim_at > 180 &&
            !Excluded(hwnd, &it->second)) {
            it->second.last_anim_at = now;
            StartAnim(hwnd, zoomed ? AnimKind::Maximize : AnimKind::Restore, prev, cur, cur, nullptr, it->second.icon, -1);
        }
    }
}

void WindowFX::OnTimer(UINT_PTR id) {
    if (id != kSafetyTimer) return;
    const ULONGLONG now = GetTickCount64();
    std::vector<HWND> expired;
    for (const auto& [h, hw] : hidden_) {
        if (!IsWindow(h) || now - hw.hidden_at > kMaxCloakMs) expired.push_back(h);
    }
    for (HWND h : expired) UncloakWindow(h);
}

bool WindowFX::OnTick(float dt) {
    if (anims_.empty()) {
        if (!hidden_.empty()) UncloakAll();
        if (IsVisible()) {
            Hide();
            ReleaseGpuSurface();
        }
        return false;
    }

    for (auto it = anims_.begin(); it != anims_.end();) {
        Anim& a = *it;
        if (a.kind == AnimKind::Open && !a.recaptured && a.image.pixels.empty() && a.elapsed >= 0.025f && IsWindow(a.hwnd)) {
            a.recaptured = true;
            if (Responsive(a.hwnd) && CaptureWindow(a.hwnd, a.capture_px, a.image, kMaxCaptureSide)) {
                a.bitmap.Reset();
            }
        }

        if (!a.uncloaked) {
            a.elapsed += std::min(dt, 0.04f);
            const float t = Clamp01(a.elapsed / std::max(0.05f, a.duration));

            // Trigger physical Dock icon jump right as the window lands into its icon!
            if (!a.bounced && (a.kind == AnimKind::Minimize || a.kind == AnimKind::Close) && t >= 0.78f) {
                a.bounced = true;
                if (on_dock_bounce) on_dock_bounce(a.hwnd, a.dock_cx_px, 1.05f);
            }

            if (a.elapsed >= a.duration) {
                a.elapsed = a.duration;
                a.uncloaked = true;
                if (!a.bounced && (a.kind == AnimKind::Minimize || a.kind == AnimKind::Close)) {
                    a.bounced = true;
                    if (on_dock_bounce) on_dock_bounce(a.hwnd, a.dock_cx_px, 1.05f);
                }
                if (a.cloaked) {
                    UncloakWindow(a.hwnd);
                    a.hold_frames = 2;
                } else {
                    a.hold_frames = 0;
                }
            }
            ++it;
        } else {
            if (a.hold_frames > 0) {
                --a.hold_frames;
                ++it;
            } else {
                it = anims_.erase(it);
            }
        }
    }

    if (anims_.empty()) {
        if (!hidden_.empty()) UncloakAll();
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

ID2D1Bitmap1* WindowFX::EnsureIconBitmap(ID2D1DeviceContext5* ctx, Anim& a) {
    if (!a.icon || a.icon->width <= 0 || a.icon->color.empty()) return nullptr;
    const uint64_t gen = GpuContext::Get().Generation();
    if (!a.icon_bitmap || a.generation != gen) {
        a.icon_bitmap.Reset();
        const auto props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(a.icon->width), static_cast<UINT32>(a.icon->height)),
                          a.icon->color.data(), static_cast<UINT32>(a.icon->width) * 4, props, &a.icon_bitmap);
    }
    return a.icon_bitmap.Get();
}

void WindowFX::DrawCardRect(Painter& p, ID2D1Bitmap1* bmp, D2D1_RECT_F r, float radius, float alpha, float glow,
                            bool shadow, bool glass_rim) {
    if (r.right - r.left < 2.0f || r.bottom - r.top < 2.0f || alpha <= 0.01f) return;
    const ColorRgba accent = (macos_mode_ || glass_rim)
        ? (dark_ ? ColorRgba{0.04f, 0.52f, 1.0f, 1.0f} : ColorRgba{0.0f, 0.48f, 1.0f, 1.0f})
        : colors_.primary;
    p.PushOpacity(Clamp01(alpha));
    if (shadow && radius > 1.0f) {
        p.Shadow(r, radius, ColorRgba{0.0f, 0.0f, 0.0f, glass_rim ? 0.38f : 0.32f}, glass_rim ? 16.0f : 12.0f, 6.0f);
    }
    if (bmp) {
        if (radius > 0.5f) {
            p.PushRoundMask(r, radius);
            p.DrawBitmap(bmp, r, 1.0f);
            p.PopLayer();
        } else {
            p.DrawBitmap(bmp, r, 1.0f);
        }
    } else {
        p.FillRoundRect(r, radius, colors_.layer1.WithAlpha(0.88f));
    }
    if (glass_rim) {
        p.StrokeRoundRect(Inset(r, 0.75f, 0.75f), radius,
                          ColorRgba{1.0f, 1.0f, 1.0f, Clamp01(0.16f + glow * (dark_ ? 0.34f : 0.58f))}, 1.25f);
    } else if (glow > 0.01f) {
        p.StrokeRoundRect(Inset(r, 1.0f, 1.0f), radius, accent.WithAlpha(Clamp01(glow * 0.75f)), 2.2f);
        p.StrokeRoundRect(Inset(r, 2.5f, 2.5f), std::max(0.0f, radius - 1.5f),
                          ColorRgba{1.0f, 1.0f, 1.0f, Clamp01(glow * (dark_ ? 0.28f : 0.50f))}, 1.0f);
    }
    p.PopLayer();
}

void WindowFX::DrawAndroidMorph(Painter& p, Anim& a, ID2D1Bitmap1* bmp, ID2D1Bitmap1* icon_bmp, float t, bool closing) {
    // Authentic Android 15 / Pixel / HyperOS app-to-icon morph:
    // Smooth arc + squircle radius morph + crossfade between window content and real app icon + tonal landing ring.
    const float e = closing ? EaseAndroidClose(t) : EaseEmphasizedOut(t);
    const D2D1_RECT_F win_r = closing ? a.from : a.to;
    const D2D1_RECT_F icon_r = closing ? a.to : a.from;

    D2D1_RECT_F cur = LerpRect(a.from, a.to, e);
    // Gentle upward arc in the middle of travel so it feels genuinely spring-driven, never linear!
    const float arc = std::sin(Clamp01(e) * 3.14159f) * (closing ? -18.0f : -22.0f);
    cur.top += arc;
    cur.bottom += arc;

    const float cur_w = std::max(1.0f, cur.right - cur.left);
    const float cur_h = std::max(1.0f, cur.bottom - cur.top);
    const float icon_rad = std::min(cur_w, cur_h) * 0.30f;
    const float radius = closing ? Lerp(12.0f, icon_rad, SmoothStep(Clamp01(t / 0.78f)))
                                 : Lerp(icon_rad, 10.0f, SmoothStep(Clamp01(t / 0.75f)));

    // Crossfade weights: window pixels vs app icon squircle pill.
    const float icon_mix = closing ? SmoothStep(Clamp01((t - 0.52f) / 0.36f))
                                   : (1.0f - SmoothStep(Clamp01(t / 0.40f)));
    const float win_mix = 1.0f - icon_mix * 0.92f;
    const float outer_alpha = closing ? (1.0f - SmoothStep(Clamp01((t - 0.80f) / 0.20f)))
                                      : (a.cloaked ? SmoothStep(Clamp01(t / 0.14f)) : SmoothStep(Clamp01(t / 0.18f)));

    // Subtle expanding M3E landing ripple on the Dock icon when closing lands!
    if (closing && t > 0.72f) {
        const float rt = Clamp01((t - 0.72f) / 0.28f);
        const float cx = (icon_r.left + icon_r.right) * 0.5f;
        const float cy = (icon_r.top + icon_r.bottom) * 0.5f;
        const float ring_r = Lerp(18.0f, 36.0f, EaseOutCubic(rt));
        p.StrokeRoundRect(D2D1::RectF(cx - ring_r, cy - ring_r, cx + ring_r, cy + ring_r), ring_r,
                          colors_.primary.WithAlpha((1.0f - rt) * 0.55f), 2.2f);
    }

    if (outer_alpha <= 0.01f || cur_w < 2.0f || cur_h < 2.0f) return;

    p.PushOpacity(Clamp01(outer_alpha));
    p.Shadow(cur, radius, ColorRgba{0.0f, 0.0f, 0.0f, 0.30f * (1.0f - icon_mix * 0.5f)}, 14.0f, 5.0f);
    p.PushRoundMask(cur, radius);

    // Base adaptive squircle surface (visible during icon phase)
    p.FillRect(cur, colors_.layer1);

    // Window screenshot smoothly fading in/out
    if (bmp && win_mix > 0.01f) {
        p.Ctx()->DrawBitmap(bmp, cur, Clamp01(win_mix), D2D1_INTERPOLATION_MODE_LINEAR);
    }

    // Crisp app icon centered inside the morphing squircle!
    if (icon_mix > 0.02f) {
        p.FillRect(cur, colors_.secondary_container.WithAlpha(icon_mix * 0.75f));
        const float ic_side = std::clamp(std::min(cur_w, cur_h) * 0.68f, 18.0f, 76.0f);
        const float cx = (cur.left + cur.right) * 0.5f;
        const float cy = (cur.top + cur.bottom) * 0.5f;
        const D2D1_RECT_F ir = D2D1::RectF(cx - ic_side * 0.5f, cy - ic_side * 0.5f, cx + ic_side * 0.5f, cy + ic_side * 0.5f);
        if (icon_bmp) {
            p.Ctx()->DrawBitmap(icon_bmp, ir, Clamp01(icon_mix), D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
        } else {
            p.Icon(L"apps", cx, cy, ic_side * 0.65f, colors_.on_secondary_container.WithAlpha(icon_mix));
        }
    }

    p.PopLayer();  // PopRoundMask

    // Subtle M3E tonal outline fading out before handoff
    const float rim = closing ? (0.45f * std::sin(t * 3.14159f)) : (0.55f * (1.0f - SmoothStep(Clamp01((t - 0.25f) / 0.75f))));
    if (rim > 0.02f) {
        p.StrokeRoundRect(Inset(cur, 1.0f, 1.0f), radius, colors_.primary.WithAlpha(rim), 2.0f);
    }
    p.PopLayer();  // PopOpacity
    (void)win_r;
}

void WindowFX::DrawMacOsGenie(Painter& p, Anim& a, ID2D1Bitmap1* bmp, float t, bool reverse) {
    // Polished macOS Quartz Genie (72 strips): authentic S-funnel neck + dynamic shadow + specular sheen + Dock pulse.
    const float progress = reverse ? (1.0f - Clamp01(t)) : Clamp01(t);
    const D2D1_RECT_F src = reverse ? a.to : a.from;
    const D2D1_RECT_F dst = reverse ? a.from : a.to;

    // Two smoothly overlapping macOS phases: funnel pinch (0..0.46) and fluid slide (0.10..1.0).
    const float pinch = SmoothStep(Clamp01(progress / 0.46f));
    const float slide = SmoothStep(Clamp01((progress - 0.10f) / 0.90f));
    const float top_y = Lerp(src.top, dst.top, std::pow(slide, 1.48f));
    const float bot_y = Lerp(src.bottom, dst.bottom, std::pow(slide, 0.62f));

    const float alpha = reverse
        ? (a.cloaked ? SmoothStep(Clamp01(t / 0.12f))
                     : (t < 0.78f ? SmoothStep(t / 0.16f) : 1.0f - SmoothStep((t - 0.78f) / 0.22f)))
        : (1.0f - 0.88f * std::pow(slide, 2.5f));
    if (alpha <= 0.01f || bot_y - top_y < 2.0f) return;

    // Soft glass glow at the target Dock icon while the window streams into/out of it.
    const float icon_cx = (dst.left + dst.right) * 0.5f;
    const float icon_cy = (dst.top + dst.bottom) * 0.5f;
    const float pulse = std::sin(progress * 3.14159f);
    if (pulse > 0.04f) {
        p.FillCircle(icon_cx, icon_cy, 18.0f + 13.0f * pulse, ColorRgba{1.0f, 1.0f, 1.0f, (dark_ ? 0.18f : 0.28f) * pulse});
    }

    if (!bmp) {
        const D2D1_RECT_F cur = LerpRect(src, dst, slide);
        DrawCardRect(p, nullptr, cur, 12.0f, alpha, 0.45f * (1.0f - slide), true, true);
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
        const float y1 = Lerp(top_y, bot_y, v1) + 0.85f;
        const float ym = (y0 + y1) * 0.5f;
        const float u = Clamp01((ym - src.top) / span_y);
        // Classic macOS sine-cubic funnel curvature
        const float s_curve = 0.5f - 0.5f * std::cos(u * 3.14159265f);
        const float w = Clamp01(pinch * s_curve + slide * 0.22f);
        const float x0 = Lerp(src.left, dst.left, w);
        const float x1 = Lerp(src.right, dst.right, w);
        if (x1 - x0 < 1.0f || y1 - y0 < 0.5f) continue;

        const D2D1_RECT_F s_rect = D2D1::RectF(0.0f, v0 * bh, bw, v1 * bh);
        const D2D1_RECT_F d_rect = D2D1::RectF(x0, y0, x1, y1);
        ctx->DrawBitmap(bmp, d_rect, Clamp01(alpha), D2D1_INTERPOLATION_MODE_LINEAR, s_rect);

        // Subtle sliding liquid-glass specular sheen along the funnel curve
        const float sheen_dist = std::fabs(v0 - (0.15f + 0.70f * progress));
        if (sheen_dist < 0.09f) {
            const float sheen = (1.0f - sheen_dist / 0.09f) * 0.14f * alpha * pulse;
            p.FillRect(d_rect, ColorRgba{1.0f, 1.0f, 1.0f, sheen});
        }
    }
}

void WindowFX::OnRender(ID2D1DeviceContext5* ctx, float, float) {
    if (anims_.empty()) return;
    Painter p(ctx);

    for (Anim& a : anims_) {
        const float t = Clamp01(a.elapsed / std::max(0.05f, a.duration));
        ID2D1Bitmap1* bmp = EnsureBitmap(ctx, a);
        const float glow_fade = 1.0f - SmoothStep(Clamp01((t - 0.15f) / 0.85f));

        if (a.kind == AnimKind::Minimize || a.kind == AnimKind::Close) {
            if (a.style == Style::Android) {
                DrawAndroidMorph(p, a, bmp, EnsureIconBitmap(ctx, a), t, true);
            } else if (a.style == Style::MacOs) {
                DrawMacOsGenie(p, a, bmp, t, false);
            } else if (a.style == Style::M3E) {
                const float e = EaseInOutCubic(t);
                const D2D1_RECT_F cur = LerpRect(a.from, a.to, e);
                DrawCardRect(p, bmp, cur, Lerp(10.0f, 22.0f, e), 1.0f - std::pow(t, 1.9f), 0.60f * std::sin(t * 3.14159f));
            } else {
                const float e = EaseOutExpo(t);
                const D2D1_RECT_F cur = ScaleRectAroundCenter(a.from, Lerp(1.0f, 0.72f, e), Lerp(1.0f, 0.72f, e), e * 92.0f);
                DrawCardRect(p, bmp, cur, 12.0f, 1.0f - e, 0.80f * (1.0f - e));
            }
        } else if (a.kind == AnimKind::Unminimize) {
            if (a.style == Style::Android) {
                DrawAndroidMorph(p, a, bmp, EnsureIconBitmap(ctx, a), t, false);
            } else if (a.style == Style::MacOs) {
                DrawMacOsGenie(p, a, bmp, t, true);
            } else if (a.style == Style::M3E) {
                const float e = EaseOutBack(t, 0.35f);
                const D2D1_RECT_F cur = LerpRect(a.from, a.to, e);
                const float alpha = a.cloaked ? SmoothStep(Clamp01(t / 0.16f))
                                              : (t < 0.72f ? SmoothStep(t / 0.16f) : 1.0f - SmoothStep((t - 0.72f) / 0.28f));
                DrawCardRect(p, bmp, cur, Lerp(22.0f, 8.0f, t), alpha, 0.65f * glow_fade);
            } else {
                const float e = EaseOutExpo(t);
                const D2D1_RECT_F cur = ScaleRectAroundCenter(a.to, Lerp(0.78f, 1.0f, e), Lerp(0.78f, 1.0f, e), (1.0f - e) * 72.0f);
                const float alpha = a.cloaked ? SmoothStep(Clamp01(t / 0.15f)) : (1.0f - SmoothStep(Clamp01((t - 0.55f) / 0.45f)));
                DrawCardRect(p, bmp, cur, 10.0f, alpha, 0.85f * glow_fade);
            }
        } else if (a.kind == AnimKind::Maximize || a.kind == AnimKind::Restore) {
            const bool is_mac = (a.style == Style::MacOs);
            const float e = (a.style == Style::Hypr) ? EaseOutExpo(t)
                          : (a.style == Style::M3E)  ? EaseOutBack(t, 0.18f)
                          : is_mac                   ? EaseOutQuint(t)
                                                     : EaseEmphasizedOut(t);
            const D2D1_RECT_F cur = LerpRect(a.from, a.to, e);
            const float alpha = a.cloaked ? 1.0f : (1.0f - SmoothStep(Clamp01((t - 0.35f) / 0.65f))) * 0.78f;
            const float rad = (a.kind == AnimKind::Maximize) ? Lerp(12.0f, 0.0f, t) : Lerp(0.0f, 12.0f, t);
            DrawCardRect(p, bmp, cur, rad, alpha, glow_fade * 0.72f, a.kind == AnimKind::Restore, is_mac);
        } else {
            // AnimKind::Open
            if (a.style == Style::Android) {
                DrawAndroidMorph(p, a, bmp, EnsureIconBitmap(ctx, a), t, false);
            } else if (a.style == Style::MacOs) {
                // Authentic macOS Sequoia sheet/glass zoom: zero artificial overshoot, crisp specular rim!
                const float e = EaseOutQuint(t);
                const float sc = Lerp(0.87f, 1.0f, e);
                const float dy = (1.0f - e) * 14.0f;
                const D2D1_RECT_F cur = ScaleRectAroundCenter(a.to, sc, sc, dy);
                const float alpha = a.cloaked ? SmoothStep(Clamp01(t / 0.18f)) : (1.0f - SmoothStep(Clamp01((t - 0.32f) / 0.68f))) * 0.82f;
                DrawCardRect(p, bmp, cur, 12.0f, alpha, glow_fade * 0.80f, true, true);
            } else {
                const float e = (a.style == Style::M3E) ? EaseOutBack(t, 0.62f) : EaseOutExpo(t);
                const float start_scale = (a.style == Style::Hypr) ? 0.82f : 0.88f;
                const float dy = (a.style == Style::Hypr) ? (1.0f - Clamp01(e)) * 38.0f : (1.0f - Clamp01(e)) * 12.0f;
                const float sc = Lerp(start_scale, 1.0f, e);
                const D2D1_RECT_F cur = ScaleRectAroundCenter(a.to, sc, sc, dy);
                const float alpha = a.cloaked ? SmoothStep(Clamp01(t / 0.20f)) : (1.0f - SmoothStep(Clamp01((t - 0.32f) / 0.68f))) * 0.82f;
                DrawCardRect(p, bmp, cur, 10.0f, alpha, glow_fade * 0.72f, true, false);
            }
        }
    }
}

} // namespace loom::shell
