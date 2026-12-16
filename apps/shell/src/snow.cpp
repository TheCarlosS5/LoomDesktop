#include "snow.h"
#include "shell_layout.h"

#include "loom/m3e/render/painter.h"

#include <dwmapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>

namespace loom::shell {

using namespace loom::m3e;
using Microsoft::WRL::ComPtr;

namespace {

constexpr size_t kFalling = 120;     // flakes in the air
constexpr size_t kFallingMax = 260;  // plus snow shaken off windows
constexpr float kRefresh = 0.35f;    // seconds between window scans
constexpr UINT_PTR kFrameTimer = 1;
constexpr UINT kFrameMs = 33;        // 30 frames a second is plenty for snow (and cheap)
constexpr float kPi = 3.14159265f;
// Sentinel HWND for Loom's own Dock pill ledge (not a real app window).
inline HWND DockSentinel() { return reinterpret_cast<HWND>(static_cast<uintptr_t>(1)); }

struct ScanState {
    std::vector<std::pair<HWND, RECT>>* out;
    DWORD self;
};

BOOL CALLBACK Collect(HWND hwnd, LPARAM lp) {
    auto* st = reinterpret_cast<ScanState*>(lp);
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == st->self) return TRUE;  // Loom's own bar, panels and this layer
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((ex & WS_EX_TOOLWINDOW) && !(ex & WS_EX_APPWINDOW)) return TRUE;
    if (ex & WS_EX_TRANSPARENT) return TRUE;
    BOOL cloaked = FALSE;
    DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked) return TRUE;  // other virtual desktops, suspended Store apps
    wchar_t cls[64]{};
    GetClassNameW(hwnd, cls, 64);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd")) return TRUE;
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r)))) GetWindowRect(hwnd, &r);
    if (r.right - r.left < 120 || r.bottom - r.top < 60) return TRUE;
    st->out->push_back({hwnd, r});
    return TRUE;
}

/// Smooth pseudo-noise in [-1, 1]: a few drifting sine waves (cheap, no tables).
float Flow(float x, float y, float t) {
    return (std::sin(x * 0.0041f + t * 0.31f) + std::sin(y * 0.0057f - t * 0.23f) + std::sin((x + y) * 0.0029f + t * 0.47f)) / 3.0f;
}

D2D1_COLOR_F White(float a) { return D2D1::ColorF(1.0f, 1.0f, 1.0f, a); }

} // namespace

bool Snowfall::Init() {
    WindowOptions opts;
    opts.topmost = true;
    opts.click_through = true;  // never in the way
    const UINT dpi = LoomDpiForMonitor(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY));
    return Create(L"LoomDesktop Snow", 0, 0, 1, 1, dpi, opts);
}

void Snowfall::SetEnabled(bool on) {
    enabled_ = on;
    Apply();
}

void Snowfall::SetSuspended(bool suspended) {
    suspended_ = suspended;
    Apply();
}

void Snowfall::Apply() {
    if (enabled_ && !suspended_) {
        if (!IsVisible()) {
            Place();
            falling_.assign(kFalling, Flake{});
            for (auto& f : falling_) Spawn(f, true);
            caps_.clear();
            ledge_age_ = kRefresh;
            last_step_ = GetTickCount64();
            Show();
            SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            SetTimer(Hwnd(), kFrameTimer, kFrameMs, nullptr);
        }
        RequestFrame();
    } else if (IsVisible()) {
        KillTimer(Hwnd(), kFrameTimer);
        falling_.clear();
        caps_.clear();
        Hide();
        ReleaseGpuSurface();
    }
}

void Snowfall::Place() {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    screen_ = mi.rcMonitor;
    ground_ = mi.rcWork.bottom;
    col_w_ = std::max(2, static_cast<int>(std::lround(3.0f * DpiScale())));
    // One pixel short of the monitor: a topmost window exactly its size counts as a full-screen
    // app for Windows, which would hide the bar and the dock (and this layer).
    SetBounds(screen_.left, screen_.top, screen_.right - screen_.left, screen_.bottom - screen_.top - 1);
}

bool Snowfall::OnMessage(UINT msg, WPARAM, LPARAM, LRESULT&) {
    if ((msg == WM_DISPLAYCHANGE || msg == WM_SETTINGCHANGE) && enabled_ && !suspended_) {
        Place();
        caps_.clear();
    }
    return false;
}

void Snowfall::Spawn(Flake& f, bool anywhere) {
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    const float s = DpiScale();
    f = Flake{};
    const float w = static_cast<float>(screen_.right - screen_.left);
    f.x = static_cast<float>(screen_.left) - w * 0.05f + u(rng_) * w * 1.1f;
    f.y = anywhere ? static_cast<float>(screen_.top) + u(rng_) * static_cast<float>(ground_ - screen_.top)
                   : static_cast<float>(screen_.top) - 8.0f * s;
    const float r = u(rng_);
    f.size = (1.2f + r * r * 3.6f) * s;  // mostly small, a few big ones
    f.vy = (24.0f + u(rng_) * 26.0f) * s;
    f.crystal = f.size > 2.9f * s;
    f.angle = u(rng_) * kPi * 2.0f;
    f.spin = (u(rng_) - 0.5f) * 2.4f;
}

void Snowfall::RefreshLedges() {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    const RECT dock_r = dock_ledge ? dock_ledge() : RECT{};
    const bool has_dock = !IsRectEmpty(&dock_r);
    // When Loom's dock is visible (even pinned), let snowflakes beside the dock fall all the
    // way to the bottom edge of the screen while snowflakes above the dock pile on its pill.
    // With the bar at the bottom (Windows Glass) the dock is up top: the snow lands on the bar.
    const int next_ground = has_dock && !g_flipped ? (mi.rcMonitor.bottom - 1) : mi.rcWork.bottom;
    if (next_ground != ground_) {
        ground_ = next_ground;
        for (auto it = caps_.begin(); it != caps_.end();) {
            if (!it->hwnd) {
                Shake(*it, 0, static_cast<int>(it->h.size()));
                it = caps_.erase(it);
            } else {
                ++it;
            }
        }
    }

    std::vector<std::pair<HWND, RECT>> found;
    ScanState st{&found, GetCurrentProcessId()};
    EnumWindows(Collect, reinterpret_cast<LPARAM>(&st));  // front to back
    ledges_.clear();
    if (has_dock) ledges_.push_back({DockSentinel(), dock_r});
    for (const auto& [h, r] : found) ledges_.push_back({h, r});

    // Heaps on windows that moved, closed or went behind others slide off.
    for (auto it = caps_.begin(); it != caps_.end();) {
        Cap& cap = *it;
        if (!cap.hwnd) {
            ++it;
            continue;
        }
        size_t index = 0;
        const Ledge* l = nullptr;
        for (size_t k = 0; k < ledges_.size(); ++k) {
            if (ledges_[k].hwnd == cap.hwnd) {
                l = &ledges_[k];
                index = k;
            }
        }
        if (!l || !EqualRect(&l->rect, &cap.rect)) {
            Shake(cap, 0, static_cast<int>(cap.h.size()));
            it = caps_.erase(it);
            continue;
        }
        // Columns another window now covers lose their snow.
        for (size_t c = 0; c < cap.h.size(); ++c) {
            const float x = static_cast<float>(cap.rect.left + static_cast<int>(c) * col_w_ + col_w_ / 2);
            const bool shown = Visible(index, x, static_cast<float>(cap.rect.top) + 1.0f);
            if (!shown && cap.shown[c]) Shake(cap, static_cast<int>(c), static_cast<int>(c) + 1);
            cap.shown[c] = shown ? 1 : 0;
        }
        ++it;
    }
}

bool Snowfall::Visible(size_t index, float x, float y) const {
    const POINT pt{static_cast<LONG>(x), static_cast<LONG>(y)};
    for (size_t j = 0; j < index && j < ledges_.size(); ++j) {
        if (PtInRect(&ledges_[j].rect, pt)) return false;
    }
    return true;
}

Snowfall::Cap& Snowfall::CapFor(const Ledge& ledge) {
    for (Cap& c : caps_) {
        if (c.hwnd == ledge.hwnd && EqualRect(&c.rect, &ledge.rect)) return c;
    }
    Cap cap;
    cap.hwnd = ledge.hwnd;
    cap.rect = ledge.rect;
    const size_t cols = static_cast<size_t>(std::max(1, static_cast<int>((ledge.rect.right - ledge.rect.left) / col_w_)));
    cap.h.assign(cols, 0.0f);
    cap.shown.assign(cols, 1);
    caps_.push_back(std::move(cap));
    return caps_.back();
}

void Snowfall::Deposit(Cap& cap, int col, float amount, float max_h) {
    const int n = static_cast<int>(cap.h.size());
    if (col < 0 || col >= n) return;
    // A flake is wider than a column: a small bump, centre and both sides.
    for (int d = -2; d <= 2; ++d) {
        const int c = col + d;
        if (c < 0 || c >= n) continue;
        const float share = d == 0 ? 1.0f : (d == -1 || d == 1) ? 0.6f : 0.25f;
        cap.h[static_cast<size_t>(c)] = std::min(max_h, cap.h[static_cast<size_t>(c)] + amount * share);
    }
    // Snow slides off steep slopes onto the neighbours (a little avalanche).
    const float slope = 1.6f * DpiScale();
    for (int pass = 0; pass < 6; ++pass) {
        bool moved = false;
        for (int c = std::max(0, col - 8); c < std::min(n, col + 9); ++c) {
            float& here = cap.h[static_cast<size_t>(c)];
            for (int d : {-1, 1}) {
                const int nb = c + d;
                if (nb < 0 || nb >= n) {
                    // Over the edge of the window: it just falls.
                    if (here > slope * 2.0f) {
                        here -= slope * 0.5f;
                        moved = true;
                    }
                    continue;
                }
                float& there = cap.h[static_cast<size_t>(nb)];
                if (here - there > slope) {
                    const float give = (here - there - slope) * 0.5f;
                    here -= give;
                    there += give;
                    moved = true;
                }
            }
        }
        if (!moved) break;
    }
}

void Snowfall::Shake(Cap& cap, int from, int to) {
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    for (int c = std::max(0, from); c < std::min(static_cast<int>(cap.h.size()), to); ++c) {
        float& h = cap.h[static_cast<size_t>(c)];
        if (h > 1.5f && falling_.size() < kFallingMax && u(rng_) < 0.35f) {
            Flake f;
            Spawn(f, false);
            f.x = static_cast<float>(cap.rect.left + c * col_w_);
            f.y = static_cast<float>(cap.rect.top) - h;
            f.vy *= 0.5f;
            falling_.push_back(f);
        }
        h = 0.0f;
    }
}

void Snowfall::OnTimer(UINT_PTR id) {
    if (id != kFrameTimer || !enabled_ || suspended_) return;
    const ULONGLONG now = GetTickCount64();
    Step(static_cast<float>(now - last_step_) / 1000.0f);
    last_step_ = now;
    RequestFrame();
}

void Snowfall::Step(float dt) {
    dt = std::min(dt, 0.1f);
    time_ += dt;
    ledge_age_ += dt;
    if (ledge_age_ >= kRefresh) {
        ledge_age_ = 0.0f;
        RefreshLedges();
    }
    const float s = DpiScale();
    const float window_cap = 14.0f * s, ground_cap = 30.0f * s;

    for (size_t i = 0; i < falling_.size();) {
        Flake& f = falling_[i];
        const float y0 = f.y;
        // Drift along a slowly changing flow, a gentle pull downwards.
        const float a = Flow(f.x, f.y, time_) * kPi;
        f.vx += std::cos(a) * 26.0f * s * dt;
        f.vx *= 1.0f - 0.8f * dt;
        f.x += f.vx * dt;
        f.y += (f.vy + std::sin(a) * 6.0f * s) * dt;
        f.angle += f.spin * dt;
        bool landed = false;
        // The first window top it reaches that is really in sight at that point.
        for (size_t k = 0; k < ledges_.size() && !landed; ++k) {
            const RECT& r = ledges_[k].rect;
            if (f.x < static_cast<float>(r.left) || f.x >= static_cast<float>(r.right)) continue;
            const float edge = static_cast<float>(r.top);
            if (edge <= static_cast<float>(screen_.top) + 2.0f) continue;  // at the screen top: nothing to sit on
            const int col = static_cast<int>((f.x - static_cast<float>(r.left)) / static_cast<float>(col_w_));
            const Cap* existing = nullptr;
            for (const Cap& c : caps_) {
                if (c.hwnd == ledges_[k].hwnd && EqualRect(&c.rect, &r)) existing = &c;
            }
            const float surface =
                edge - (existing && col >= 0 && col < static_cast<int>(existing->h.size()) ? existing->h[static_cast<size_t>(col)] : 0.0f);
            if (y0 > surface || f.y < surface) continue;
            if (!Visible(k, f.x, edge + 1.0f)) continue;
            Deposit(CapFor(ledges_[k]), col, f.size * 0.8f, window_cap);
            landed = true;
        }
        if (!landed) {
            // The ground: the bottom of the work area (above the dock or the taskbar).
            Cap* ground = nullptr;
            for (Cap& c : caps_) {
                if (!c.hwnd) ground = &c;
            }
            if (!ground) {
                Cap cap;
                cap.rect = RECT{screen_.left, ground_, screen_.right, ground_ + 1};
                const size_t cols = static_cast<size_t>((screen_.right - screen_.left) / col_w_ + 1);
                cap.h.assign(cols, 0.0f);
                cap.shown.assign(cols, 1);
                caps_.push_back(std::move(cap));
                ground = &caps_.back();
            }
            const int col = static_cast<int>((f.x - static_cast<float>(screen_.left)) / static_cast<float>(col_w_));
            const float surface =
                static_cast<float>(ground_) - (col >= 0 && col < static_cast<int>(ground->h.size()) ? ground->h[static_cast<size_t>(col)] : 0.0f);
            if (f.y >= surface) {
                Deposit(*ground, col, f.size * 0.7f, ground_cap);
                landed = true;
            }
        }
        const bool gone = f.x < static_cast<float>(screen_.left) - 60.0f * s || f.x > static_cast<float>(screen_.right) + 60.0f * s;
        if (landed || gone) {
            if (falling_.size() > kFalling) {
                falling_.erase(falling_.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            Spawn(f, false);
        }
        ++i;
    }
    // Heaps melt slowly (a 10 px heap lasts some three minutes); empty ones go.
    const float melt = 0.045f * s * dt;
    for (Cap& c : caps_) {
        for (float& h : c.h) h = std::max(0.0f, h - melt);
    }
    caps_.erase(std::remove_if(caps_.begin(), caps_.end(),
                               [](const Cap& c) { return std::all_of(c.h.begin(), c.h.end(), [](float h) { return h <= 0.0f; }); }),
                caps_.end());
}

void Snowfall::OnRender(ID2D1DeviceContext5* ctx, float, float) {
    Painter p(ctx);
    const float s = DpiScale();
    const float ox = static_cast<float>(screen_.left), oy = static_cast<float>(screen_.top);
    ComPtr<ID2D1SolidColorBrush> brush;
    ctx->CreateSolidColorBrush(White(0.9f), &brush);
    if (!brush) return;
    ComPtr<ID2D1Factory> factory;
    ctx->GetFactory(&factory);

    // Heaps: a soft white contour over each run of columns still in sight.
    for (const Cap& cap : caps_) {
        const int n = static_cast<int>(cap.h.size());
        int c = 0;
        while (c < n) {
            while (c < n && (cap.h[static_cast<size_t>(c)] < 0.4f || !cap.shown[static_cast<size_t>(c)])) ++c;
            const int start = c;
            while (c < n && cap.h[static_cast<size_t>(c)] >= 0.4f && cap.shown[static_cast<size_t>(c)]) ++c;
            if (c == start) continue;
            ComPtr<ID2D1PathGeometry> geo;
            ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(factory->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) continue;
            const float base = (static_cast<float>(cap.rect.top) - oy) / s + 0.5f;
            auto px = [&](int col) { return (static_cast<float>(cap.rect.left + col * col_w_) - ox) / s; };
            sink->BeginFigure(D2D1::Point2F(px(start), base), D2D1_FIGURE_BEGIN_FILLED);
            for (int k = start; k < c; ++k) {
                // Lightly smoothed with the neighbours so the edge looks soft, not stepped.
                const float hl = cap.h[static_cast<size_t>(std::max(start, k - 1))];
                const float hr = cap.h[static_cast<size_t>(std::min(c - 1, k + 1))];
                const float h = (hl + 2.0f * cap.h[static_cast<size_t>(k)] + hr) * 0.25f;
                sink->AddLine(D2D1::Point2F(px(k) + col_w_ * 0.5f / s, base - h / s));
            }
            sink->AddLine(D2D1::Point2F(px(c), base));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            brush->SetColor(D2D1::ColorF(0.96f, 0.97f, 1.0f, 0.96f));
            ctx->FillGeometry(geo.Get(), brush.Get());
            brush->SetColor(D2D1::ColorF(0.70f, 0.78f, 0.90f, 0.55f));
            ctx->DrawGeometry(geo.Get(), brush.Get(), 0.7f);
        }
    }

    // Falling flakes: dots, and six-armed crystals for the big ones (they spin).
    for (const Flake& f : falling_) {
        const float x = (f.x - ox) / s, y = (f.y - oy) / s, r = f.size / s;
        if (!f.crystal) {
            p.FillCircle(x, y, r, ColorRgba{1.0f, 1.0f, 1.0f, 0.55f + 0.35f * std::min(1.0f, r / 3.0f)});
            continue;
        }
        brush->SetColor(White(0.9f));
        const float arm = r * 1.5f;
        for (int k = 0; k < 3; ++k) {
            const float a = f.angle + static_cast<float>(k) * kPi / 3.0f;
            const float dx = std::cos(a) * arm, dy = std::sin(a) * arm;
            ctx->DrawLine(D2D1::Point2F(x - dx, y - dy), D2D1::Point2F(x + dx, y + dy), brush.Get(), 0.9f);
        }
        for (int k = 0; k < 6; ++k) {
            // Little branches near each tip.
            const float a = f.angle + static_cast<float>(k) * kPi / 3.0f;
            const float bx = x + std::cos(a) * arm * 0.6f, by = y + std::sin(a) * arm * 0.6f;
            for (int sgn : {-1, 1}) {
                const float b = a + static_cast<float>(sgn) * 0.8f;
                ctx->DrawLine(D2D1::Point2F(bx, by), D2D1::Point2F(bx + std::cos(b) * arm * 0.35f, by + std::sin(b) * arm * 0.35f), brush.Get(), 0.7f);
            }
        }
    }
}

} // namespace loom::shell
