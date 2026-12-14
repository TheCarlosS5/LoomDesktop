#include "alt_tab.h"

#include "loom/sys/start_blocker.h"
#include "loom/sys/window_utils.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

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
constexpr int kMaxRows = 2;
constexpr UINT_PTR kReleaseTimer = 1;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }

HWND RootOf(HWND hwnd) {
    if (!hwnd) return nullptr;
    if (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_APPWINDOW) return hwnd;
    HWND root = GetAncestor(hwnd, GA_ROOTOWNER);
    return root ? root : hwnd;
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
    opts.no_activate = true;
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

void AltTabSwitcher::NoteForeground(HWND hwnd) {
    hwnd = RootOf(hwnd);
    if (!hwnd || !sys::IsAppWindow(hwnd, true)) return;
    mru_.erase(std::remove_if(mru_.begin(), mru_.end(), [hwnd](HWND h) { return h == hwnd || !IsWindow(h); }), mru_.end());
    mru_.insert(mru_.begin(), hwnd);
}

void AltTabSwitcher::ReleaseThumbnails() {
    for (int i = first_; i < end_; ++i) {
        Entry& e = entries_[i];
        if (e.thumb) {
            DwmUnregisterThumbnail(e.thumb);
            e.thumb = nullptr;
        }
    }
    first_ = end_ = 0;
}

void AltTabSwitcher::CollectWindows() {
    NoteForeground(GetForegroundWindow());

    std::vector<Entry> found;
    EnumWindows(
        [](HWND hwnd, LPARAM lp) -> BOOL {
            auto* out = reinterpret_cast<std::vector<Entry>*>(lp);
            if (!sys::IsAppWindow(hwnd, true)) return TRUE;
            wchar_t buf[256]{};
            GetWindowTextW(hwnd, buf, ARRAYSIZE(buf));
            if (buf[0] == L'\0') return TRUE;
            Entry e;
            e.hwnd = hwnd;
            e.title = buf;
            out->push_back(std::move(e));
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&found));

    // Snapshot ranks before sorting. Window styles can change during enumeration.
    // Untracked windows keep Z-order, with background topmost utilities last.
    std::unordered_map<HWND, size_t> ranks;
    for (size_t i = 0; i < mru_.size(); ++i) ranks.emplace(mru_[i], i);
    for (Entry& e : found) {
        const auto it = ranks.find(e.hwnd);
        e.rank = it != ranks.end() ? it->second : mru_.size() + ((GetWindowLongPtrW(e.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0);
    }
    std::stable_sort(found.begin(), found.end(), [](const Entry& a, const Entry& b) { return a.rank < b.rank; });
    entries_ = std::move(found);
}

void AltTabSwitcher::ShowPage() {
    ReleaseThumbnails();
    HMONITOR monitor = MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    SetDpi(LoomDpiForMonitor(monitor));
    const float s = DpiScale();
    const float available_w = (mi.rcMonitor.right - mi.rcMonitor.left) / s - 2 * (kElev + kPad);
    const float available_h = (mi.rcMonitor.bottom - mi.rcMonitor.top) / s - 2 * kElev - kPad - kFooterH - 20;
    const int total = static_cast<int>(entries_.size());
    const int cols = std::clamp(static_cast<int>((available_w + kGap) / (120 + kGap)), 1, std::min(total, kMaxPerRow));
    const int rows = std::clamp(static_cast<int>((available_h + kGap) / (100 + kGap)), 1,
                                std::min(kMaxRows, (total + cols - 1) / cols));
    // Keep the panel stationary across page changes. Only the visible page owns DWM thumbnails.
    const int page_size = cols * rows;
    first_ = selected_ / page_size * page_size;
    end_ = std::min(first_ + page_size, total);
    const int n = end_ - first_;
    const float card_w = std::min(kCardW, (available_w - kGap * (cols - 1)) / cols);
    const float card_h = std::min(std::round(card_w * (kCardH / kCardW)), (available_h - kGap * (rows - 1)) / rows);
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
        Entry& e = entries_[first_ + i];
        e.source = {};
        if (SUCCEEDED(DwmRegisterThumbnail(Hwnd(), e.hwnd, &e.thumb)) && e.thumb) {
            DwmQueryThumbnailSourceSize(e.thumb, &e.source);
        }
        e.card = D2D1::RectF(x0, y0, x0 + card_w, y0 + card_h);
        e.preview = D2D1::RectF(x0 + 8.0f, y0 + kTitleH + 4.0f, x0 + card_w - 8.0f, y0 + card_h - 8.0f);
    }
}

void AltTabSwitcher::PushThumbnails() {
    const float s = DpiScale();
    const BYTE op = static_cast<BYTE>(std::clamp(reveal_.value * 255.0f, 0.0f, 255.0f));
    for (int i = first_; i < end_; ++i) {
        const Entry& e = entries_[i];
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

void AltTabSwitcher::ActivateTarget(HWND target) {
    if (!target || !IsWindow(target)) return;
    // Update MRU immediately so rapid double Alt+Tab always toggles A -> B -> A cleanly.
    NoteForeground(target);
    sys::ActivateWindow(target);
}

void AltTabSwitcher::GrantForeground() {
    // Retry only if activation failed and the user hasn't switched to another window.
    HWND target = pending_activate_;
    pending_activate_ = nullptr;
    if (target && GetTickCount64() - pending_activate_at_ < 500 &&
        GetForegroundWindow() == pending_origin_ && target != pending_origin_) {
        ActivateTarget(target);
    }
}

void AltTabSwitcher::OpenSession(uint32_t seq, bool reverse) {
    pending_activate_ = nullptr;
    if (open_) CancelSession(active_seq_);
    active_seq_ = seq;
    CollectWindows();
    if (entries_.empty()) {
        open_ = false;
        sys::StartBlocker::ResetAltTab(active_seq_);
        return;
    }
    open_ = true;
    last_step_at_ = GetTickCount64();
    hover_ = -1;
    const bool current = entries_.front().hwnd == RootOf(GetForegroundWindow());
    selected_ = reverse ? static_cast<int>(entries_.size()) - 1 : (current && entries_.size() > 1 ? 1 : 0);
    ShowPage();
    SetTimer(Hwnd(), kReleaseTimer, 100, nullptr);
    reveal_.Snap(0.22f);
    reveal_.SetTarget(1.0f);
    if (!IsVisible()) Show();
    SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    PushThumbnails();
    RequestFrame();
}

void AltTabSwitcher::StepSession(uint32_t seq, bool reverse) {
    if (!open_ || seq != active_seq_) return;
    last_step_at_ = GetTickCount64();
    const int n = static_cast<int>(entries_.size());
    selected_ = (selected_ + (reverse ? n - 1 : 1)) % n;
    hover_ = -1;
    if (selected_ < first_ || selected_ >= end_) {
        ShowPage();
        PushThumbnails();
    }
    RequestFrame();
}

void AltTabSwitcher::CloseSession() {
    sys::StartBlocker::ResetAltTab(active_seq_);
    KillTimer(Hwnd(), kReleaseTimer);
    open_ = false;
    ReleaseThumbnails();
    entries_.clear();
    Hide();
    ReleaseGpuSurface();
}

void AltTabSwitcher::CommitSession(uint32_t seq) {
    if (!open_ || seq != active_seq_) return;
    HWND target = entries_[selected_].hwnd;
    CloseSession();
    if (sys::IsAppWindow(target, true)) {
        pending_origin_ = GetForegroundWindow();
        pending_activate_ = target;
        pending_activate_at_ = GetTickCount64();
        ActivateTarget(target);
    }
}

void AltTabSwitcher::CancelSession(uint32_t seq) {
    if (seq != 0 && seq != active_seq_) return;
    pending_activate_ = nullptr;
    if (open_) CloseSession();
}

void AltTabSwitcher::OnTimer(UINT_PTR id) {
    // A lost Alt-up can happen long after the reveal spring (and the frame loop) has stopped.
    if (id == kReleaseTimer && open_ && GetTickCount64() - last_step_at_ > 220 &&
        !(GetAsyncKeyState(VK_MENU) & 0x8000)) {
        CommitSession(active_seq_);
    }
}

bool AltTabSwitcher::OnTick(float dt) {
    const bool active = reveal_.Step(dt);
    if (open_) PushThumbnails();
    return active;
}

int AltTabSwitcher::HitCard(float x, float y) const {
    for (int i = first_; i < end_; ++i) {
        if (Contains(entries_[i].card, x, y)) return i;
    }
    return -1;
}

void AltTabSwitcher::OnPointerMove(float x, float y) {
    const int hit = HitCard(x, y);
    if (hit != hover_) {
        hover_ = hit;
        // Showing or moving the panel can itself generate WM_MOUSEMOVE. Only a click selects.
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
        CommitSession(active_seq_);
    } else if (!Contains(panel_, x, y)) {
        CancelSession(active_seq_);
    }
}

bool AltTabSwitcher::OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    if (msg == sys::StartBlocker::kWmAltTabOpen) {
        OpenSession(static_cast<uint32_t>(wp), lp != 0);
        result = 0;
        return true;
    }
    if (msg == sys::StartBlocker::kWmAltTabStep) {
        StepSession(static_cast<uint32_t>(wp), lp != 0);
        result = 0;
        return true;
    }
    if (msg == sys::StartBlocker::kWmAltTabCommit) {
        CommitSession(static_cast<uint32_t>(wp));
        result = 0;
        return true;
    }
    if (msg == sys::StartBlocker::kWmAltTabCancel) {
        CancelSession(static_cast<uint32_t>(wp));
        result = 0;
        return true;
    }
    if (msg == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_KEYMENU) {
        // Prevent Alt-up from entering system menu mode on the switcher window.
        result = 0;
        return true;
    }
    if (msg == WM_CLOSE) {
        CancelSession(active_seq_);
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
        p.FillRoundRect(panel_, rad, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(panel_, rad, colors_.layer0_border, 1.0f);
    }

    const ColorRgba mac_blue = dark_ ? ColorRgba{0.04f, 0.52f, 1.0f, 1.0f} : ColorRgba{0.0f, 0.48f, 1.0f, 1.0f};
    const ColorRgba accent = macos_mode_ ? mac_blue : colors_.primary;

    for (int i = first_; i < end_; ++i) {
        const Entry& e = entries_[i];
        const bool sel = i == selected_;
        const bool hov = i == hover_;
        const float cr = macos_mode_ ? 14.0f : 16.0f;
        const ColorRgba card_bg = sel
            ? (macos_mode_ ? accent.WithAlpha(0.24f) : colors_.primary_container.WithAlpha(0.55f))
            : (macos_mode_ ? ColorRgba{1.0f, 1.0f, 1.0f, hov ? (dark_ ? 0.12f : 0.65f) : (dark_ ? 0.06f : 0.45f)}
                           : (hov ? colors_.layer1_hover : colors_.layer1));
        p.FillRoundRect(e.card, cr, SurfaceFill(card_bg));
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

    // Active window title footer + count badge
    if (selected_ >= 0 && static_cast<size_t>(selected_) < entries_.size()) {
        const D2D1_RECT_F foot = D2D1::RectF(panel_.left + kPad, panel_.bottom - kFooterH - 8.0f, panel_.right - kPad, panel_.bottom - 8.0f);
        const std::wstring label = entries_[static_cast<size_t>(selected_)].title + L"   ·   " +
                                   std::to_wstring(selected_ + 1) + L" / " + std::to_wstring(entries_.size());
        p.Text(label, foot, colors_.on_layer0, Font(13.5f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    } else {
        const D2D1_RECT_F foot = D2D1::RectF(panel_.left + kPad, panel_.bottom - kFooterH - 8.0f, panel_.right - kPad, panel_.bottom - 8.0f);
        p.Text(T(L"No open windows", L"No hay ventanas abiertas"), foot, colors_.subtext, Font(13.0f, 500.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    p.PopLayer();
}

} // namespace loom::shell
