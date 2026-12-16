#include "widgets.h"
#include "settings.h"

#include "loom/core/json.h"
#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/sys/secrets.h"
#include "loom/sys/system_info.h"
#include "tones.h"

#define SECURITY_WIN32
#include <security.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <shobjidl.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cwctype>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;
using loom::core::Json;
using loom::core::JsonQuote;

namespace {

constexpr float kMargin = WidgetWindow::kMargin;
constexpr UINT_PTR kClockTimer = 1, kMusicTimer = 2, kPhotoTimer = 3, kTimerTick = 4;
const UINT kCustomizeMsg = RegisterWindowMessageW(L"LoomDesktop.Customize");

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float Center(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }
float MidX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }

const char* TypeName(WidgetType t) {
    switch (t) {
        case WidgetType::Clock: return "clock";
        case WidgetType::Photo: return "photo";
        case WidgetType::Resources: return "resources";
        case WidgetType::Music: return "music";
        case WidgetType::Weather: return "weather";
        case WidgetType::Calendar: return "calendar";
        case WidgetType::Profile: return "profile";
        case WidgetType::Timer: return "timer";
    }
    return "clock";
}

int StyleCount(WidgetType t) {
    switch (t) {
        case WidgetType::Clock: return 13;
        case WidgetType::Photo: return 3;
        case WidgetType::Resources: return 2;
        case WidgetType::Music: return 3;
        case WidgetType::Weather: return 3;
        case WidgetType::Calendar: return 1;
        case WidgetType::Profile: return 2;
        case WidgetType::Timer: return 1;
    }
    return 1;
}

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

/// The top-level window that holds the desktop icons (Progman, or the WorkerW that took them).
HWND DesktopHost() {
    HWND found = nullptr;
    EnumWindows(
        [](HWND w, LPARAM lp) -> BOOL {
            if (FindWindowExW(w, nullptr, L"SHELLDLL_DefView", nullptr)) {
                *reinterpret_cast<HWND*>(lp) = w;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found ? found : FindWindowW(L"Progman", nullptr);
}

std::wstring ExePath() {
    wchar_t path[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    return path;
}

} // namespace

// ======================================================================================
// WidgetWindow

WidgetWindow::WidgetWindow(DesktopWidgets& owner, WidgetConfig cfg) : config(std::move(cfg)), owner_(owner) {}

bool WidgetWindow::Init(UINT dpi) {
    WindowOptions opts;
    opts.topmost = false;
    opts.no_activate = true;
    if (!Create(L"LoomDesktop Widget", 0, 0, 1, 1, dpi, opts)) return false;
    if (config.type == WidgetType::Photo) ReloadPhoto();
    if (config.type == WidgetType::Profile) LoadProfile();
    Place();
    Show();
    owner_.PinToDesktop(Hwnd());
    UpdateTimer();
    return true;
}

D2D1_SIZE_F WidgetWindow::ContentSize() const {
    const bool lyrics = owner_.LyricsEnabled();
    switch (config.type) {
        case WidgetType::Clock: {
            static const D2D1_SIZE_F sizes[] = {
                {400, 190},  // 0: Digital
                {270, 300},  // 1: Pixel Stacked
                {250, 296},  // 2: M3 Cookie Analog
                {236, 280},  // 3: Minimal Analog
                {390, 178},  // 4: Nothing Dot Matrix (Doto)
                {410, 196},  // 5: LMO Albert Split
                {410, 184},  // 6: crDroid Audiowide Cyber
                {290, 300},  // 7: LMO Cabin Sketch
                {360, 216},  // 8: LMO Editorial Serif (Playfair)
                {380, 182},  // 9: LMO Special Elite Typewriter
                {760, 330},  // 10: HyperOS giant (condensed digits, vertical date)
                {470, 600},  // 11: HyperOS stacked (hours over minutes)
                {760, 360},  // 12: HyperOS outline
            };
            return sizes[std::clamp(config.style, 0, 12)];
        }
        case WidgetType::Photo:
            return config.style == 2 ? D2D1::SizeF(360, 240) : D2D1::SizeF(240, 240);
        case WidgetType::Resources:
            return config.style == 1 ? D2D1::SizeF(320, 176) : D2D1::SizeF(360, 156);
        case WidgetType::Weather: {
            static const D2D1_SIZE_F sizes[] = {{300, 150}, {360, 276}, {360, 250}};
            return sizes[std::clamp(config.style, 0, 2)];
        }
        case WidgetType::Calendar:
            return D2D1::SizeF(330, 318);
        case WidgetType::Profile:
            return config.style == 1 ? D2D1::SizeF(220, 256) : D2D1::SizeF(400, 172);
        case WidgetType::Timer:
            return D2D1::SizeF(340, 236);
        case WidgetType::Music:
            if (config.style == 2) return D2D1::SizeF(290, lyrics ? 452 : 410);
            return config.style == 1 ? D2D1::SizeF(300, lyrics ? 500 : 440) : D2D1::SizeF(420, lyrics ? 244 : 180);
    }
    return D2D1::SizeF(200, 200);
}

void WidgetWindow::Place() {
    const float s = DpiScale();
    const D2D1_SIZE_F size = ContentSize();
    const int m = static_cast<int>(std::lround(kMargin * s));
    const int w = static_cast<int>(std::ceil(size.width * config.scale * s)) + m * 2;
    const int h = static_cast<int>(std::ceil(size.height * config.scale * s)) + m * 2;
    const RECT work = WorkArea();
    if (config.x == INT_MIN) {
        // New: top right of the screen, clear of the desktop icons on the left.
        config.x = work.right - (w - m) - static_cast<int>(60 * s);
        config.y = work.top + static_cast<int>(70 * s);
    }
    // Keep at least part of it on screen (the resolution may have changed).
    // Whole on screen (a wider style, or a smaller resolution, never leaves it hanging off an edge).
    config.x = std::max(static_cast<int>(work.left), std::min(config.x, static_cast<int>(work.right) - (w - 2 * m)));
    config.y = std::max(static_cast<int>(work.top), std::min(config.y, static_cast<int>(work.bottom) - (h - 2 * m)));
    SetBounds(config.x - m, config.y - m, w, h);
}

void WidgetWindow::SetEditing(bool editing) {
    editing_ = editing;
    edit_reveal_.SetTarget(editing ? 1.0f : 0.0f);
    // While arranging they float over the apps; afterwards they go back above the desktop.
    SetWindowPos(Hwnd(), editing ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!editing) owner_.EnsureAboveDesktop();
    RequestFrame();
}

void WidgetWindow::ReloadPhoto() {
    photo_.reset();
    photo_bitmaps_.clear();
    photo_frame_ = 0;
    if (!config.path.empty()) photo_ = sys::DecodeAnimation(config.path, 900, 900, 300);
    UpdateTimer();
    RequestFrame();
}

void WidgetWindow::UpdateTimer() {
    switch (config.type) {
        case WidgetType::Clock: {
            const bool has_seconds = config.style == 2 || config.style == 3 || config.style == 4 || config.style == 6 || config.style == 9;
            if (has_seconds) {
                SetTimer(Hwnd(), kClockTimer, 1000, nullptr);
            } else {
                SYSTEMTIME now{};
                GetLocalTime(&now);
                SetTimer(Hwnd(), kClockTimer, (60 - now.wSecond) * 1000 - now.wMilliseconds + 20, nullptr);
            }
            break;
        }
        case WidgetType::Music:
            if (owner_.Media().playing) SetTimer(Hwnd(), kMusicTimer, 250, nullptr);
            else KillTimer(Hwnd(), kMusicTimer);
            break;
        case WidgetType::Timer:
            if (timer_running_) SetTimer(Hwnd(), kTimerTick, 250, nullptr);
            else KillTimer(Hwnd(), kTimerTick);
            break;
        case WidgetType::Calendar:
        case WidgetType::Profile: {
            // Calendar: today moves at midnight; profile: the "up for" time, once a minute.
            SYSTEMTIME now{};
            GetLocalTime(&now);
            const UINT to_midnight = ((23 - now.wHour) * 3600 + (59 - now.wMinute) * 60 + (60 - now.wSecond)) * 1000u + 500u;
            SetTimer(Hwnd(), kClockTimer, config.type == WidgetType::Calendar ? to_midnight : 60000u, nullptr);
            break;
        }
        case WidgetType::Photo:
            if (photo_ && photo_->frames.size() > 1) {
                SetTimer(Hwnd(), kPhotoTimer, static_cast<UINT>(photo_->delays_ms[photo_frame_]), nullptr);
            } else {
                KillTimer(Hwnd(), kPhotoTimer);
            }
            break;
        default:
            break;
    }
}

void WidgetWindow::OnTimer(UINT_PTR id) {
    if (id == kPhotoTimer && photo_ && !photo_->frames.empty()) photo_frame_ = (photo_frame_ + 1) % photo_->frames.size();
    if (id == kClockTimer && config.type == WidgetType::Profile) LoadProfile();
    if (id == kClockTimer || id == kPhotoTimer) UpdateTimer();
    if (id == kTimerTick && timer_running_ && TimerRemainingMs() <= 0) TimerFinished();
    RequestFrame();
}

bool WidgetWindow::OnTick(float dt) {
    return edit_reveal_.Step(dt);
}

bool WidgetWindow::OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    if (msg == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_MINIMIZE) {
        result = 0;
        return true;
    }
    if (msg == WM_WINDOWPOSCHANGING && !editing_) {
        // Stay on the desktop: whatever raises the window, it goes back just above the icons.
        // Skip overriding Z-order while DesktopWidgets::ReassertDesktopZOrder() is positioning the stack.
        auto* pos = reinterpret_cast<WINDOWPOS*>(lp);
        if (!(pos->flags & SWP_NOZORDER) && !owner_.IsOwnWidget(pos->hwndInsertAfter)) {
            const HWND host = DesktopHost();
            HWND above = host ? GetWindow(host, GW_HWNDPREV) : nullptr;
            while (above && owner_.IsOwnWidget(above)) above = GetWindow(above, GW_HWNDPREV);
            if (!host) {
                pos->flags |= SWP_NOZORDER;
            } else if (!above || (GetWindowLongPtrW(above, GWL_EXSTYLE) & WS_EX_TOPMOST)) {
                pos->hwndInsertAfter = HWND_TOP;
            } else {
                pos->hwndInsertAfter = above;
            }
        }
    }
    if (msg == WM_DISPLAYCHANGE || msg == WM_DPICHANGED) Place();
    // A new wallpaper (Windows' settings, Loom's carousel) or resolution: a new depth scene.
    if ((msg == WM_SETTINGCHANGE && wp == SPI_SETDESKWALLPAPER) || msg == WM_DISPLAYCHANGE) owner_.RefreshDepth(false);
    return false;
}

SIZE WidgetWindow::ContentPixels() const {
    const float s = DpiScale();
    const D2D1_SIZE_F size = ContentSize();
    return SIZE{static_cast<LONG>(std::ceil(size.width * config.scale * s)), static_cast<LONG>(std::ceil(size.height * config.scale * s))};
}

void WidgetWindow::DrawDepthLayer(ID2D1DeviceContext5* ctx) {
    if (!owner_.DepthOn() || dragging_ || resizing_) return;
    const auto scene = owner_.DepthScene();
    if (!scene) return;
    RECT wr{};
    if (!GetWindowRect(Hwnd(), &wr)) return;
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    RECT area = wr;
    OffsetRect(&area, -mi.rcMonitor.left, -mi.rcMonitor.top);
    // Same scene, place, cover and GPU device: the layer is still good.
    uint64_t key = 1469598103934665603ull;
    const auto mix = [&key](uint64_t v) { key = (key ^ v) * 1099511628211ull; };
    mix(scene->stamp), mix(reinterpret_cast<uintptr_t>(scene.get())), mix(static_cast<uint64_t>(owner_.DepthCover() * 1000.0f));
    mix(static_cast<uint32_t>(area.left)), mix(static_cast<uint32_t>(area.top)), mix(static_cast<uint32_t>(area.right)),
        mix(static_cast<uint32_t>(area.bottom));
    const uint64_t gen = GpuContext::Get().Generation();
    if (key != depth_key_ || gen != depth_generation_) {
        depth_key_ = key;
        depth_generation_ = gen;
        depth_bitmap_.Reset();
        const sys::depth::Layer layer = sys::depth::ForegroundLayer(*scene, area, owner_.DepthCover());
        if (layer.covered > 0.0005f) {
            const int lw = layer.area.right - layer.area.left, lh = layer.area.bottom - layer.area.top;
            const auto props =
                D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(lw), static_cast<UINT32>(lh)), layer.pixels.data(), static_cast<UINT32>(lw) * 4,
                              props, &depth_bitmap_);
            depth_area_ = layer.area;
            OffsetRect(&depth_area_, -area.left, -area.top);
        }
    }
    if (!depth_bitmap_) return;
    const float s = DpiScale();
    const D2D1_RECT_F dest = D2D1::RectF(depth_area_.left / s, depth_area_.top / s, depth_area_.right / s, depth_area_.bottom / s);
    ctx->DrawBitmap(depth_bitmap_.Get(), dest, 1.0f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
}

// ---------------------------------------------------------------------------------------------
// Depth effect (owner side)

namespace {
constexpr UINT kMsgDepthReady = WM_APP + 1;
constexpr UINT kMsgModelProgress = WM_APP + 2;
constexpr UINT kMsgModelDone = WM_APP + 3;
constexpr UINT_PTR kDepthCheckTimer = 1;
/// ReplaceAll(): the new widgets load a moment later, once the bar and the dock have moved.
constexpr UINT_PTR kReloadTimer = 2;
constexpr UINT kReloadDelayMs = 900;
/// Parallax: a look at the pointer every 250 ms, every 33 ms while it moves.
constexpr UINT_PTR kParallaxTimer = 3;
constexpr UINT kParallaxIdleMs = 250, kParallaxMoveMs = 33;
constexpr float kParallaxMax = 9.0f;  // DIP, under the widget margin (22)

/// The desktop (or Loom itself) is in front, so the desktop clocks can be seen.
bool DesktopInFront() {
    const HWND fg = GetForegroundWindow();
    if (!fg) return true;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId()) return true;
    wchar_t cls[32]{};
    GetClassNameW(fg, cls, 32);
    return wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0;
}
}  // namespace

bool DesktopWidgets::HasBigClock() const {
    for (const auto& w : widgets_) {
        if (w->config.type == WidgetType::Clock && w->config.style >= 10) return true;
    }
    return false;
}

bool DesktopWidgets::HasClock() const {
    for (const auto& w : widgets_) {
        if (w->config.type == WidgetType::Clock) return true;
    }
    return false;
}

void DesktopWidgets::EnsureDepthSink() {
    if (depth_sink_) return;
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DepthSinkProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"LoomDesktop.DepthSink";
    RegisterClassExW(&wc);
    depth_sink_ = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, this);
    // The wallpaper may also change without a broadcast (slideshows): a cheap look every 30 s.
    if (depth_sink_) SetTimer(depth_sink_, kDepthCheckTimer, 30000, nullptr);
}

LRESULT CALLBACK DesktopWidgets::DepthSinkProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    }
    auto* self = reinterpret_cast<DesktopWidgets*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    switch (msg) {
        case kMsgDepthReady: {
            if (self->depth_thread_.joinable()) self->depth_thread_.join();
            self->depth_building_ = false;
            {
                std::lock_guard lock(self->depth_mu_);
                if (self->depth_result_) self->depth_scene_ = std::move(self->depth_result_);
            }
            for (auto& w : self->widgets_) {
                if (w->config.type == WidgetType::Clock) w->InvalidateDepth();
            }
            if (self->place_pending_ && self->depth_scene_) {
                WidgetWindow* target = self->place_pending_;
                self->place_pending_ = nullptr;
                for (auto& w : self->widgets_) {
                    if (w.get() == target) self->PlaceClocksInSky(target);  // still there
                }
            }
            if (self->on_depth_status) self->on_depth_status();
            if (self->depth_again_) {
                self->depth_again_ = false;
                self->RefreshDepth(false);
            }
            return 0;
        }
        case kMsgModelProgress:
            self->model_done_ = static_cast<uint64_t>(wp) * 1024;
            if (self->on_depth_status) self->on_depth_status();
            return 0;
        case kMsgModelDone:
            if (self->model_thread_.joinable()) self->model_thread_.join();
            self->model_downloading_ = false;
            if (wp) self->RefreshDepth(true);
            if (self->on_depth_status) self->on_depth_status();
            return 0;
        case WM_TIMER:
            if (wp == kDepthCheckTimer) self->RefreshDepth(false);
            if (wp == kParallaxTimer) self->TickParallax();
            if (wp == kReloadTimer) {
                KillTimer(hwnd, kReloadTimer);
                self->LoadReplacement();
            }
            return 0;
        default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void DesktopWidgets::SetDepth(bool on, int cover_percent) {
    cover_percent = std::clamp(cover_percent, 0, 80);
    if (on == depth_on_ && cover_percent == depth_cover_) return;
    depth_on_ = on;
    depth_cover_ = cover_percent;
    if (on) RefreshDepth(false);
    for (auto& w : widgets_) {
        if (w->config.type == WidgetType::Clock) w->InvalidateDepth();
    }
    if (on_depth_status) on_depth_status();
}

void DesktopWidgets::SetParallax(bool on) {
    if (on == parallax_on_) return;
    parallax_on_ = on;
    EnsureDepthSink();
    if (on) {
        ParallaxTimer(false);
        return;
    }
    if (depth_sink_) KillTimer(depth_sink_, kParallaxTimer);
    parallax_ = {};
    parallax_cursor_ = {INT_MIN, INT_MIN};
    for (auto& w : widgets_) {
        if (w->DepthStyle()) w->RequestFrame();
    }
}

void DesktopWidgets::ParallaxTimer(bool fast) {
    if (!depth_sink_) return;
    if (fast == parallax_fast_ && parallax_cursor_.x != INT_MIN) return;
    parallax_fast_ = fast;
    SetTimer(depth_sink_, kParallaxTimer, fast ? kParallaxMoveMs : kParallaxIdleMs, nullptr);
}

void DesktopWidgets::TickParallax() {
    bool any = false;
    for (const auto& w : widgets_) any = any || (w->DepthStyle() && w->IsVisible());
    // Nothing to move, or the desktop is behind an app: stay put and look again later.
    if (!parallax_on_ || !depth_on_ || !any || !DesktopInFront()) {
        ParallaxTimer(false);
        return;
    }
    POINT pt{};
    GetCursorPos(&pt);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    const float half_w = std::max(1.0f, (mi.rcMonitor.right - mi.rcMonitor.left) * 0.5f);
    const float half_h = std::max(1.0f, (mi.rcMonitor.bottom - mi.rcMonitor.top) * 0.5f);
    const float nx = std::clamp((pt.x - (mi.rcMonitor.left + half_w)) / half_w, -1.0f, 1.0f);
    const float ny = std::clamp((pt.y - (mi.rcMonitor.top + half_h)) / half_h, -1.0f, 1.0f);
    // Far things move against the eye: the clock drifts opposite to the pointer.
    const D2D1_POINT_2F target{-nx * kParallaxMax, -ny * kParallaxMax * 0.6f};
    const D2D1_POINT_2F next{parallax_.x + (target.x - parallax_.x) * 0.22f, parallax_.y + (target.y - parallax_.y) * 0.22f};
    const bool moving = std::fabs(next.x - parallax_.x) > 0.03f || std::fabs(next.y - parallax_.y) > 0.03f;
    parallax_cursor_ = pt;
    if (moving) {
        parallax_ = next;
        for (auto& w : widgets_) {
            if (w->DepthStyle()) w->RequestFrame();
        }
    }
    ParallaxTimer(moving);
}

void DesktopWidgets::RefreshDepth(bool force) {
    if (!depth_on_ || !HasClock()) return;
    EnsureDepthSink();
    if (depth_building_) {
        depth_again_ = depth_again_ || force;
        return;
    }
    const uint64_t stamp = sys::depth::CurrentStamp();
    const bool ai_now = sys::depth::ModelReady();
    if (!force && depth_scene_ && stamp == depth_stamp_ && depth_scene_->ai == ai_now) return;
    depth_stamp_ = stamp;
    depth_building_ = true;
    if (depth_thread_.joinable()) depth_thread_.join();
    const HWND sink = depth_sink_;
    depth_thread_ = std::thread([this, sink] {
        const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        auto scene = sys::depth::BuildScene(&depth_cancel_);
        {
            std::lock_guard lock(depth_mu_);
            depth_result_ = std::move(scene);
        }
        if (SUCCEEDED(co)) CoUninitialize();
        PostMessageW(sink, kMsgDepthReady, 0, 0);
    });
    if (on_depth_status) on_depth_status();
}

void DesktopWidgets::DownloadDepthModel() {
    if (model_downloading_ || sys::depth::ModelReady()) {
        RefreshDepth(true);
        return;
    }
    EnsureDepthSink();
    if (model_thread_.joinable()) model_thread_.join();
    model_downloading_ = true;
    model_done_ = 0;
    depth_error_.clear();
    const HWND sink = depth_sink_;
    model_thread_ = std::thread([this, sink] {
        std::wstring error;
        const bool ok = sys::depth::DownloadModel(
            [sink](uint64_t done, uint64_t) { PostMessageW(sink, kMsgModelProgress, static_cast<WPARAM>(done / 1024), 0); }, &depth_cancel_,
            &error);
        if (!ok) {
            std::lock_guard lock(depth_mu_);
            depth_error_ = error;
            loom::core::LogWarn(L"Depth model download failed: " + error);
        }
        PostMessageW(sink, kMsgModelDone, ok ? 1 : 0, 0);
    });
    if (on_depth_status) on_depth_status();
}

bool DesktopWidgets::PlaceClocksInSky(WidgetWindow* only) {
    const auto scene = depth_scene_;
    if (!scene) return false;
    WidgetWindow* w = only;
    if (!w) {
        LONG best = 0;
        for (auto& c : widgets_) {
            if (!c->DepthStyle()) continue;
            const SIZE size = c->ContentPixels();
            if (size.cx * size.cy > best) best = size.cx * size.cy, w = c.get();
        }
    }
    if (!w) return false;
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    const SIZE size = w->ContentPixels();
    POINT at{};
    if (!sys::depth::SuggestPlace(*scene, size.cx, size.cy, std::max(0.15f, DepthCover()), &at)) return false;
    // Below Loom's bar: the work area starts there.
    w->config.x = mi.rcMonitor.left + at.x;
    w->config.y = std::max<int>(mi.rcWork.top + 8, mi.rcMonitor.top + at.y);
    w->Place();
    w->InvalidateDepth();
    Save();
    return true;
}

void DesktopWidgets::AddDepthClock() {
    graveyard_.clear();
    WidgetConfig c;
    c.type = WidgetType::Clock;
    c.style = 10;
    auto w = std::make_unique<WidgetWindow>(*this, std::move(c));
    if (!w->Init(dpi_)) return;
    if (editing_) w->SetEditing(true);
    WidgetWindow* added = w.get();
    widgets_.push_back(std::move(w));
    Save();
    if (!depth_on_) return;
    if (depth_scene_ && !depth_building_) {
        PlaceClocksInSky(added);
    } else {
        place_pending_ = added;
        RefreshDepth(false);
    }
}

std::wstring DesktopWidgets::DepthStatus() const {
    const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    if (!depth_on_) return es ? L"Desactivado" : L"Off";
    if (model_downloading_) {
        const int pct = static_cast<int>(model_done_ * 100 / 27258801ull);
        return (es ? L"Descargando la IA de profundidad… " : L"Downloading the depth AI… ") + std::to_wstring(std::min(pct, 100)) + L" %";
    }
    if (!HasClock()) return es ? L"Añade un reloj al escritorio para verlo" : L"Add a clock to the desktop to see it";
    if (depth_building_) return es ? L"Analizando el fondo de pantalla…" : L"Analyzing the wallpaper…";
    std::wstring error;
    {
        std::lock_guard lock(const_cast<std::mutex&>(depth_mu_));
        error = depth_error_;
    }
    if (!error.empty()) return (es ? L"No se pudo descargar la IA: " : L"Could not download the AI: ") + error;
    if (!depth_scene_) return es ? L"No se pudo leer el fondo de pantalla" : L"Could not read the wallpaper";
    if (depth_scene_->ai) return es ? L"IA local: el reloj queda detrás de lo cercano del fondo" : L"Local AI: the clock sits behind what is near";
    return es ? L"Sin IA: detrás del paisaje bajo el cielo (descarga la IA para fotos con personas, animales u objetos)"
              : L"Without AI: behind the landscape under the sky (download the AI for people, animals or objects)";
}

WidgetWindow::Hot WidgetWindow::HitTest(float x, float y) const {
    for (auto it = hots_.rbegin(); it != hots_.rend(); ++it) {
        if (Contains(it->rect, x, y)) return it->id;
    }
    return Hot::None;
}

void WidgetWindow::OnPointerMove(float x, float y) {
    if (resizing_) {
        // Diagonal drag on the corner handle: the content keeps its shape, from 60 % to 200 %.
        POINT pt;
        GetCursorPos(&pt);
        const int dx = pt.x - drag_start_.x, dy = pt.y - drag_start_.y;
        const D2D1_SIZE_F size = ContentSize();
        const float aspect = size.width / std::max(1.0f, size.height);
        const float grow = std::max(static_cast<float>(dx), static_cast<float>(dy) * aspect);
        const float scale = std::clamp(resize_scale_ * (resize_width_px_ + grow) / std::max(1, resize_width_px_), 0.6f, 2.0f);
        if (std::abs(scale - config.scale) > 0.004f) {
            config.scale = std::round(scale * 100.0f) / 100.0f;
            Place();
            RequestFrame();
        }
        return;
    }
    if (dragging_) {
        POINT pt;
        GetCursorPos(&pt);
        int nx = origin_.x + pt.x - drag_start_.x;
        int ny = origin_.y + pt.y - drag_start_.y;
        if (owner_.WidgetGrid()) {
            const int m = static_cast<int>(std::lround(kMargin * DpiScale()));
            const int grid = std::max(8, static_cast<int>(std::lround(24.0f * DpiScale())));
            const int cx = static_cast<int>(std::lround(static_cast<double>(nx + m) / grid)) * grid;
            const int cy = static_cast<int>(std::lround(static_cast<double>(ny + m) / grid)) * grid;
            nx = cx - m;
            ny = cy - m;
        }
        SetWindowPos(Hwnd(), nullptr, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }
    const Hot h = HitTest(x, y);
    if (h != hover_) {
        hover_ = h;
        RequestFrame();
    }
}

void WidgetWindow::OnPointerLeave() {
    if (hover_ != Hot::None) {
        hover_ = Hot::None;
        RequestFrame();
    }
}

void WidgetWindow::OnPointerDown(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    pressed_ = HitTest(x, y);
    if (editing_ && pressed_ == Hot::Resize) {
        resizing_ = true;
        GetCursorPos(&drag_start_);
        resize_scale_ = config.scale;
        resize_width_px_ = static_cast<int>(std::lround(ContentSize().width * config.scale * DpiScale()));
        SetCapture(Hwnd());
        return;
    }
    if (editing_ && pressed_ == Hot::Body) {
        dragging_ = true;
        GetCursorPos(&drag_start_);
        RECT r;
        GetWindowRect(Hwnd(), &r);
        origin_ = POINT{r.left, r.top};
        SetCapture(Hwnd());
    }
}

void WidgetWindow::OnPointerUp(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    if (resizing_) {
        resizing_ = false;
        pressed_ = Hot::None;
        ReleaseCapture();
        owner_.Save();
        RequestFrame();
        return;
    }
    if (dragging_) {
        dragging_ = false;
        ReleaseCapture();
        RECT r;
        GetWindowRect(Hwnd(), &r);
        const int m = static_cast<int>(std::lround(kMargin * DpiScale()));
        if (owner_.WidgetGrid()) {
            const int grid = std::max(8, static_cast<int>(std::lround(24.0f * DpiScale())));
            // Snap the content's corner cleanly to the 24-DIP alignment grid.
            config.x = static_cast<int>(std::lround(static_cast<double>(r.left + m) / grid)) * grid;
            config.y = static_cast<int>(std::lround(static_cast<double>(r.top + m) / grid)) * grid;
        } else {
            config.x = r.left + m;
            config.y = r.top + m;
        }
        Place();
        owner_.Save();
        return;
    }
    const Hot h = HitTest(x, y);
    const Hot pressed = pressed_;
    pressed_ = Hot::None;
    if (h != pressed) return;
    switch (h) {
        case Hot::Remove:
            owner_.Remove(this);
            return;
        case Hot::Style:
            config.style = (config.style + 1) % StyleCount(config.type);
            Place();
            UpdateTimer();
            owner_.Save();
            break;
        case Hot::Photo: {
            std::wstring path;
            if (owner_.PickPhoto(Hwnd(), path)) {
                config.path = path;
                ReloadPhoto();
                owner_.Save();
            }
            break;
        }
        case Hot::TimerStart:
        case Hot::TimerReset:
        case Hot::TimerMinus:
        case Hot::TimerPlus:
        case Hot::TimerAuto:
        case Hot::TimerSync:
            TimerPress(h);
            break;
        case Hot::CalPrev: --cal_offset_; break;
        case Hot::CalNext: ++cal_offset_; break;
        case Hot::CalToday: cal_offset_ = 0; break;
        case Hot::Prev: owner_.services().media.Previous(); break;
        case Hot::Play: owner_.services().media.TogglePlayPause(); break;
        case Hot::Next: owner_.services().media.Next(); break;
        default: break;
    }
    RequestFrame();
}

ID2D1Bitmap1* WidgetWindow::Bitmap(ID2D1DeviceContext5* ctx, Microsoft::WRL::ComPtr<ID2D1Bitmap1>& slot, const void* key,
                                   const void*& slot_key, uint64_t& slot_gen, int w, int h, const uint8_t* pixels) {
    const uint64_t gen = GpuContext::Get().Generation();
    if (slot && slot_key == key && slot_gen == gen) return slot.Get();
    slot.Reset();
    slot_key = key;
    slot_gen = gen;
    if (!pixels || w <= 0 || h <= 0) return nullptr;
    const auto props =
        D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(w), static_cast<UINT32>(h)), pixels, static_cast<UINT32>(w) * 4, props, &slot);
    return slot.Get();
}

void WidgetWindow::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    hots_.clear();
    (void)w;
    (void)h;
    // The content is laid out at its natural size and scaled around its corner.
    const D2D1_SIZE_F size = ContentSize();
    const D2D1_RECT_F r = D2D1::RectF(kMargin, kMargin, kMargin + size.width, kMargin + size.height);
    D2D1_MATRIX_3X2_F old;
    ctx->GetTransform(&old);
    ctx->SetTransform(D2D1::Matrix3x2F::Scale(config.scale, config.scale, D2D1::Point2F(kMargin, kMargin)) * old);
    hot_scaled_ = true;
    // Parallax: the clock (digits and date) drifts; the depth layer drawn over it stays still.
    const D2D1_POINT_2F drift = DepthStyle() && owner_.DepthOn() && !editing_ ? owner_.ParallaxOffset() : D2D1_POINT_2F{};
    if (drift.x != 0.0f || drift.y != 0.0f) {
        ctx->SetTransform(D2D1::Matrix3x2F::Scale(config.scale, config.scale, D2D1::Point2F(kMargin, kMargin)) *
                          D2D1::Matrix3x2F::Translation(drift.x, drift.y) * old);
    }
    if (editing_) AddHot(r, Hot::Body);
    switch (config.type) {
        case WidgetType::Clock: DrawClock(p, r); break;
        case WidgetType::Photo: DrawPhoto(p, r); break;
        case WidgetType::Resources: DrawResources(p, r); break;
        case WidgetType::Music: DrawMusic(p, r); break;
        case WidgetType::Weather: DrawWeather(p, r); break;
        case WidgetType::Calendar: DrawCalendar(p, r); break;
        case WidgetType::Profile: DrawProfile(p, r); break;
        case WidgetType::Timer: DrawTimer(p, r); break;
    }
    hot_scaled_ = false;
    ctx->SetTransform(old);
    if (DepthStyle()) {
        DrawDepthLayer(ctx);
        if (config.style >= 10) {
            ctx->SetTransform(D2D1::Matrix3x2F::Scale(config.scale, config.scale, D2D1::Point2F(kMargin, kMargin)) *
                              D2D1::Matrix3x2F::Translation(drift.x, drift.y) * old);
            DrawBigClock(p, r, config.style, true);
            ctx->SetTransform(old);
        }
    }
    const D2D1_RECT_F outer = D2D1::RectF(kMargin, kMargin, kMargin + size.width * config.scale, kMargin + size.height * config.scale);
    if (edit_reveal_.value > 0.01f) DrawEditChrome(p, outer);
}

void WidgetWindow::DrawEditChrome(Painter& p, D2D1_RECT_F r) {
    const iis::Colors& c = owner_.Colors();
    p.PushOpacity(std::clamp(edit_reveal_.value, 0.0f, 1.0f));
    p.StrokeRoundRect(Inset(r, -6.0f, -6.0f), 22.0f, c.primary, 2.0f);
    struct Btn {
        Hot id;
        const wchar_t* icon;
        float cx;
        ColorRgba bg, fg;
    };
    std::vector<Btn> buttons = {{Hot::Remove, L"close", r.right, c.error, c.on_error}, {Hot::Style, L"palette", r.left, c.primary, c.on_primary}};
    if (config.type == WidgetType::Photo) buttons.push_back({Hot::Photo, L"image", r.left + 34.0f, c.primary, c.on_primary});
    for (const Btn& b : buttons) {
        const D2D1_RECT_F br = D2D1::RectF(b.cx - 15.0f, r.top - 15.0f, b.cx + 15.0f, r.top + 15.0f);
        p.Shadow(br, 15.0f, ColorRgba{0, 0, 0, 0.3f}, 4.0f, 1.0f);
        p.FillCircle(b.cx, r.top, 15.0f, hover_ == b.id ? b.bg.Mix(b.fg, 0.85f) : b.bg);
        p.Icon(b.icon, b.cx, r.top, 18.0f, b.fg);
        if (editing_) AddHot(br, b.id);
    }
    // Resize handle on the bottom-right corner, as a window's.
    {
        const float cx = r.right, cy = r.bottom;
        const D2D1_RECT_F br = D2D1::RectF(cx - 15.0f, cy - 15.0f, cx + 15.0f, cy + 15.0f);
        p.Shadow(br, 15.0f, ColorRgba{0, 0, 0, 0.3f}, 4.0f, 1.0f);
        p.FillCircle(cx, cy, 15.0f, hover_ == Hot::Resize || resizing_ ? c.primary.Mix(c.on_primary, 0.85f) : c.primary);
        p.Icon(L"open_in_full", cx, cy, 16.0f, c.on_primary);
        if (editing_) AddHot(br, Hot::Resize);
        if (resizing_) {
            const std::wstring pct = std::to_wstring(std::lround(config.scale * 100.0f)) + L"%";
            const D2D1_RECT_F tag = D2D1::RectF(cx - 92.0f, cy - 13.0f, cx - 22.0f, cy + 13.0f);
            p.FillRoundRect(tag, 13.0f, c.tooltip);
            p.Text(pct, tag, c.on_tooltip, Font(13.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        }
    }
    p.PopLayer();
}

// ---- Pomodoro (Ambxst's): work and break phases, +/-1 min, auto-continue, pause the music on breaks

WidgetWindow::TimerConfig WidgetWindow::ReadTimerConfig() const {
    TimerConfig t;
    int v[4] = {25, 5, 0, 0};
    swscanf_s(config.path.c_str(), L"%d;%d;%d;%d", &v[0], &v[1], &v[2], &v[3]);
    t.work_min = std::clamp(v[0], 1, 180);
    t.break_min = std::clamp(v[1], 1, 60);
    t.auto_next = v[2] != 0;
    t.sync_media = v[3] != 0;
    return t;
}

void WidgetWindow::WriteTimerConfig(const TimerConfig& t) {
    config.path = std::to_wstring(t.work_min) + L";" + std::to_wstring(t.break_min) + L";" + (t.auto_next ? L"1" : L"0") + L";" +
                  (t.sync_media ? L"1" : L"0");
    owner_.Save();
}

int WidgetWindow::TimerRemainingMs() const {
    if (timer_running_) {
        const ULONGLONG now = GetTickCount64();
        return timer_end_ > now ? static_cast<int>(timer_end_ - now) : 0;
    }
    if (timer_left_ms_ >= 0) return timer_left_ms_;
    const TimerConfig t = ReadTimerConfig();
    return (timer_work_ ? t.work_min : t.break_min) * 60000 + timer_extra_ms_;
}

void WidgetWindow::TimerPress(Hot id) {
    TimerConfig t = ReadTimerConfig();
    const sys::MediaState& media = owner_.Media();
    switch (id) {
        case Hot::TimerStart:
            if (timer_running_) {
                timer_left_ms_ = TimerRemainingMs();
                timer_running_ = false;
            } else {
                timer_end_ = GetTickCount64() + static_cast<ULONGLONG>(TimerRemainingMs());
                timer_running_ = true;
                if (t.sync_media && timer_work_ && media.has_session && !media.playing) owner_.services().media.TogglePlayPause();
            }
            break;
        case Hot::TimerReset:
            timer_running_ = false;
            timer_work_ = true;
            timer_left_ms_ = -1;
            timer_extra_ms_ = 0;
            timer_rounds_ = 0;
            break;
        case Hot::TimerMinus:
        case Hot::TimerPlus: {
            const int delta = id == Hot::TimerPlus ? 60000 : -60000;
            const int left = TimerRemainingMs();
            const int next = std::clamp(left + delta, 1000, 180 * 60000);
            timer_extra_ms_ += next - left;
            if (timer_running_) timer_end_ = GetTickCount64() + static_cast<ULONGLONG>(next);
            else timer_left_ms_ = next;
            break;
        }
        case Hot::TimerAuto:
            t.auto_next = !t.auto_next;
            WriteTimerConfig(t);
            break;
        case Hot::TimerSync:
            t.sync_media = !t.sync_media;
            WriteTimerConfig(t);
            break;
        default:
            break;
    }
    UpdateTimer();
    RequestFrame();
}

void WidgetWindow::TimerFinished() {
    const TimerConfig t = ReadTimerConfig();
    PreviewSound(TonePath(timer_work_ ? "bell" : "arpeggio"));
    if (timer_work_) ++timer_rounds_;
    timer_work_ = !timer_work_;
    timer_extra_ms_ = 0;
    timer_left_ms_ = -1;
    const sys::MediaState& media = owner_.Media();
    if (t.sync_media && media.has_session && media.playing == !timer_work_) owner_.services().media.TogglePlayPause();
    if (t.auto_next) {
        timer_end_ = GetTickCount64() + static_cast<ULONGLONG>((timer_work_ ? t.work_min : t.break_min) * 60000);
        timer_running_ = true;
    } else {
        timer_running_ = false;
    }
    UpdateTimer();
}

// ---- profile: the account picture, name and the wallpaper as a banner (Noctalia's card)

void WidgetWindow::LoadProfile() {
    const sys::UserPicture pic = sys::GetUserPicture();
    if (pic.path != avatar_path_ || !avatar_) {
        avatar_path_ = pic.path;
        avatar_custom_ = pic.custom;
        avatar_ = pic.path.empty() ? nullptr : sys::DecodeAnimation(pic.path, 320, 320, 1);
        avatar_bitmap_.Reset();
    }
    wchar_t buf[256]{};
    ULONG n = 256;
    user_name_ = GetUserNameExW(NameDisplay, buf, &n) && buf[0] ? buf : L"";
    DWORD m = 256;
    std::wstring login = GetUserNameW(buf, &m) ? buf : L"";
    if (user_name_.empty()) user_name_ = login;
    DWORD c = 256;
    wchar_t host[256]{};
    if (GetComputerNameExW(ComputerNameDnsHostname, host, &c)) login += L"@" + std::wstring(host);
    user_login_ = login;
    wchar_t wall[MAX_PATH * 2]{};
    if (!SystemParametersInfoW(SPI_GETDESKWALLPAPER, static_cast<UINT>(std::size(wall)), wall, 0)) wall[0] = 0;
    if (wall != wallpaper_path_) {
        wallpaper_path_ = wall;
        wallpaper_ = wall[0] ? sys::DecodeAnimation(wall, 800, 450, 1) : nullptr;
        wallpaper_bitmap_.Reset();
    }
}

// ======================================================================================
// DesktopWidgets

namespace {
DesktopWidgets* g_desktop_widgets = nullptr;
bool g_reasserting_widgets = false;

void CALLBACK OnDesktopMinimizeEvent(HWINEVENTHOOK, DWORD, HWND, LONG id_object, LONG, DWORD, DWORD) {
    if (id_object != OBJID_WINDOW || g_reasserting_widgets || !g_desktop_widgets) return;
    g_desktop_widgets->EnsureAboveDesktop();
}
} // namespace

DesktopWidgets::DesktopWidgets(Services& services) : services_(services) {}

DesktopWidgets::~DesktopWidgets() {
    depth_cancel_ = true;
    if (depth_thread_.joinable()) depth_thread_.join();
    if (model_thread_.joinable()) model_thread_.join();
    if (depth_sink_) {
        DestroyWindow(depth_sink_);
        depth_sink_ = nullptr;
    }
    if (reorder_hook_) {
        UnhookWinEvent(reorder_hook_);
        reorder_hook_ = nullptr;
    }
    if (g_desktop_widgets == this) g_desktop_widgets = nullptr;
    widgets_.clear();
    graveyard_.clear();
}

bool DesktopWidgets::Init(const iis::Colors& colors, bool dark) {
    colors_ = colors;
    dark_ = dark;
    dpi_ = PrimaryDpi();
    grid_ = std::make_unique<WidgetGridOverlay>(*this);
    grid_->Init(dpi_);
    editor_ = std::make_unique<WidgetEditor>(*this);
    if (!editor_->Init(dpi_)) return false;
    g_desktop_widgets = this;
    // Fires only on window minimize/restore (including Win+D, Win+M, and ToggleDesktop) — 0% idle CPU.
    reorder_hook_ = SetWinEventHook(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND, nullptr,
                                    OnDesktopMinimizeEvent, 0, 0, WINEVENT_OUTOFCONTEXT);
    Load();
    return true;
}

void DesktopWidgets::SetWidgetShadow(int level) {
    const int next = std::clamp(level, 0, 3);
    if (next == widget_shadow_) return;
    widget_shadow_ = next;
    RedrawAll();
}

void DesktopWidgets::SetClockLook(int tone, int font) {
    tone = std::clamp(tone, 0, 2), font = std::clamp(font, 0, kClockFontCount - 1);
    if (tone == clock_tone_ && font == clock_font_) return;
    clock_tone_ = tone, clock_font_ = font;
    for (auto& w : widgets_) {
        if (w->config.type == WidgetType::Clock && w->config.style >= 10) w->RequestFrame();
    }
}

void DesktopWidgets::SetWidgetGrid(bool on) {
    if (on == widget_grid_) return;
    widget_grid_ = on;
    if (editing_ && grid_) {
        if (widget_grid_) grid_->ShowGrid();
        else grid_->HideGrid();
    }
    if (editor_ && editor_->IsVisible()) editor_->RequestFrame();
}

void DesktopWidgets::RedrawAll() {
    for (auto& w : widgets_) w->Redraw();
    if (grid_ && grid_->IsVisible()) grid_->RequestFrame();
    if (editor_ && editor_->IsVisible()) editor_->RequestFrame();
}

void DesktopWidgets::Load() {
    const std::wstring path = sys::LoomDataPath(L"widgets.json");
    std::vector<WidgetConfig> configs;
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        // First run: ii's background clock, top right.
        WidgetConfig clock;
        clock.type = WidgetType::Clock;
        clock.style = 2;
        clock.x = clock.y = INT_MIN;
        configs.push_back(clock);
    } else {
        const Json list = Json::Parse(core::ToUtf8(sys::ReadTextFile(path)));
        for (const Json& item : list.items()) {
            WidgetConfig c;
            const std::string type = item["type"].str();
            bool known = false;
            for (int t = 0; t < kWidgetTypes; ++t) {
                if (type == TypeName(static_cast<WidgetType>(t))) {
                    c.type = static_cast<WidgetType>(t);
                    known = true;
                }
            }
            if (!known) continue;
            c.x = static_cast<int>(item["x"].num(INT_MIN));
            c.y = static_cast<int>(item["y"].num(INT_MIN));
            c.style = std::clamp(static_cast<int>(item["style"].num(0)), 0, StyleCount(c.type) - 1);
            c.path = item["path"].wstr();
            c.scale = std::clamp(static_cast<float>(item["scale"].num(1.0)), 0.6f, 2.0f);
            configs.push_back(std::move(c));
        }
    }
    for (WidgetConfig& c : configs) {
        auto w = std::make_unique<WidgetWindow>(*this, std::move(c));
        if (w->Init(dpi_)) widgets_.push_back(std::move(w));
    }
    Save();
    RefreshWeather();
}

void DesktopWidgets::ReplaceAll(const std::string& widgets_json) {
    if (editing_) CloseEditor();
    place_pending_ = nullptr;
    graveyard_.clear();
    // Called from Settings, never from a widget's own handler: the windows can go now.
    widgets_.clear();
    replacement_ = widgets_json;
    // A profile may move the bar or the dock to another edge. Explorer updates the work area a
    // moment later, and widgets placed now would be pushed off the edge the dock is leaving.
    EnsureDepthSink();
    if (!depth_sink_ || !SetTimer(depth_sink_, kReloadTimer, kReloadDelayMs, nullptr)) LoadReplacement();
}

void DesktopWidgets::LoadReplacement() {
    if (!replacement_) return;
    widgets_.clear();
    sys::WriteTextFile(sys::LoomDataPath(L"widgets.json"), core::FromUtf8(*replacement_));
    replacement_.reset();
    Load();
    RefreshDepth(false);
}

void DesktopWidgets::Save() const {
    if (replacement_) return;  // ReplaceAll() writes the new file when it loads it
    sys::WriteTextFile(sys::LoomDataPath(L"widgets.json"), core::FromUtf8(FileText()));
}

std::string DesktopWidgets::FileText() const {
    std::string json = "[";
    for (size_t i = 0; i < widgets_.size(); ++i) {
        const WidgetConfig& c = widgets_[i]->config;
        if (i) json += ",";
        json += "\n  {\"type\":\"" + std::string(TypeName(c.type)) + "\",\"x\":" + std::to_string(c.x) + ",\"y\":" + std::to_string(c.y) +
                ",\"style\":" + std::to_string(c.style) + ",\"scale\":" + std::to_string(c.scale).substr(0, 4) +
                ",\"path\":" + JsonQuote(c.path) + "}";
    }
    json += "\n]\n";
    return json;
}

void DesktopWidgets::SetColors(const iis::Colors& colors, bool dark) {
    colors_ = colors;
    dark_ = dark;
    for (auto& w : widgets_) w->Redraw();
    if (editor_ && editor_->IsVisible()) editor_->RequestFrame();
}

void DesktopWidgets::SetMedia(const sys::MediaState& media) {
    const bool playing_changed = media.playing != media_.playing;
    media_ = media;
    for (auto& w : widgets_) {
        if (w->config.type != WidgetType::Music) continue;
        if (playing_changed) w->UpdateTimer();
        w->Redraw();
    }
    RequestLyrics();
}

void DesktopWidgets::SetResources(const sys::ResourceState& resources) {
    resources_ = resources;
    for (auto& w : widgets_) {
        if (w->config.type == WidgetType::Resources) w->Redraw();
    }
}

void DesktopWidgets::SetChristmas(bool on) {
    if (on == christmas_) return;
    christmas_ = on;
    for (auto& w : widgets_) w->Redraw();
}

void DesktopWidgets::SetLyricsEnabled(bool enabled) {
    if (enabled == lyrics_enabled_) return;
    lyrics_enabled_ = enabled;
    if (!enabled) {
        lyrics_.reset();
        lyrics_song_.clear();
    }
    for (auto& w : widgets_) {
        if (w->config.type == WidgetType::Music) w->Place();
        w->Redraw();
    }
    RequestLyrics();
}

void DesktopWidgets::RequestLyrics() {
    if (!lyrics_enabled_ || !editor_) return;
    const bool any_music = std::any_of(widgets_.begin(), widgets_.end(), [](const auto& w) { return w->config.type == WidgetType::Music; });
    if (!any_music || !media_.has_session || media_.title.empty()) return;
    const std::wstring song = media_.title + L"\x1f" + media_.artist;
    if (song == lyrics_song_) return;
    lyrics_song_ = song;
    lyrics_.reset();
    lyrics_service_.Request(editor_->Hwnd(), media_.title, media_.artist, media_.album, media_.duration_s,
                            [this, song](std::shared_ptr<const Lyrics> l) {
                                if (song != lyrics_song_) return;  // the song changed meanwhile
                                lyrics_ = std::move(l);
                                for (auto& w : widgets_) {
                                    if (w->config.type == WidgetType::Music) w->Redraw();
                                }
                            });
}

bool DesktopWidgets::IsOwnWidget(HWND hwnd) const {
    if (!hwnd) return false;
    for (const auto& w : widgets_) {
        if (w->Hwnd() == hwnd) return true;
    }
    return false;
}

void DesktopWidgets::PinToDesktop(HWND hwnd) const {
    if (!hwnd || !IsWindow(hwnd)) return;
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    const HWND host = DesktopHost();
    if (!host) return;
    HWND above = GetWindow(host, GW_HWNDPREV);
    while (above && IsOwnWidget(above)) above = GetWindow(above, GW_HWNDPREV);
    const HWND insert_after = (!above || (GetWindowLongPtrW(above, GWL_EXSTYLE) & WS_EX_TOPMOST)) ? HWND_TOP : above;
    SetWindowPos(hwnd, insert_after, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

void DesktopWidgets::ReassertDesktopZOrder() const {
    if (editing_ || g_reasserting_widgets || widgets_.empty()) return;
    const HWND host = DesktopHost();
    if (!host) return;
    g_reasserting_widgets = true;
    HWND above = GetWindow(host, GW_HWNDPREV);
    while (above && IsOwnWidget(above)) above = GetWindow(above, GW_HWNDPREV);
    HWND insert_after = (!above || (GetWindowLongPtrW(above, GWL_EXSTYLE) & WS_EX_TOPMOST)) ? HWND_TOP : above;
    for (const auto& w : widgets_) {
        HWND wh = w->Hwnd();
        if (!wh || !IsWindow(wh)) continue;
        if (IsIconic(wh)) ShowWindow(wh, SW_SHOWNOACTIVATE);
        SetWindowPos(wh, insert_after, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        insert_after = wh;
    }
    g_reasserting_widgets = false;
}

void DesktopWidgets::EnsureAboveDesktop() {
    if (editing_) return;
    ReassertDesktopZOrder();
    if (editor_ && editor_->Hwnd()) {
        SetTimer(editor_->Hwnd(), 2, 90, nullptr);
        SetTimer(editor_->Hwnd(), 3, 240, nullptr);
    }
}

void DesktopWidgets::OnForeground(const sys::ActiveWindowInfo& info) {
    // "Show desktop" (Win+D) puts the desktop in front: go back above it.
    if (!info.is_desktop || editing_) return;
    EnsureAboveDesktop();
}

void DesktopWidgets::OpenEditor() {
    if (!editing_) {
        editing_ = true;
        if (grid_ && widget_grid_) grid_->ShowGrid();
        for (auto& w : widgets_) w->SetEditing(true);
    }
    if (editor_) editor_->Open();
}

void DesktopWidgets::CloseEditor() {
    if (!editing_) return;
    editing_ = false;
    if (grid_) grid_->HideGrid();
    for (auto& w : widgets_) w->SetEditing(false);
    if (editor_) editor_->Close();
    Save();
}

void DesktopWidgets::Add(WidgetType type, std::wstring path) {
    graveyard_.clear();
    WidgetConfig c;
    c.type = type;
    c.path = std::move(path);
    // In the middle of the screen, a little lower for each one added in a row.
    const RECT work = WorkArea();
    const float s = static_cast<float>(dpi_) / 96.0f;
    const int step = static_cast<int>(28 * s) * static_cast<int>(widgets_.size() % 6);
    c.x = (work.left + work.right) / 2 - static_cast<int>(180 * s) + step;
    c.y = work.top + static_cast<int>(140 * s) + step;
    if (type == WidgetType::Photo) PickPhoto(editor_ ? editor_->Hwnd() : nullptr, c.path);
    auto w = std::make_unique<WidgetWindow>(*this, std::move(c));
    if (!w->Init(dpi_)) return;
    if (editing_) w->SetEditing(true);
    widgets_.push_back(std::move(w));
    Save();
    if (type == WidgetType::Music) RequestLyrics();
    if (type == WidgetType::Weather) RefreshWeather();
}

// ---- weather (Open-Meteo: free, keyless; only coordinates or the typed city are sent)

const WeatherState* DesktopWidgets::Weather(const std::wstring& place) const {
    const auto it = weather_.find(place);
    return it == weather_.end() ? nullptr : &it->second;
}

namespace {

double HourOf(const std::string& iso) {  // "2026-12-07T05:43" -> 5.72
    if (iso.size() < 16) return -1.0;
    return std::atoi(iso.substr(11, 2).c_str()) + std::atoi(iso.substr(14, 2).c_str()) / 60.0;
}

std::wstring DayName(const std::string& iso) {  // "2026-12-07" -> "lun"
    if (iso.size() < 10) return L"";
    SYSTEMTIME st{};
    st.wYear = static_cast<WORD>(std::atoi(iso.substr(0, 4).c_str()));
    st.wMonth = static_cast<WORD>(std::atoi(iso.substr(5, 2).c_str()));
    st.wDay = static_cast<WORD>(std::atoi(iso.substr(8, 2).c_str()));
    wchar_t buf[32]{};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, L"ddd", buf, 32, nullptr);
    std::wstring out = buf;
    while (!out.empty() && out.back() == L'.') out.pop_back();
    if (!out.empty()) out[0] = static_cast<wchar_t>(std::towupper(out[0]));
    return out;
}

WeatherState ParseForecast(const std::string& body) {
    WeatherState w;
    const Json j = Json::Parse(body);
    const Json& cur = j["current"];
    if (cur.IsNull()) {
        w.failed = true;
        return w;
    }
    w.ok = true;
    w.temp = cur["temperature_2m"].num();
    w.feels = cur["apparent_temperature"].num();
    w.humidity = cur["relative_humidity_2m"].num();
    w.wind = cur["wind_speed_10m"].num();
    w.code = static_cast<int>(cur["weather_code"].num());
    w.day = cur["is_day"].num(1) != 0;
    const Json& d = j["daily"];
    if (d["sunrise"].size()) w.sunrise_h = HourOf(d["sunrise"][0].str());
    if (d["sunset"].size()) w.sunset_h = HourOf(d["sunset"][0].str());
    for (size_t i = 0; i < d["time"].size(); ++i) {
        WeatherState::Day day;
        day.name = DayName(d["time"][i].str());
        day.code = static_cast<int>(d["weather_code"][i].num());
        day.hi = d["temperature_2m_max"][i].num();
        day.lo = d["temperature_2m_min"][i].num();
        w.days.push_back(std::move(day));
    }
    return w;
}

} // namespace

void DesktopWidgets::RefreshWeather() {
    if (!editor_) return;
    std::vector<std::wstring> places;
    for (const auto& w : widgets_) {
        if (w->config.type == WidgetType::Weather && !w->config.path.empty() &&
            std::find(places.begin(), places.end(), w->config.path) == places.end()) {
            places.push_back(w->config.path);
        }
    }
    weather_calls_.clear();
    const HWND notify = editor_->Hwnd();
    for (const std::wstring& place : places) {
        const size_t a = place.find(L';'), b = place.find(L';', a == std::wstring::npos ? 0 : a + 1);
        if (a == std::wstring::npos || b == std::wstring::npos) continue;
        sys::HttpRequest req;
        req.url = L"https://api.open-meteo.com/v1/forecast?latitude=" + place.substr(0, a) + L"&longitude=" + place.substr(a + 1, b - a - 1) +
                  L"&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code,is_day"
                  L"&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset&timezone=auto&forecast_days=5";
        weather_calls_.push_back(sys::HttpStart(std::move(req), nullptr, [this, notify, place](sys::HttpResult r) {
            if (r.cancelled) return;
            WeatherState w = r.status == 200 ? ParseForecast(r.body) : WeatherState{};
            if (r.status != 200) w.failed = true;
            DCompWindow::PostUiTask(notify, [this, place, w = std::move(w)]() mutable {
                // A failed refresh keeps the last good forecast.
                if (!w.ok && Weather(place) && Weather(place)->ok) return;
                weather_[place] = std::move(w);
                for (auto& widget : widgets_) {
                    if (widget->config.type == WidgetType::Weather && widget->config.path == place) widget->Redraw();
                }
            });
        }));
    }
}

void DesktopWidgets::AddWeatherFor(const std::wstring& city, std::function<void(const std::wstring&)> done) {
    if (!editor_) return;
    const HWND notify = editor_->Hwnd();
    sys::HttpRequest req;
    req.url = L"https://geocoding-api.open-meteo.com/v1/search?count=1&format=json&language=" + std::wstring(Spanish() ? L"es" : L"en") +
              L"&name=" + sys::UrlEncode(city);
    weather_calls_.push_back(sys::HttpStart(std::move(req), nullptr, [this, notify, done](sys::HttpResult r) {
        if (r.cancelled) return;
        std::wstring path, error;
        if (r.status != 200) {
            error = T(L"No connection to the weather service", L"Sin conexión con el servicio del clima");
        } else {
            const Json doc = Json::Parse(r.body);  // keep the document alive while reading from it
            const Json& hit = doc["results"][0];
            if (hit.IsNull()) {
                error = T(L"City not found", L"No se encontró esa ciudad");
            } else {
                wchar_t coords[64];
                swprintf_s(coords, L"%.4f;%.4f;", hit["latitude"].num(), hit["longitude"].num());
                std::wstring name = hit["name"].wstr();
                const std::wstring region = hit["country"].wstr();
                if (!region.empty()) name += L", " + region;
                path = coords + name;
            }
        }
        DCompWindow::PostUiTask(notify, [this, done, path, error] {
            if (!path.empty()) Add(WidgetType::Weather, path);
            done(error);
        });
    }));
}

void DesktopWidgets::Remove(WidgetWindow* widget) {
    const auto it = std::find_if(widgets_.begin(), widgets_.end(), [&](const auto& w) { return w.get() == widget; });
    if (it == widgets_.end()) return;
    (*it)->Hide();
    if (place_pending_ == widget) place_pending_ = nullptr;
    // Destroyed later: this runs inside the widget's own click handler.
    graveyard_.push_back(std::move(*it));
    widgets_.erase(it);
    Save();
    if (editor_) DCompWindow::PostUiTask(editor_->Hwnd(), [this] { graveyard_.clear(); });
}

bool DesktopWidgets::PickPhoto(HWND owner, std::wstring& path) {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return false;
    const COMDLG_FILTERSPEC types[] = {{T(L"Images", L"Imágenes"), L"*.jpg;*.jpeg;*.png;*.gif;*.webp;*.bmp"}};
    dialog->SetFileTypes(1, types);
    dialog->SetTitle(T(L"Choose a photo", L"Elige una foto"));
    Microsoft::WRL::ComPtr<IShellItem> folder;
    if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_Pictures, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder)))) dialog->SetFolder(folder.Get());
    if (FAILED(dialog->Show(owner))) return false;
    Microsoft::WRL::ComPtr<IShellItem> item;
    PWSTR chosen = nullptr;
    if (FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &chosen)) || !chosen) return false;
    path = chosen;
    CoTaskMemFree(chosen);
    return true;
}

void DesktopWidgets::RegisterDesktopMenu() {
    const std::wstring exe = ExePath();
    const std::wstring key = L"Software\\Classes\\DesktopBackground\\Shell\\LoomDesktop.Customize";
    HKEY k = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS) return;
    const auto set = [&](HKEY h, const wchar_t* name, const std::wstring& value) {
        RegSetValueExW(h, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    };
    set(k, L"MUIVerb", T(L"Customize Loom", L"Personalizar Loom"));
    set(k, L"Icon", L"\"" + exe + L"\",0");
    set(k, L"Position", L"Bottom");
    HKEY cmd = nullptr;
    if (RegCreateKeyExW(k, L"command", 0, nullptr, 0, KEY_WRITE, nullptr, &cmd, nullptr) == ERROR_SUCCESS) {
        set(cmd, nullptr, L"\"" + exe + L"\" --customize");
        RegCloseKey(cmd);
    }
    RegCloseKey(k);
}

void DesktopWidgets::UnregisterDesktopMenu() {
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\DesktopBackground\\Shell\\LoomDesktop.Customize");
}

// ======================================================================================
// WidgetGridOverlay

bool WidgetGridOverlay::Init(UINT dpi) {
    WindowOptions opts;
    opts.click_through = true;
    opts.no_activate = true;
    opts.topmost = true;
    return Create(L"LoomDesktop Widget Grid", 0, 0, 1, 1, dpi, opts);
}

void WidgetGridOverlay::ShowGrid() {
    if (!Hwnd()) return;
    HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    if (GetMonitorInfoW(mon, &mi)) {
        // monitor_h - 1 avoids triggering ABN_FULLSCREENAPP.
        SetBounds(mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                  std::max<LONG>(1, mi.rcMonitor.bottom - mi.rcMonitor.top - 1));
    }
    Show();
    RequestFrame();
}

void WidgetGridOverlay::HideGrid() {
    if (!Hwnd() || !IsVisible()) return;
    Hide();
    ReleaseGpuSurface();
}

void WidgetGridOverlay::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    const iis::Colors& c = owner_.Colors();
    const float step = 24.0f;
    const ColorRgba minor = c.primary.WithAlpha(0.11f);
    const ColorRgba major = c.primary.WithAlpha(0.24f);
    const ColorRgba dot = c.primary.WithAlpha(0.32f);
    for (int ix = 1; ix * step < w; ++ix) {
        const float x = ix * step;
        const bool is_major = (ix % 4) == 0;
        p.FillRect(D2D1::RectF(x, 0.0f, x + 1.0f, h), is_major ? major : minor);
    }
    for (int iy = 1; iy * step < h; ++iy) {
        const float y = iy * step;
        const bool is_major = (iy % 4) == 0;
        p.FillRect(D2D1::RectF(0.0f, y, w, y + 1.0f), is_major ? major : minor);
    }
    for (int ix = 4; ix * step < w; ix += 4) {
        for (int iy = 4; iy * step < h; iy += 4) {
            p.FillCircle(ix * step + 0.5f, iy * step + 0.5f, 2.2f, dot);
        }
    }
}

// ======================================================================================
// WidgetEditor

namespace {
constexpr float kEditorW = 1000.0f;
constexpr float kEditorH = 214.0f;
constexpr float kEditorMargin = 20.0f;
}  // namespace

bool WidgetEditor::Init(UINT dpi) {
    WindowOptions opts;
    opts.no_activate = false;  // takes Esc and the city name
    city_.SetFont(FontSpec{fonts::kMain, iis::font_size::kNormal, 400.0f, -1.0f});
    if (!Create(DesktopWidgets::kEditorTitle, 0, 0, 1, 1, dpi, opts)) return false;
    SetTimer(Hwnd(), 1, 30 * 60 * 1000, nullptr);  // weather refresh (the window lives, hidden, for the session)
    return true;
}

void WidgetEditor::Open() {
    const float s = DpiScale();
    const int w = static_cast<int>(std::ceil((kEditorW + kEditorMargin * 2) * s));
    const int h = static_cast<int>(std::ceil((kEditorH + kEditorMargin * 2) * s));
    const RECT work = WorkArea();
    SetBounds((work.left + work.right - w) / 2, work.bottom - h - static_cast<int>(70 * s), w, h);
    open_ = true;
    reveal_.SetTarget(1.0f);
    ShowActivated();
    RequestFrame();
}

void WidgetEditor::Close() {
    open_ = false;
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

bool WidgetEditor::OnTick(float dt) {
    const bool active = reveal_.Step(dt);
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return active;
}

bool WidgetEditor::OnMessage(UINT msg, WPARAM, LPARAM, LRESULT& result) {
    if (msg == kCustomizeMsg) {
        // A second loom-shell started from the desktop menu ("Personalizar Loom").
        owner_.OpenEditor();
        result = 0;
        return true;
    }
    if (msg == WM_CLOSE) {
        owner_.CloseEditor();
        result = 0;
        return true;
    }
    return false;
}

void WidgetEditor::OnKeyDown(UINT vk) {
    if (city_mode_) {
        if (vk == VK_ESCAPE) {
            city_mode_ = false;
        } else {
            city_.OnKeyDown(vk);
        }
        RequestFrame();
        return;
    }
    if (vk == VK_ESCAPE || vk == VK_RETURN) owner_.CloseEditor();
}

void WidgetEditor::OnChar(wchar_t ch) {
    if (!city_mode_ || ch == 27) return;
    if (city_.OnChar(ch) == TextField::Action::Submit) SubmitCity();
    RequestFrame();
}

void WidgetEditor::AskCity() {
    city_mode_ = true;
    city_error_.clear();
    city_.SetText(L"");
    SetForegroundWindow(Hwnd());
    RequestFrame();
}

void WidgetEditor::SubmitCity() {
    std::wstring city = city_.Text();
    while (!city.empty() && iswspace(city.back())) city.pop_back();
    if (city.empty() || city_busy_) return;
    city_busy_ = true;
    city_error_.clear();
    owner_.AddWeatherFor(city, [this](const std::wstring& error) {
        city_busy_ = false;
        city_error_ = error;
        if (error.empty()) city_mode_ = false;
        RequestFrame();
    });
    RequestFrame();
}

void WidgetEditor::OnTimer(UINT_PTR id) {
    if (id == 1) owner_.RefreshWeather();  // every 30 minutes
    else if (id == 2 || id == 3) {
        KillTimer(Hwnd(), id);
        owner_.ReassertDesktopZOrder();
    }
}

void WidgetEditor::OnPointerMove(float x, float y) {
    int hot = -2;
    for (const auto& [r, id] : hots_) {
        if (Contains(r, x, y)) hot = id;
    }
    if (hot != hover_) {
        hover_ = hot;
        RequestFrame();
    }
}

void WidgetEditor::OnPointerLeave() {
    hover_ = -2;
    RequestFrame();
}

void WidgetEditor::OnPointerUp(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    for (const auto& [r, id] : hots_) {
        if (!Contains(r, x, y)) continue;
        if (id == -1) owner_.CloseEditor();
        else if (id == -5) {
            owner_.SetWidgetGrid(!owner_.WidgetGrid());
            if (owner_.on_prefs_changed) owner_.on_prefs_changed(owner_.WidgetShadow(), owner_.WidgetGrid());
            RequestFrame();
        } else if (id == -6) {
            owner_.SetWidgetShadow((owner_.WidgetShadow() + 1) % 4);
            if (owner_.on_prefs_changed) owner_.on_prefs_changed(owner_.WidgetShadow(), owner_.WidgetGrid());
            RequestFrame();
        } else if (id == -3) SubmitCity();
        else if (id == -4) {
            city_mode_ = false;
            RequestFrame();
        } else if (id == static_cast<int>(WidgetType::Weather)) AskCity();
        else owner_.Add(static_cast<WidgetType>(id));
        return;
    }
}

void WidgetEditor::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    hots_.clear();
    const iis::Colors& c = owner_.Colors();
    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    const float dy = (1.0f - v) * 40.0f;
    const D2D1_RECT_F card = D2D1::RectF(kEditorMargin, kEditorMargin + dy, w - kEditorMargin, h - kEditorMargin + dy);
    p.PushOpacity(v);
    if (owner_.MacOs()) {
        p.GlassPanel(card, 24.0f, c.layer0, owner_.Dark(), 0.90f, true);
    } else {
        p.Shadow(card, 28.0f, ColorRgba{0, 0, 0, 0.45f});
        p.FillRoundRect(card, 28.0f, SurfaceFill(c.layer0));
        p.StrokeRoundRect(card, 28.0f, c.layer0_border, 1.0f);
    }

    p.Icon(L"widgets", card.left + 34.0f, card.top + 34.0f, 24.0f, c.primary);
    p.Text(T(L"Desktop widgets", L"Widgets del escritorio"), D2D1::RectF(card.left + 56.0f, card.top + 16.0f, card.right - 460.0f, card.top + 52.0f),
           c.on_layer0, Font(iis::font_size::kHuge, 600.0f));
    p.Text(T(L"Drag widgets to move · palette changes style · corner resizes · × removes",
             L"Arrastra para mover · paleta cambia estilo · esquina cambia tamaño · × quita"),
           D2D1::RectF(card.left + 24.0f, card.top + 52.0f, card.right - 24.0f, card.top + 76.0f), c.subtext, Font(iis::font_size::kSmall));

    const D2D1_RECT_F done = D2D1::RectF(card.right - 114.0f, card.top + 18.0f, card.right - 20.0f, card.top + 52.0f);
    p.FillRoundRect(done, iis::rounding::kFull, hover_ == -1 ? c.primary.Mix(c.on_primary, 0.88f) : c.primary);
    p.Text(T(L"Done", L"Listo"), done, c.on_primary, Font(iis::font_size::kSmall, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    hots_.push_back({done, -1});

    // Quick toolbar toggles: Snap Grid (id -5) and Shadow Strength (id -6).
    const bool grid_on = owner_.WidgetGrid();
    const D2D1_RECT_F grid_r = D2D1::RectF(done.left - 142.0f, card.top + 18.0f, done.left - 10.0f, card.top + 52.0f);
    p.FillRoundRect(grid_r, iis::rounding::kFull,
                    grid_on ? (hover_ == -5 ? c.secondary_container_hover : c.secondary_container)
                            : (hover_ == -5 ? c.layer1_hover : c.layer1));
    p.Icon(grid_on ? L"grid_on" : L"grid_off", grid_r.left + 20.0f, Center(grid_r), 17.0f,
           grid_on ? c.on_secondary_container : c.subtext);
    p.Text(grid_on ? T(L"Grid: On", L"Rejilla: Sí") : T(L"Grid: Off", L"Rejilla: No"),
           D2D1::RectF(grid_r.left + 32.0f, grid_r.top, grid_r.right - 8.0f, grid_r.bottom),
           grid_on ? c.on_secondary_container : c.on_layer1, Font(12.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    hots_.push_back({grid_r, -5});

    const int sh = std::clamp(owner_.WidgetShadow(), 0, 3);
    const wchar_t* sh_lbl = sh == 0 ? T(L"Shadow: Off", L"Sombra: No")
                          : sh == 1 ? T(L"Shadow: Soft", L"Sombra: Suave")
                          : sh == 2 ? T(L"Shadow: Med", L"Sombra: Media")
                                    : T(L"Shadow: Deep", L"Sombra: Alta");
    const D2D1_RECT_F sh_r = D2D1::RectF(grid_r.left - 156.0f, card.top + 18.0f, grid_r.left - 10.0f, card.top + 52.0f);
    p.FillRoundRect(sh_r, iis::rounding::kFull,
                    sh > 0 ? (hover_ == -6 ? c.secondary_container_hover : c.secondary_container)
                           : (hover_ == -6 ? c.layer1_hover : c.layer1));
    p.Icon(L"contrast", sh_r.left + 20.0f, Center(sh_r), 17.0f, sh > 0 ? c.on_secondary_container : c.subtext);
    p.Text(sh_lbl, D2D1::RectF(sh_r.left + 32.0f, sh_r.top, sh_r.right - 8.0f, sh_r.bottom),
           sh > 0 ? c.on_secondary_container : c.on_layer1, Font(12.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    hots_.push_back({sh_r, -6});

    struct Kind {
        const wchar_t* icon;
        const wchar_t* en;
        const wchar_t* es;
    };
    const Kind kinds[kWidgetTypes] = {{L"schedule", L"Clock", L"Reloj"},
                                      {L"image", L"Photo", L"Foto"},
                                      {L"memory", L"CPU and RAM", L"CPU y RAM"},
                                      {L"music_note", L"Music", L"Música"},
                                      {L"partly_cloudy_day", L"Weather", L"Clima"},
                                      {L"calendar_month", L"Calendar", L"Calendario"},
                                      {L"account_circle", L"Profile", L"Perfil"},
                                      {L"timer", L"Pomodoro", L"Pomodoro"}};
    if (city_mode_) {
        // The weather widget's place: a city name, looked up with Open-Meteo.
        const D2D1_RECT_F row = D2D1::RectF(card.left + 24.0f, card.top + 96.0f, card.right - 24.0f, card.top + 144.0f);
        const D2D1_RECT_F field = D2D1::RectF(row.left, row.top, row.right - 236.0f, row.bottom);
        p.FillRoundRect(field, 16.0f, c.layer1);
        p.StrokeRoundRect(field, 16.0f, c.primary, 2.0f);
        p.Icon(L"location_on", field.left + 24.0f, Center(field), 22.0f, c.primary);
        city_.Render(p, D2D1::RectF(field.left + 44.0f, field.top + 13.0f, field.right - 12.0f, field.bottom - 11.0f), c.on_layer1, c.subtext,
                     c.primary.WithAlpha(0.35f), c.primary, T(L"City (e.g. Bogotá)", L"Ciudad (por ejemplo, Bogotá)"), true);
        const D2D1_RECT_F search = D2D1::RectF(row.right - 226.0f, row.top + 4.0f, row.right - 116.0f, row.bottom - 4.0f);
        const D2D1_RECT_F cancel = D2D1::RectF(row.right - 106.0f, row.top + 4.0f, row.right, row.bottom - 4.0f);
        p.PushOpacity(city_busy_ ? 0.5f : 1.0f);
        p.FillRoundRect(search, iis::rounding::kFull, hover_ == -3 ? c.primary.Mix(c.on_primary, 0.88f) : c.primary);
        p.Text(city_busy_ ? T(L"Looking…", L"Buscando…") : T(L"Add", L"Añadir"), search, c.on_primary, Font(iis::font_size::kSmall, 600.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
        p.PopLayer();
        p.FillRoundRect(cancel, iis::rounding::kFull, hover_ == -4 ? c.layer1_hover : c.layer1);
        p.Text(T(L"Cancel", L"Cancelar"), cancel, c.on_layer1, Font(iis::font_size::kSmall, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        hots_.push_back({search, -3});
        hots_.push_back({cancel, -4});
        p.Text(city_error_.empty() ? std::wstring(T(L"Only the city name and its coordinates go to open-meteo.com",
                                                    L"Solo se envían el nombre de la ciudad y sus coordenadas a open-meteo.com"))
                                   : city_error_,
               D2D1::RectF(row.left + 6.0f, row.bottom + 10.0f, row.right, row.bottom + 32.0f), city_error_.empty() ? c.subtext : c.error,
               Font(iis::font_size::kSmaller));
        p.PopLayer();
        return;
    }
    const float gap = 12.0f;
    const float tw = (card.right - card.left - 48.0f - gap * (kWidgetTypes - 1)) / kWidgetTypes;
    for (int i = 0; i < kWidgetTypes; ++i) {
        const D2D1_RECT_F t = D2D1::RectF(card.left + 24.0f + i * (tw + gap), card.top + 90.0f, card.left + 24.0f + i * (tw + gap) + tw,
                                          card.bottom - 22.0f);
        p.FillRoundRect(t, 20.0f, hover_ == i ? c.layer1_hover : c.layer1);
        p.FillCircle(MidX(t), t.top + 36.0f, 24.0f, c.secondary_container);
        p.Icon(kinds[i].icon, MidX(t), t.top + 36.0f, 26.0f, c.on_secondary_container);
        p.Text(T(kinds[i].en, kinds[i].es), D2D1::RectF(t.left, t.top + 64.0f, t.right, t.top + 86.0f), c.on_layer1,
               Font(iis::font_size::kSmall, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        p.FillCircle(t.right - 16.0f, t.top + 16.0f, 11.0f, c.primary);
        p.Icon(L"add", t.right - 16.0f, t.top + 16.0f, 16.0f, c.on_primary);
        hots_.push_back({t, i});
    }
    p.PopLayer();
}

} // namespace loom::shell
