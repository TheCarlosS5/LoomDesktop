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

HWND RootOf(HWND hwnd) {
    if (!hwnd) return nullptr;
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

void AltTabSwitcher::NoteForeground(HWND hwnd) {
    hwnd = RootOf(hwnd);
    if (!hwnd || !sys::IsAppWindow(hwnd)) return;
    mru_.erase(std::remove_if(mru_.begin(), mru_.end(), [hwnd](HWND h) { return h == hwnd || !IsWindow(h); }), mru_.end());
    mru_.insert(mru_.begin(), hwnd);
    if (mru_.size() > 32) mru_.resize(32);
}

void AltTabSwitcher::ReleaseThumbnails() {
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

    // Refresh MRU with the live foreground window unless it's Loom itself.
    if (HWND fg = RootOf(GetForegroundWindow())) {
        if (sys::IsAppWindow(fg)) NoteForeground(fg);
    }

    std::vector<Entry> found;
    EnumWindows(
        [](HWND hwnd, LPARAM lp) -> BOOL {
            auto* out = reinterpret_cast<std::vector<Entry>*>(lp);
            if (!sys::IsAppWindow(hwnd)) return TRUE;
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

    // Deterministic MRU order: tracked MRU windows first, then remaining normal windows in Z-order,
    // with background WS_EX_TOPMOST utilities (like Task Manager) placed after normal windows unless recently focused.
    auto mru_rank = [this](HWND h) -> size_t {
        const auto it = std::find(mru_.begin(), mru_.end(), h);
        return it == mru_.end() ? 9999 : static_cast<size_t>(it - mru_.begin());
    };
    std::stable_sort(found.begin(), found.end(), [&](const Entry& a, const Entry& b) {
        const size_t ra = mru_rank(a.hwnd);
        const size_t rb = mru_rank(b.hwnd);
        if (ra != rb) return ra < rb;
        const bool a_top = (GetWindowLongPtrW(a.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        const bool b_top = (GetWindowLongPtrW(b.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        if (a_top != b_top) return !a_top;
        return false;
    });

    if (static_cast<int>(found.size()) > kMaxEntries) found.resize(kMaxEntries);
    entries_ = std::move(found);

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

void AltTabSwitcher::ActivateTarget(HWND target) {
    if (!target || !IsWindow(target)) return;
    // Update MRU immediately so rapid double Alt+Tab always toggles A -> B -> A cleanly.
    NoteForeground(target);
    if (IsIconic(target)) ShowWindow(target, SW_RESTORE);
    HWND cur_fg = GetForegroundWindow();
    DWORD fg_tid = cur_fg ? GetWindowThreadProcessId(cur_fg, nullptr) : 0;
    DWORD my_tid = GetCurrentThreadId();
    const bool attached = (fg_tid != 0 && fg_tid != my_tid && AttachThreadInput(my_tid, fg_tid, TRUE) != FALSE);
    BringWindowToTop(target);
    SetForegroundWindow(target);
    if (attached) AttachThreadInput(my_tid, fg_tid, FALSE);
}

void AltTabSwitcher::GrantForeground() {
    // WM_HOTKEY (0x9A) grants kernel foreground permission right here.
    if (open_ && IsVisible()) {
        if (GetForegroundWindow() != Hwnd()) {
            SetForegroundWindow(Hwnd());
        }
        SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    } else if (pending_activate_ && GetTickCount64() - pending_activate_at_ < 450) {
        HWND target = pending_activate_;
        pending_activate_ = nullptr;
        ActivateTarget(target);
    }
}

void AltTabSwitcher::OpenSession(uint32_t seq, bool reverse) {
    pending_activate_ = nullptr;
    active_seq_ = seq;
    CollectWindows();
    if (entries_.empty()) {
        open_ = false;
        sys::StartBlocker::ResetAltTab();
        return;
    }
    open_ = true;
    opened_at_ = last_step_at_ = GetTickCount64();
    hover_ = -1;
    selected_ = entries_.size() > 1 ? (reverse ? static_cast<int>(entries_.size()) - 1 : 1) : 0;
    LayoutAndPosition();
    reveal_.Snap(0.22f);
    reveal_.SetTarget(1.0f);
    if (!IsVisible()) ShowActivated();
    else SetForegroundWindow(Hwnd());
    SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    PushThumbnails();
    RequestFrame();
}

void AltTabSwitcher::StepSession(uint32_t seq, bool reverse) {
    if (!open_ || seq != active_seq_) {
        OpenSession(seq, reverse);
        return;
    }
    if (entries_.empty()) {
        CancelSession(seq);
        return;
    }
    last_step_at_ = GetTickCount64();
    const int n = static_cast<int>(entries_.size());
    selected_ = (selected_ + (reverse ? n - 1 : 1)) % n;
    SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    RequestFrame();
}

void AltTabSwitcher::CommitSession(uint32_t seq) {
    // Ignore stale commits from a previous fast Alt+Tab session.
    if (seq != 0 && seq != active_seq_) return;
    sys::StartBlocker::ResetAltTab();
    if (!open_) return;
    HWND target = nullptr;
    if (selected_ >= 0 && static_cast<size_t>(selected_) < entries_.size()) {
        target = entries_[static_cast<size_t>(selected_)].hwnd;
    }
    open_ = false;
    ReleaseThumbnails();
    if (target && IsWindow(target)) {
        pending_activate_ = target;
        pending_activate_at_ = GetTickCount64();
        ActivateTarget(target);
    }
    Hide();
    ReleaseGpuSurface();
}

void AltTabSwitcher::CancelSession(uint32_t seq) {
    if (seq != 0 && seq != active_seq_) return;
    sys::StartBlocker::ResetAltTab();
    pending_activate_ = nullptr;
    if (!open_) return;
    open_ = false;
    ReleaseThumbnails();
    Hide();
    ReleaseGpuSurface();
}

bool AltTabSwitcher::OnTick(float dt) {
    // Safety net: if Alt was released without the hook seeing Alt-up, commit cleanly after debounce.
    const ULONGLONG now = GetTickCount64();
    const bool alt_still_down = ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0) ||
                                ((GetAsyncKeyState(VK_LMENU) & 0x8000) != 0) ||
                                ((GetAsyncKeyState(VK_RMENU) & 0x8000) != 0);
    if (open_ && now - opened_at_ > 220 && now - last_step_at_ > 220 && !alt_still_down) {
        CommitSession(active_seq_);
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
    if (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE && open_ && GetTickCount64() - opened_at_ > 200) {
        CancelSession(active_seq_);
        return false;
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
