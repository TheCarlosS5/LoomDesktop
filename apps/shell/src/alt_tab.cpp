#include "alt_tab.h"

#include "loom/sys/start_blocker.h"
#include "loom/sys/window_utils.h"

#include <algorithm>
#include <cmath>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr float kElev = 14.0f;
constexpr float kPad = 18.0f;
constexpr float kGap = 12.0f;
constexpr float kCardW = 216.0f;
constexpr float kCardH = 152.0f;
constexpr float kTitleH = 26.0f;
constexpr float kFooterH = 34.0f;
constexpr int kMaxPerRow = 5;
constexpr int kMaxEntries = 10;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }

bool IsSwitchableWindow(HWND hwnd, DWORD self_pid) {
    (void)self_pid;
    return sys::IsAppWindow(hwnd);
}

} // namespace

AltTabSwitcher::~AltTabSwitcher() {
    ReleaseThumbnails();
}

bool AltTabSwitcher::Init(const iis::Colors& colors) {
    colors_ = colors;
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = loom::m3e::LoomDpiForMonitor(monitor);
    WindowOptions opts;
    opts.no_activate = false;
    opts.topmost = true;
    return Create(L"LoomDesktop AltTab", 0, 0, 1, 1, dpi, opts);
}

void AltTabSwitcher::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void AltTabSwitcher::SetMacOsMode(bool on, bool dark) {
    if (macos_mode_ == on && dark_ == dark) return;
    macos_mode_ = on;
    dark_ = dark;
    if (IsVisible()) RequestFrame();
}

void AltTabSwitcher::ReleaseThumbnails() {
    // Keep normal non-topmost windows ahead of background WS_EX_TOPMOST utilities (like Task Manager),
    // and put the current foreground window at index 0 so a single Alt+Tab selects the true previous window.
    HWND fg = GetForegroundWindow();
    if (fg) {
        if (HWND root = GetAncestor(fg, GA_ROOTOWNER)) fg = root;
    }
    std::stable_sort(entries_.begin(), entries_.end(), [fg](const Entry& a, const Entry& b) {
        const bool a_fg = (a.hwnd == fg);
        const bool b_fg = (b.hwnd == fg);
        if (a_fg != b_fg) return a_fg;
        const bool a_top = (GetWindowLongPtrW(a.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        const bool b_top = (GetWindowLongPtrW(b.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        if (a_top != b_top) return !a_top;
        return false;
    });

    for (Entry& e : entries_) {
        if (e.thumb) {
            DwmUnregisterThumbnail(e.thumb);
            e.thumb = nullptr;
        }
    }
    entries_.clear();
}

void AltTabSwitcher::CollectWindows() {
    ReleaseThumbnails();
    const DWORD self_pid = GetCurrentProcessId();
    struct Ctx {
        std::vector<Entry>* out;
        DWORD self_pid;
    } ctx{&entries_, self_pid};

    EnumWindows(
        [](HWND hwnd, LPARAM lp) -> BOOL {
            auto* c = reinterpret_cast<Ctx*>(lp);
            if (static_cast<int>(c->out->size()) >= kMaxEntries) return FALSE;
            if (!IsSwitchableWindow(hwnd, c->self_pid)) return TRUE;
            wchar_t buf[256]{};
            GetWindowTextW(hwnd, buf, ARRAYSIZE(buf));
            Entry e;
            e.hwnd = hwnd;
            e.title = buf;
            c->out->push_back(std::move(e));
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));

    // Keep normal non-topmost windows ahead of background WS_EX_TOPMOST utilities (like Task Manager),
    // and put the current foreground window at index 0 so a single Alt+Tab selects the true previous window.
    HWND fg = GetForegroundWindow();
    if (fg) {
        if (HWND root = GetAncestor(fg, GA_ROOTOWNER)) fg = root;
    }
    std::stable_sort(entries_.begin(), entries_.end(), [fg](const Entry& a, const Entry& b) {
        const bool a_fg = (a.hwnd == fg);
        const bool b_fg = (b.hwnd == fg);
        if (a_fg != b_fg) return a_fg;
        const bool a_top = (GetWindowLongPtrW(a.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        const bool b_top = (GetWindowLongPtrW(b.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        if (a_top != b_top) return !a_top;
        return false;
    });

    for (Entry& e : entries_) {
        if (SUCCEEDED(DwmRegisterThumbnail(Hwnd(), e.hwnd, &e.thumb)) && e.thumb) {
            DwmQueryThumbnailSourceSize(e.thumb, &e.source);
        }
    }
}

void AltTabSwitcher::LayoutAndPosition() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const float s = DpiScale();
    const float max_w_dip = std::max(320.0f, static_cast<float>(mi.rcMonitor.right - mi.rcMonitor.left) / s - 64.0f);

    const int n = static_cast<int>(entries_.size());
    const int cols = std::clamp(n, 1, kMaxPerRow);
    const int rows = std::max(1, (n + cols - 1) / cols);

    const float card_w = std::min(kCardW, (max_w_dip - kPad * 2.0f - kGap * static_cast<float>(cols - 1)) / static_cast<float>(cols));
    const float card_h = std::round(card_w * (kCardH / kCardW));
    const float content_w = kPad * 2.0f + cols * card_w + (cols - 1) * kGap;
    const float content_h = kPad + rows * card_h + (rows - 1) * kGap + 10.0f + kFooterH + 10.0f;

    panel_ = D2D1::RectF(kElev, kElev, kElev + content_w, kElev + content_h);
    const int win_w = static_cast<int>(std::ceil((content_w + kElev * 2.0f) * s));
    const int win_h = static_cast<int>(std::ceil((content_h + kElev * 2.0f) * s));
    const int x = (mi.rcMonitor.left + mi.rcMonitor.right - win_w) / 2;
    const int y = (mi.rcMonitor.top + mi.rcMonitor.bottom - win_h) / 2;
    SetBounds(x, y, win_w, win_h);

    for (int i = 0; i < n; ++i) {
        const int r = i / cols;
        const int c = i % cols;
        const int in_row = std::min(cols, n - r * cols);
        const float row_w = in_row * card_w + (in_row - 1) * kGap;
        const float rx0 = panel_.left + (content_w - row_w) * 0.5f;
        const float x0 = rx0 + c * (card_w + kGap);
        const float y0 = panel_.top + kPad + r * (card_h + kGap);
        entries_[static_cast<size_t>(i)].card = D2D1::RectF(x0, y0, x0 + card_w, y0 + card_h);
        entries_[static_cast<size_t>(i)].preview = D2D1::RectF(x0 + 8.0f, y0 + kTitleH + 4.0f, x0 + card_w - 8.0f, y0 + card_h - 8.0f);
    }
}

void AltTabSwitcher::PushThumbnails() {
    const float s = DpiScale();
    const BYTE op = static_cast<BYTE>(std::clamp(reveal_.value * 255.0f, 0.0f, 255.0f));
    for (const Entry& e : entries_) {
        if (!e.thumb) continue;
        const D2D1_RECT_F box = e.preview;
        const float bw = std::max(1.0f, box.right - box.left);
        const float bh = std::max(1.0f, box.bottom - box.top);
        float dw = bw, dh = bh;
        if (e.source.cx > 0 && e.source.cy > 0) {
            const float aspect = static_cast<float>(e.source.cx) / static_cast<float>(e.source.cy);
            if (bw / bh > aspect) {
                dh = bh;
                dw = bh * aspect;
            } else {
                dw = bw;
                dh = bw / aspect;
            }
        }
        const float left = box.left + (bw - dw) * 0.5f;
        const float top = box.top + (bh - dh) * 0.5f;
        DWM_THUMBNAIL_PROPERTIES props{};
        props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_OPACITY | DWM_TNP_VISIBLE | DWM_TNP_SOURCECLIENTAREAONLY;
        props.rcDestination = RECT{
            static_cast<LONG>(std::lround(left * s)),
            static_cast<LONG>(std::lround(top * s)),
            static_cast<LONG>(std::lround((left + dw) * s)),
            static_cast<LONG>(std::lround((top + dh) * s)),
        };
        props.opacity = op;
        props.fVisible = open_ && op > 8;
        props.fSourceClientAreaOnly = FALSE;
        DwmUpdateThumbnailProperties(e.thumb, &props);
    }
}

void AltTabSwitcher::Step(bool reverse) {
    if (!open_) {
        CollectWindows();
        if (entries_.empty()) {
            commit_pending_ = 0;
            return;
        }
        selected_ = entries_.size() > 1 ? (reverse ? static_cast<int>(entries_.size()) - 1 : 1) : 0;
        // Fast Alt+Tab tap: Alt was already released before WM_HOTKEY arrived — switch right away with hotkey foreground rights.
        if (commit_pending_ != 0 && GetTickCount64() - commit_pending_ < 400) {
            commit_pending_ = 0;
            open_ = true;
            Commit();
            return;
        }
        commit_pending_ = 0;
        open_ = true;
        opened_at_ = GetTickCount64();
        hover_ = -1;
        LayoutAndPosition();
        reveal_.Snap(0.15f);
        reveal_.SetTarget(1.0f);
        ShowActivated();
        SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        PushThumbnails();
        RequestFrame();
        return;
    }
    if (entries_.empty()) {
        Cancel();
        return;
    }
    const int n = static_cast<int>(entries_.size());
    selected_ = (selected_ + (reverse ? n - 1 : 1)) % n;
    RequestFrame();
}

void AltTabSwitcher::Commit() {
    if (!open_) {
        commit_pending_ = GetTickCount64();
        return;
    }
    commit_pending_ = 0;
    HWND target = nullptr;
    if (selected_ >= 0 && static_cast<size_t>(selected_) < entries_.size()) {
        target = entries_[static_cast<size_t>(selected_)].hwnd;
    }
    open_ = false;
    ReleaseThumbnails();
    if (target && IsWindow(target)) {
        if (IsIconic(target)) ShowWindow(target, SW_RESTORE);
        SetForegroundWindow(target);
        SwitchToThisWindow(target, TRUE);
    }
    Hide();
    ReleaseGpuSurface();
}

void AltTabSwitcher::Cancel() {
    commit_pending_ = 0;
    if (!open_) return;
    open_ = false;
    ReleaseThumbnails();
    Hide();
    ReleaseGpuSurface();
}

bool AltTabSwitcher::OnTick(float dt) {
    // Safety net: if Alt was released while an elevated window blocked the hook, commit cleanly.
    if (open_ && GetTickCount64() - opened_at_ > 120 && (GetAsyncKeyState(VK_MENU) & 0x8000) == 0) {
        Commit();
        return false;
    }
    const bool active = reveal_.Step(dt);
    if (open_) PushThumbnails();
    return active;
}

int AltTabSwitcher::HitCard(float x, float y) const {
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (Contains(entries_[i].card, x, y)) return static_cast<int>(i);
    }
    return -1;
}

void AltTabSwitcher::OnPointerMove(float x, float y) {
    const int hit = HitCard(x, y);
    if (hit != hover_) {
        hover_ = hit;
        if (hit >= 0) selected_ = hit;
        RequestFrame();
    }
}

void AltTabSwitcher::OnPointerLeave() {
    hover_ = -1;
    RequestFrame();
}

void AltTabSwitcher::OnPointerUp(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    const int hit = HitCard(x, y);
    if (hit >= 0) {
        selected_ = hit;
        Commit();
    } else if (!Contains(panel_, x, y)) {
        Cancel();
    }
}

bool AltTabSwitcher::OnMessage(UINT msg, WPARAM wp, LPARAM, LRESULT& result) {
    if (msg == sys::StartBlocker::kWmAltTabStep) {
        Step(wp != 0);
        result = 0;
        return true;
    }
    if (msg == sys::StartBlocker::kWmAltTabCommit) {
        Commit();
        result = 0;
        return true;
    }
    if (msg == sys::StartBlocker::kWmAltTabCancel) {
        Cancel();
        result = 0;
        return true;
    }
    if (msg == WM_CLOSE) {
        Cancel();
        result = 0;
        return true;
    }
    return false;
}

void AltTabSwitcher::OnRender(ID2D1DeviceContext5* ctx, float, float) {
    if (!open_) return;
    Painter p(ctx);
    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    p.PushOpacity(v);

    const float rad = macos_mode_ ? 22.0f : 26.0f;
    if (macos_mode_) {
        p.GlassPanel(panel_, rad, colors_.layer0, dark_, 0.90f, true);
    } else {
        p.Shadow(panel_, rad, ColorRgba{0, 0, 0, 0.52f}, 14.0f, 4.0f);
        p.FillRoundRect(panel_, rad, colors_.layer0);
        p.StrokeRoundRect(panel_, rad, colors_.layer0_border, 1.0f);
    }

    const ColorRgba mac_blue = dark_ ? ColorRgba{0.04f, 0.52f, 1.0f, 1.0f} : ColorRgba{0.0f, 0.48f, 1.0f, 1.0f};
    const ColorRgba accent = macos_mode_ ? mac_blue : colors_.primary;

    for (size_t i = 0; i < entries_.size(); ++i) {
        const Entry& e = entries_[i];
        const bool sel = static_cast<int>(i) == selected_;
        const bool hov = static_cast<int>(i) == hover_;
        const float cr = macos_mode_ ? 14.0f : 16.0f;
        const ColorRgba card_bg = sel
            ? (macos_mode_ ? accent.WithAlpha(0.24f) : colors_.primary_container.WithAlpha(0.55f))
            : (macos_mode_ ? ColorRgba{1.0f, 1.0f, 1.0f, hov ? (dark_ ? 0.12f : 0.65f) : (dark_ ? 0.06f : 0.45f)}
                           : (hov ? colors_.layer1_hover : colors_.layer1));
        p.FillRoundRect(e.card, cr, card_bg);
        if (sel) {
            p.StrokeRoundRect(e.card, cr, accent, 2.2f);
        } else if (macos_mode_) {
            p.StrokeRoundRect(e.card, cr, ColorRgba{1.0f, 1.0f, 1.0f, dark_ ? 0.10f : 0.55f}, 0.9f);
        }

        // Subtle dark backing behind live DWM thumbnail
        p.FillRoundRect(e.preview, 8.0f, ColorRgba{0.0f, 0.0f, 0.0f, dark_ ? 0.30f : 0.08f});

        // Window title header on card
        const D2D1_RECT_F tr = D2D1::RectF(e.card.left + 10.0f, e.card.top + 4.0f, e.card.right - 10.0f, e.card.top + kTitleH + 2.0f);
        p.Text(e.title, tr, sel ? colors_.on_layer0 : colors_.on_layer1, Font(12.0f, sel ? 700.0f : 500.0f));
    }

    // Active window title footer + shortcut hint
    if (selected_ >= 0 && static_cast<size_t>(selected_) < entries_.size()) {
        const D2D1_RECT_F foot = D2D1::RectF(panel_.left + kPad, panel_.bottom - kFooterH - 8.0f, panel_.right - kPad, panel_.bottom - 8.0f);
        p.Text(entries_[static_cast<size_t>(selected_)].title, foot, colors_.on_layer0, Font(14.0f, 600.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
    } else {
        const D2D1_RECT_F foot = D2D1::RectF(panel_.left + kPad, panel_.bottom - kFooterH - 8.0f, panel_.right - kPad, panel_.bottom - 8.0f);
        p.Text(T(L"No open windows", L"No hay ventanas abiertas"), foot, colors_.subtext, Font(13.0f, 500.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    p.PopLayer();
}

} // namespace loom::shell
