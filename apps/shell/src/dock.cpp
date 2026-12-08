#include "dock.h"
#include "start_icons.h"

#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/sys/system_info.h"
#include "loom/sys/taskbar.h"
#include "loom/sys/window_utils.h"

#include <shellapi.h>
#include <shellscalingapi.h>
#include <shlobj_core.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

// ii's dock geometry (Dock.qml, DockAppButton.qml, Appearance.sizes)
constexpr float kElev = iis::sizes::kElevationMargin;  // 10: room for the shadow above
constexpr float kGaps = 5.0f;                          // hyprlandGapsOut: gap under the dock
constexpr float kDockHeight = 60.0f;                   // dock.height
constexpr float kWindowHeight = kDockHeight + kElev + kGaps;
constexpr float kPad = 5.0f;
constexpr float kRowSpacing = 3.0f;
constexpr float kAppSpacing = 2.0f;
constexpr float kButton = 50.0f;
constexpr float kPinButton = 35.0f;
constexpr float kIconSize = 35.0f;
constexpr float kDotW = 10.0f;
constexpr float kDotH = 4.0f;

// Preview popup (DockApps.qml)
constexpr float kPreviewMaxW = 300.0f;
constexpr float kPreviewMaxH = 200.0f;
constexpr float kPreviewControls = 30.0f;
constexpr float kPreviewPad = 5.0f;
constexpr size_t kPreviewMaxWindows = 8;

constexpr UINT_PTR kHideTimer = 1;
constexpr UINT_PTR kPreviewTimer = 2;
constexpr UINT_PTR kEdgeTimer = 3;

std::wstring PinsPath() {
    PWSTR base = nullptr;
    std::wstring path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base))) {
        path = std::wstring(base) + L"\\LoomDesktop";
        CoTaskMemFree(base);
        CreateDirectoryW(path.c_str(), nullptr);
        path += L"\\dock-pins.tsv";
    }
    return path;
}

std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring FromUtf8(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::vector<sys::PinnedApp> DefaultPins() {
    // ii pins a file manager and a terminal by default; these are Windows' own.
    std::vector<sys::PinnedApp> pins{{L"Microsoft.Windows.Explorer", L"explorer.exe", L"", L""}};
    constexpr wchar_t kTerminal[] = L"Microsoft.WindowsTerminal_8wekyb3d8bbwe!App";
    Microsoft::WRL::ComPtr<IShellItem> item;
    if (SUCCEEDED(SHCreateItemFromParsingName((std::wstring(L"shell:AppsFolder\\") + kTerminal).c_str(), nullptr,
                                              IID_PPV_ARGS(&item)))) {
        pins.push_back({kTerminal, std::wstring(L"shell:AppsFolder\\") + kTerminal, L"", L""});
    }
    return pins;
}

std::vector<sys::PinnedApp> LoadPins() {
    const std::wstring path = PinsPath();
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    if (!in) {
        // Until pins change in the dock it mirrors the Windows taskbar's pinned apps.
        auto pins = sys::ReadTaskbarPins();
        return pins.empty() ? DefaultPins() : pins;
    }
    std::vector<sys::PinnedApp> pins;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string id, launch, name, exe;
        std::getline(ss, id, '\t');
        std::getline(ss, launch, '\t');
        std::getline(ss, name, '\t');
        std::getline(ss, exe, '\t');
        if (!id.empty()) pins.push_back({FromUtf8(id), FromUtf8(launch), FromUtf8(name), FromUtf8(exe)});
    }
    return pins;
}

void TapKey(WORD vk) {
    INPUT in[2]{};
    in[0].type = in[1].type = INPUT_KEYBOARD;
    in[0].ki.wVk = in[1].ki.wVk = vk;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
}

ColorRgba Over(const ColorRgba& c, float amount) {
    return c.WithAlpha(c.a * std::clamp(amount, 0.0f, 1.0f));
}

} // namespace

// ======================================================================================
// DockPreview

DockPreview::~DockPreview() {
    ReleaseThumbs();
}

void DockPreview::SetColors(const ii::Colors& c) {
    colors_ = c;
    if (open_ || alpha_.value > 0.0f) RequestFrame();
}

void DockPreview::SyncThumbs(const sys::AppEntry& app) {
    std::vector<Thumb> next;
    for (const auto& w : app.windows) {
        if (next.size() >= kPreviewMaxWindows) break;
        auto it = std::find_if(thumbs_.begin(), thumbs_.end(), [&](const Thumb& t) { return t.hwnd == w.hwnd; });
        Thumb t;
        if (it != thumbs_.end()) {
            t = *it;
            it->handle = nullptr;  // ownership moves to `next`
        } else {
            t.hwnd = w.hwnd;
            if (FAILED(DwmRegisterThumbnail(Hwnd(), w.hwnd, &t.handle))) t.handle = nullptr;
        }
        t.title = w.title;
        if (t.handle) DwmQueryThumbnailSourceSize(t.handle, &t.source);
        next.push_back(std::move(t));
    }
    ReleaseThumbs();
    thumbs_ = std::move(next);
}

void DockPreview::ReleaseThumbs() {
    for (auto& t : thumbs_) {
        if (t.handle) DwmUnregisterThumbnail(t.handle);
        t.handle = nullptr;
    }
    thumbs_.clear();
}

void DockPreview::LayoutThumbs() {
    float x = kElev + kPreviewPad;
    const float top = kElev + kPreviewPad;
    float max_image_h = 0.0f;
    for (auto& t : thumbs_) {
        // Source size is in physical pixels of that window: fit it into ii's 300x200 box.
        const float sw = std::max(1.0f, static_cast<float>(t.source.cx));
        const float sh = std::max(1.0f, static_cast<float>(t.source.cy));
        const float s = std::min(kPreviewMaxW / sw, kPreviewMaxH / sh);
        const float tw = std::max(140.0f, std::round(sw * s));
        const float th = std::round(sh * s);
        t.item = D2D1::RectF(x, top, x + tw, top + kPreviewControls + kPreviewPad + th);
        t.close = D2D1::RectF(t.item.right - kPreviewControls, top, t.item.right, top + kPreviewControls);
        const float iw = std::round(sw * s);
        const float ix = x + (tw - iw) * 0.5f;
        t.image = D2D1::RectF(ix, top + kPreviewControls + kPreviewPad, ix + iw, top + kPreviewControls + kPreviewPad + th);
        max_image_h = std::max(max_image_h, th);
        x += tw + kPreviewPad;
    }
    content_w_ = (x - kElev);
    content_h_ = kPreviewPad + kPreviewControls + kPreviewPad + max_image_h + kPreviewPad;
}

void DockPreview::PushThumbProperties() {
    const float scale = DpiScale();
    const BYTE opacity = static_cast<BYTE>(std::clamp(alpha_.value, 0.0f, 1.0f) * 255.0f);
    for (const auto& t : thumbs_) {
        if (!t.handle) continue;
        DWM_THUMBNAIL_PROPERTIES props{};
        props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY | DWM_TNP_SOURCECLIENTAREAONLY;
        props.rcDestination = RECT{
            static_cast<LONG>(std::lround(t.image.left * scale)), static_cast<LONG>(std::lround(t.image.top * scale)),
            static_cast<LONG>(std::lround(t.image.right * scale)), static_cast<LONG>(std::lround(t.image.bottom * scale))};
        props.fVisible = opacity > 2;
        props.opacity = opacity;
        props.fSourceClientAreaOnly = FALSE;
        DwmUpdateThumbnailProperties(t.handle, &props);
    }
}

void DockPreview::Present(const sys::AppEntry& app, int anchor_x, int bottom_y, const RECT& work) {
    const float scale = dock_.Scale();
    if (!Hwnd()) {
        WindowOptions opts;
        if (!Create(L"LoomDesktop Dock Preview", 0, 0, 1, 1, static_cast<UINT>(std::lround(scale * 96.0f)), opts)) return;
    }
    open_ = true;
    app_id_ = app.id;
    SyncThumbs(app);
    LayoutThumbs();
    const int w = static_cast<int>(std::lround((content_w_ + 2 * kElev) * scale));
    const int h = static_cast<int>(std::lround((content_h_ + 2 * kElev) * scale));
    const int x = std::clamp(anchor_x - w / 2, static_cast<int>(work.left), std::max(static_cast<int>(work.left), static_cast<int>(work.right) - w));
    SetBounds(x, bottom_y - h, w, h);
    if (!IsVisible()) Show();
    alpha_.SetTarget(1.0f);
    RequestFrame();
}

void DockPreview::Update(const sys::AppEntry& app) {
    if (!open_ || app.id != app_id_) return;
    if (app.windows.empty()) {
        Dismiss();
        return;
    }
    const size_t before = thumbs_.size();
    SyncThumbs(app);
    if (thumbs_.size() != before) {
        LayoutThumbs();
        RECT r{};
        GetWindowRect(Hwnd(), &r);
        const float scale = DpiScale();
        const int w = static_cast<int>(std::lround((content_w_ + 2 * kElev) * scale));
        const int h = static_cast<int>(std::lround((content_h_ + 2 * kElev) * scale));
        const int cx = (r.left + r.right) / 2;
        SetBounds(cx - w / 2, r.bottom - h, w, h);
    }
    RequestFrame();
}

void DockPreview::Dismiss() {
    if (!open_) return;
    open_ = false;
    hover_ = -1;
    alpha_.SetTarget(0.0f);
    RequestFrame();
}

bool DockPreview::OnTick(float dt) {
    const bool active = alpha_.Step(dt);
    if (!open_ && !active && alpha_.value <= 0.0f && IsVisible()) {
        ReleaseThumbs();
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return active;
}

int DockPreview::HitItem(float x, float y, bool* on_close) const {
    for (size_t i = 0; i < thumbs_.size(); ++i) {
        if (Contains(thumbs_[i].item, x, y)) {
            if (on_close) *on_close = Contains(thumbs_[i].close, x, y);
            return static_cast<int>(i);
        }
    }
    if (on_close) *on_close = false;
    return -1;
}

void DockPreview::OnPointerMove(float x, float y) {
    dock_.OnPreviewHover(true);
    bool close = false;
    const int i = HitItem(x, y, &close);
    if (i != hover_ || close != hover_close_) {
        hover_ = i;
        hover_close_ = close;
        RequestFrame();
    }
}

void DockPreview::OnPointerLeave() {
    hover_ = -1;
    hover_close_ = false;
    dock_.OnPreviewHover(false);
    RequestFrame();
}

void DockPreview::OnPointerDown(PointerButton, float x, float y) {
    pressed_ = HitItem(x, y, &pressed_close_);
    RequestFrame();
}

void DockPreview::OnPointerUp(PointerButton button, float x, float y) {
    bool close = false;
    const int i = HitItem(x, y, &close);
    const bool same = i >= 0 && i == pressed_ && close == pressed_close_;
    pressed_ = -1;
    RequestFrame();
    if (!same) return;
    const HWND target = thumbs_[static_cast<size_t>(i)].hwnd;
    if (close || button == PointerButton::Middle) {
        sys::RequestClose(target);
    } else if (button == PointerButton::Left) {
        dock_.ActivateFromPreview(target);
    }
}

void DockPreview::OnRender(ID2D1DeviceContext5* ctx, float, float) {
    Painter p(ctx);
    const D2D1_RECT_F bg = D2D1::RectF(kElev, kElev, kElev + content_w_, kElev + content_h_);
    p.PushOpacity(alpha_.value);
    p.Shadow(bg, iis::rounding::kNormal, ColorRgba{0, 0, 0, 0.45f});
    p.FillRoundRect(bg, iis::rounding::kNormal, colors_.layer2);

    for (size_t i = 0; i < thumbs_.size(); ++i) {
        const Thumb& t = thumbs_[i];
        const bool hovered = static_cast<int>(i) == hover_;
        if (hovered) {
            const bool pressed = pressed_ == static_cast<int>(i) && !pressed_close_;
            p.FillRoundRect(Inset(t.item, -3, -3), iis::rounding::kSmall, pressed ? colors_.layer2_active : colors_.layer2_hover);
        }
        p.Text(t.title, D2D1::RectF(t.item.left + 5, t.item.top, t.close.left - 2, t.close.bottom), colors_.on_layer2,
               FontSpec{fonts::kMain, iis::font_size::kSmall, 400.0f, -1.0f});
        if (hovered && hover_close_) {
            p.FillRoundRect(t.close, iis::rounding::kFull, pressed_ == static_cast<int>(i) && pressed_close_ ? colors_.layer2_active : colors_.layer2_hover.Mix(colors_.on_layer2, 0.9f));
        }
        p.Icon(L"close", (t.close.left + t.close.right) * 0.5f, (t.close.top + t.close.bottom) * 0.5f,
               iis::font_size::kNormal, colors_.on_layer2);
        // Under the live thumbnail; shows for windows DWM cannot preview (minimized ones).
        p.FillRoundRect(t.image, iis::rounding::kSmall, colors_.layer1);
    }
    p.PopLayer();
    PushThumbProperties();
}

// ======================================================================================
// DockEdgeTrigger

void DockEdgeTrigger::OnPointerMove(float, float) {
    dock_.OnEdgeHover();
}

// ======================================================================================
// Dock

Dock::Dock(sys::WindowTracker& tracker, sys::ServiceThread& thread) : tracker_(tracker), thread_(thread) {}

Dock::~Dock() {
    appbar_.Unregister();
}

bool Dock::Init(const ii::Colors& colors, bool taskbar_hidden) {
    colors_ = colors;
    pins_ = LoadPins();

    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    UINT dpi = 96, dpi_y = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &dpi_y);
    const float scale = static_cast<float>(dpi) / 96.0f;
    const int h = static_cast<int>(std::lround(kWindowHeight * scale));
    const int w = static_cast<int>(std::lround(300.0f * scale));
    if (!Create(L"LoomDesktop Dock", mi.rcWork.left, mi.rcWork.bottom - h, w, h, dpi)) return false;
    window_width_px_ = w;

    preview_ = std::make_unique<DockPreview>(*this);
    preview_->SetColors(colors_);

    // An auto-hiding bottom taskbar reveals itself from that edge: leave it alone.
    bool auto_hide = false;
    if (taskbar_hidden || !(sys::AppBar::TaskbarEdge(&auto_hide) == ABE_BOTTOM && auto_hide)) {
        edge_ = std::make_unique<DockEdgeTrigger>(*this);
        const int strip = std::max(2, static_cast<int>(std::lround(2.0f * scale)));
        if (edge_->Create(L"LoomDesktop Dock Edge", mi.rcWork.left, mi.rcWork.bottom - strip, w, strip, dpi)) {
            edge_->Show();
        }
    }

    // Exactly the on-screen size: drawn 1:1, no second resampling.
    const int icon_px = std::clamp(static_cast<int>(std::lround(kIconSize * scale)), 16, 256);
    tracker_.Start(thread_, Hwnd(), pins_, icon_px);
    Reposition();
    UpdateReveal();
    return true;
}

void Dock::OnCreated() {
    // Taskbar-grade window notifications (created, destroyed, activated, title redraw).
    RegisterShellHookWindow(Hwnd());
}

void Dock::SetColors(const ii::Colors& colors) {
    colors_ = colors;
    if (preview_) preview_->SetColors(colors);
    if (IsVisible()) RequestFrame();
}

void Dock::SetForeground(const sys::ActiveWindowInfo& info) {
    if (info.shell_overlay != shell_overlay_) {
        shell_overlay_ = info.shell_overlay;
        if (shell_overlay_ && preview_) preview_->Dismiss();
    }
    if (shell_overlay_) {
        // Start opens where the taskbar would be, right over the dock: slide away until it closes.
        KillTimer(Hwnd(), kHideTimer);
        reveal_.SetTarget(0.0f);
        if (IsVisible()) RequestFrame();
        return;
    }
    desktop_focused_ = info.is_desktop;
    if (info.hwnd) foreground_ = info.hwnd;
    UpdateReveal();
    if (IsVisible()) RequestFrame();
}

void Dock::SetFullscreenHidden(bool hidden) {
    fullscreen_hidden_ = hidden;
    ApplySuppression();
}

void Dock::ApplySuppression() {
    if (fullscreen_hidden_ || !enabled_) {
        if (preview_) preview_->Dismiss();
        reveal_.Snap(0.0f);
        Hide();
        if (edge_) edge_->Hide();
        if (!enabled_ && pinned_) appbar_.Unregister();  // give the reserved space back
    } else {
        if (edge_) edge_->Show();
        if (pinned_) {
            appbar_.Register(Hwnd());
            Reposition();
        }
        UpdateReveal();
    }
}

void Dock::SetEnabled(bool enabled) {
    if (enabled == enabled_) return;
    enabled_ = enabled;
    ApplySuppression();
}

void Dock::SetStartLeft(bool left) {
    if (left == start_left_) return;
    start_left_ = left;
    RequestFrame();
}

void Dock::SetStartOpen(bool open) {
    start_open_ = open;
    UpdateReveal();
}

bool Dock::WantShown() const {
    return pinned_ || hovered_ || preview_hovered_ || edge_hovered_ || desktop_focused_ || start_open_ || (preview_ && preview_->IsOpen());
}

void Dock::SetStartIcon(const std::string& id) {
    if (id == start_icon_) return;
    start_icon_ = id;
    RequestFrame();
}

void Dock::SetMonochrome(bool monochrome) {
    if (monochrome == monochrome_) return;
    monochrome_ = monochrome;
    icons_.clear();
    if (IsVisible()) RequestFrame();
}

void Dock::SetPinned(bool pinned) {
    if (pinned == pinned_) return;
    pinned_ = pinned;
    pin_on_.SetTarget(pinned_ ? 1.0f : 0.0f);
    if (pinned_ && enabled_) appbar_.Register(Hwnd());
    else appbar_.Unregister();
    Reposition();
    UpdateReveal();
}

void Dock::OnPreviewHover(bool hovered) {
    preview_hovered_ = hovered;
    if (!hovered) ScheduleHoverPreview();
    UpdateReveal();
}

void Dock::OnEdgeHover() {
    edge_hovered_ = true;
    SetTimer(Hwnd(), kEdgeTimer, 700, nullptr);
    UpdateReveal();
}

void Dock::ActivateFromPreview(HWND hwnd) {
    if (preview_) preview_->Dismiss();
    sys::ActivateWindow(hwnd);
}

// ---------------------------------------------------------------------------- placement

float Dock::ContentWidth(bool animated) const {
    float apps = 0.0f;
    float unpinned = 0.0f;
    bool any_pinned = false;
    for (const auto& it : items_) {
        const float pv = animated ? std::clamp(it.presence.value, 0.0f, 1.0f) : (it.gone ? 0.0f : 1.0f);
        apps += (kButton + kAppSpacing) * pv;
        if (it.app.pinned) any_pinned = true;
        else unpinned = std::max(unpinned, pv);
    }
    if (apps > 0.0f) apps -= kAppSpacing;
    const float run_sep = any_pinned ? (1.0f + 2.0f * kAppSpacing) * unpinned : 0.0f;
    return kPinButton + kRowSpacing + 1.0f + kRowSpacing + apps + run_sep + kRowSpacing + 1.0f + kRowSpacing + kButton;
}

void Dock::Relayout() {
    // Grow at once, shrink once animations settle: the window never clips the dock.
    const float logical = std::max(ContentWidth(false), ContentWidth(true)) + 2 * kPad + 2 * kElev;
    const int width = static_cast<int>(std::ceil(logical * DpiScale())) + 2;
    if (width == window_width_px_) return;
    window_width_px_ = width;
    Reposition();
}

void Dock::Reposition() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const float scale = DpiScale();
    const int h = static_cast<int>(std::lround(kWindowHeight * scale));
    const int cx = (mi.rcMonitor.left + mi.rcMonitor.right) / 2;

    int bottom = mi.rcWork.bottom;
    if (pinned_) {
        // ii's exclusive zone: the dock minus its shadow margin and bottom gap.
        const int thickness = static_cast<int>(std::lround((kWindowHeight - kElev) * scale));
        RECT area = mi.rcMonitor;
        const RECT granted = appbar_.ReserveBottom(area, thickness);
        bottom = granted.bottom;
    }
    work_ = mi.rcWork;
    SetBounds(cx - window_width_px_ / 2, bottom - h, window_width_px_, h);
    if (edge_) {
        const int strip = std::max(2, static_cast<int>(std::lround(2.0f * scale)));
        // Bottom of the work area: the screen edge, or the line just above a bottom taskbar.
        const int content = static_cast<int>(std::lround((ContentWidth(false) + 2 * kPad) * scale));
        edge_->SetBounds(cx - content / 2, mi.rcWork.bottom - strip, content, strip);
    }
}

// ------------------------------------------------------------------------------ reveal

void Dock::UpdateReveal() {
    if (fullscreen_hidden_ || shell_overlay_ || !enabled_) return;
    if (WantShown()) {
        KillTimer(Hwnd(), kHideTimer);
        reveal_.SetTarget(1.0f);
        if (!IsVisible()) Show();
        RequestFrame();
    } else {
        ScheduleHide();
    }
}

void Dock::ScheduleHide() {
    SetTimer(Hwnd(), kHideTimer, 300, nullptr);
}

void Dock::ScheduleHoverPreview() {
    SetTimer(Hwnd(), kPreviewTimer, 100, nullptr);  // ii's 100 ms preview debounce
}

void Dock::OnTimer(UINT_PTR id) {
    KillTimer(Hwnd(), id);
    if (id == kHideTimer) {
        if (!WantShown()) {
            reveal_.SetTarget(0.0f);
            RequestFrame();
        }
    } else if (id == kEdgeTimer) {
        edge_hovered_ = false;
        UpdateReveal();
    } else if (id == kPreviewTimer && preview_) {
        const bool on_app = hovered_ && hover_hit_ == Hit::App && hover_index_ < items_.size() &&
                            !items_[hover_index_].gone && !items_[hover_index_].app.windows.empty();
        if (on_app) {
            const Item& it = items_[hover_index_];
            if (!preview_->IsOpenFor(it.app.id)) {
                RECT r{};
                GetWindowRect(Hwnd(), &r);
                const float scale = DpiScale();
                const int anchor = r.left + static_cast<int>(std::lround((it.rect.left + it.rect.right) * 0.5f * scale));
                const int bottom = r.top + static_cast<int>(std::lround(kElev * scale));
                preview_->Present(it.app, anchor, bottom, work_);
            }
        } else if (!preview_hovered_) {
            preview_->Dismiss();
            UpdateReveal();
        }
    }
}

// ---------------------------------------------------------------------------- model

void Dock::OnSystemStateDirty() {
    if (auto s = tracker_.state.Consume()) Merge(std::move(*s));
}

void Dock::Merge(sys::TaskState state) {
    std::vector<Item> next;
    next.reserve(state.apps.size() + items_.size());
    for (auto& app : state.apps) {
        auto it = std::find_if(items_.begin(), items_.end(), [&](const Item& i) { return !i.gone && i.app.id == app.id; });
        Item item;
        if (it != items_.end()) {
            item = std::move(*it);
            it->gone = true;
            it->app.id.clear();  // consumed
        }
        item.app = std::move(app);
        item.gone = false;
        item.presence.SetTarget(1.0f);
        next.push_back(std::move(item));
    }
    // Apps that vanished shrink out where they were.
    for (size_t i = 0; i < items_.size(); ++i) {
        Item& old = items_[i];
        if (old.app.id.empty()) continue;
        old.gone = true;
        old.presence.SetTarget(0.0f);
        next.insert(next.begin() + static_cast<std::ptrdiff_t>(std::min(i, next.size())), std::move(old));
    }
    items_ = std::move(next);
    pinned_count_ = state.pinned_count;

    if (preview_ && preview_->IsOpen()) {
        for (const auto& item : items_) {
            if (!item.gone && preview_->IsOpenFor(item.app.id)) preview_->Update(item.app);
        }
    }
    Relayout();
    RequestFrame();
}

bool Dock::IsActiveApp(const sys::AppEntry& app) const {
    const HWND fg = GetForegroundWindow();
    return std::any_of(app.windows.begin(), app.windows.end(), [&](const sys::TrackedWindow& w) {
        return w.hwnd == fg;
    });
}

void Dock::SavePins() const {
    const std::wstring path = PinsPath();
    std::ofstream out(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    for (const auto& p : pins_) {
        out << ToUtf8(p.id) << '\t' << ToUtf8(p.launch) << '\t' << ToUtf8(p.name) << '\t' << ToUtf8(p.exe) << "\n";
    }
}

void Dock::TogglePin(size_t index) {
    if (index >= items_.size()) return;
    const sys::AppEntry& app = items_[index].app;
    auto it = std::find_if(pins_.begin(), pins_.end(), [&](const sys::PinnedApp& p) { return p.id == app.id; });
    if (it != pins_.end()) {
        pins_.erase(it);
    } else {
        pins_.push_back({app.id, app.launch, app.name, app.exe_path});
    }
    SavePins();
    tracker_.SetPins(pins_);
}

void Dock::ClickApp(size_t index) {
    if (index >= items_.size()) return;
    const sys::AppEntry& app = items_[index].app;
    if (app.windows.empty()) {
        sys::LaunchShell(app.launch.c_str());
        return;
    }
    const size_t n = app.windows.size();
    const HWND fg = GetForegroundWindow();
    const bool active = std::any_of(app.windows.begin(), app.windows.end(), [&](const auto& w) { return w.hwnd == fg; });
    if (n == 1 && active) {
        ShowWindowAsync(app.windows[0].hwnd, SW_MINIMIZE);  // the taskbar's own behaviour
        return;
    }
    size_t& last = last_focused_[app.id];
    // Not in front yet: bring its most recent window (top of the z-order, end of the list).
    last = active ? (last + 1) % n : n - 1;
    if (preview_) preview_->Dismiss();
    sys::ActivateWindow(app.windows[last].hwnd);
}

// ---------------------------------------------------------------------------- input

Dock::Hit Dock::HitTest(float x, float y, size_t* index) const {
    const float offset = (1.0f - reveal_.value) * kWindowHeight;
    if (y < kElev + offset || y > kWindowHeight - kGaps + offset) return Hit::None;
    for (size_t i = 0; i < items_.size(); ++i) {
        const auto& it = items_[i];
        if (!it.gone && x >= it.rect.left && x < it.rect.right) {
            if (index) *index = i;
            return Hit::App;
        }
    }
    if (Contains(pin_rect_, x, y)) return Hit::Pin;
    if (Contains(apps_rect_, x, y)) return Hit::Apps;
    return Hit::None;
}

void Dock::OnPointerMove(float x, float y) {
    hovered_ = true;
    size_t index = 0;
    const Hit hit = HitTest(x, y, &index);
    const bool changed = hit != hover_hit_ || index != hover_index_;
    hover_hit_ = hit;
    hover_index_ = index;
    pin_hover_.SetTarget(hit == Hit::Pin ? 1.0f : 0.0f);
    apps_hover_.SetTarget(hit == Hit::Apps ? 1.0f : 0.0f);
    for (size_t i = 0; i < items_.size(); ++i) {
        items_[i].hover.SetTarget(hit == Hit::App && i == index ? 1.0f : 0.0f);
    }
    if (changed) ScheduleHoverPreview();
    UpdateReveal();
    RequestFrame();
}

void Dock::OnPointerLeave() {
    hovered_ = false;
    hover_hit_ = Hit::None;
    pin_hover_.SetTarget(0.0f);
    apps_hover_.SetTarget(0.0f);
    for (auto& it : items_) it.hover.SetTarget(0.0f);
    ScheduleHoverPreview();
    UpdateReveal();
    RequestFrame();
}

void Dock::OnPointerDown(PointerButton, float x, float y) {
    pressed_hit_ = HitTest(x, y, &pressed_index_);
    RequestFrame();
}

void Dock::OnPointerUp(PointerButton button, float x, float y) {
    size_t index = 0;
    const Hit hit = HitTest(x, y, &index);
    const Hit pressed = pressed_hit_;
    pressed_hit_ = Hit::None;
    RequestFrame();
    if (hit != pressed || (hit == Hit::App && index != pressed_index_)) return;

    switch (hit) {
        case Hit::Pin:
            SetPinned(!pinned_);
            if (on_pinned) on_pinned(pinned_);
            break;
        case Hit::App:
            if (button == PointerButton::Left) ClickApp(index);
            else if (button == PointerButton::Middle) sys::LaunchShell(items_[index].app.launch.c_str());
            else if (button == PointerButton::Right) TogglePin(index);
            break;
        case Hit::Apps:
            if (on_apps) on_apps();
            else TapKey(VK_LWIN);
            break;
        case Hit::None:
            break;
    }
}

bool Dock::OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    if (msg == sys::WindowTracker::ShellHookMessage()) {
        const WPARAM code = wp & 0x7FFF;
        if (code == HSHELL_WINDOWACTIVATED) {
            foreground_ = reinterpret_cast<HWND>(lp);
            if (IsVisible()) RequestFrame();
        }
        if (code == HSHELL_WINDOWCREATED || code == HSHELL_WINDOWDESTROYED || code == HSHELL_REDRAW ||
            code == HSHELL_WINDOWACTIVATED || code == HSHELL_WINDOWREPLACED) {
            tracker_.RequestRefresh();
        }
        result = 0;
        return true;
    }
    switch (msg) {
        case sys::AppBar::kCallbackMessage:
            if (wp == ABN_POSCHANGED) Reposition();
            result = 0;
            return true;
        case WM_WINDOWPOSCHANGED:
            appbar_.OnWindowPosChanged();
            return false;
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:  // work area changes (taskbar moved or resized)
            if (msg == WM_DISPLAYCHANGE || wp == SPI_SETWORKAREA) Reposition();
            return false;
        case WM_DPICHANGED:
            SetDpi(HIWORD(wp));
            Reposition();
            result = 0;
            return true;
        case WM_DESTROY:
            DeregisterShellHookWindow(Hwnd());
            appbar_.Unregister();
            return false;
        default:
            return false;
    }
}

// ---------------------------------------------------------------------------- render

bool Dock::OnTick(float dt) {
    bool active = false;
    for (SpringValue* s : {&reveal_, &pin_hover_, &pin_on_, &apps_hover_}) active |= s->Step(dt);
    bool items_moving = false;
    for (auto& it : items_) {
        items_moving |= it.presence.Step(dt);
        active |= it.hover.Step(dt);
    }
    active |= items_moving;
    if (!items_moving) {
        const size_t before = items_.size();
        items_.erase(std::remove_if(items_.begin(), items_.end(), [](const Item& i) { return i.gone && i.presence.value <= 0.001f; }),
                     items_.end());
        if (items_.size() != before) hover_hit_ = Hit::None;  // indices shifted
        Relayout();  // shrink the window once animations settle (no-op if unchanged)
    }
    if (reveal_.target <= 0.0f && reveal_.value <= 0.001f && !active && IsVisible()) {
        Hide();
        ReleaseGpuSurface();  // lazy surface: no VRAM while the dock is away
        return false;
    }
    return active;
}

ID2D1Bitmap1* Dock::IconBitmap(ID2D1DeviceContext5* ctx, const sys::AppEntry& app) {
    if (!app.icon || app.icon->width <= 0) return nullptr;
    Icon& icon = icons_[app.id];
    const uint64_t gen = GpuContext::Get().Generation();
    if (icon.source != app.icon || icon.generation != gen || !icon.mono) {
        // `mono` holds the bitmap in use: ii's desaturated icon, or the original colors.
        icon = Icon{};
        icon.source = app.icon;
        icon.generation = gen;
        const auto props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        const D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT32>(app.icon->width), static_cast<UINT32>(app.icon->height));
        const auto& pixels = monochrome_ ? app.icon->mono : app.icon->color;
        ctx->CreateBitmap(size, pixels.data(), size.width * 4, props, &icon.mono);
    }
    return icon.mono.Get();
}

void Dock::OnRender(ID2D1DeviceContext5* ctx, float w, float) {
    Painter p(ctx);
    const float offset = std::round((1.0f - reveal_.value) * kWindowHeight);

    // Animated content width (presence springs) so apps grow and shrink in place.
    bool any_pinned = false;
    float unpinned_presence = 0.0f;
    for (const auto& it : items_) {
        if (it.app.pinned) any_pinned = true;
        else unpinned_presence = std::max(unpinned_presence, std::clamp(it.presence.value, 0.0f, 1.0f));
    }
    const float content = ContentWidth(true);
    const float bg_w = content + 2 * kPad;
    const float left = std::round((w - bg_w) * 0.5f);
    const D2D1_RECT_F bg = D2D1::RectF(left, kElev + offset, left + bg_w, kWindowHeight - kGaps + offset);
    const float cy = (bg.top + bg.bottom) * 0.5f;

    p.Shadow(bg, iis::rounding::kLarge, ColorRgba{0, 0, 0, 0.40f});
    p.FillRoundRect(bg, iis::rounding::kLarge, colors_.layer0);
    p.StrokeRoundRect(bg, iis::rounding::kLarge, colors_.layer0_border, 1.0f);

    float x = bg.left + kPad;

    // Start ("apps") button: first, as Windows' Start, or last, as in ii.
    auto draw_start = [&] {
        const D2D1_RECT_F r = D2D1::RectF(x, cy - kButton * 0.5f, x + kButton, cy + kButton * 0.5f);
        apps_rect_ = r;
        p.FillRoundRect(r, iis::rounding::kNormal, pressed_hit_ == Hit::Apps ? colors_.layer1_active : Over(colors_.layer1_hover, apps_hover_.value));
        DrawStartIcon(p, start_icon_, (r.left + r.right) * 0.5f, cy, kButton * 0.5f, colors_.on_layer0);
        x = r.right;
    };
    // Pin toggle
    auto draw_pin = [&] {
        const D2D1_RECT_F r = D2D1::RectF(x, cy - kPinButton * 0.5f, x + kPinButton, cy + kPinButton * 0.5f);
        pin_rect_ = r;
        p.FillRoundRect(r, iis::rounding::kNormal, pressed_hit_ == Hit::Pin ? colors_.layer1_active : Over(colors_.layer1_hover, pin_hover_.value));
        p.FillRoundRect(r, iis::rounding::kNormal, Over(colors_.primary, pin_on_.value));
        const ColorRgba fg = ColorRgba::Lerp(colors_.on_layer0, colors_.on_primary, pin_on_.value);
        p.Icon(L"keep", (r.left + r.right) * 0.5f, cy, iis::font_size::kLarger, fg, pin_on_.value);
        x = r.right;
    };

    auto separator = [&](float sx, float alpha) {
        p.FillRect(D2D1::RectF(sx, cy - 8.0f, sx + 1.0f, cy + 8.0f), Over(colors_.outline_variant, alpha));
    };
    start_left_ ? draw_start() : draw_pin();
    x += kRowSpacing;
    separator(x, 1.0f);
    x += 1.0f + kRowSpacing;

    // Apps
    bool separator_drawn = false;
    for (size_t idx = 0; idx < items_.size(); ++idx) {
        Item& it = items_[idx];
        const float pv = std::clamp(it.presence.value, 0.0f, 1.0f);
        if (!it.app.pinned && any_pinned && !separator_drawn) {
            separator_drawn = true;
            x += kAppSpacing * unpinned_presence;
            separator(x, unpinned_presence);
            x += (1.0f + kAppSpacing) * unpinned_presence;
        }
        const float bw = kButton * pv;
        it.rect = D2D1::RectF(x, cy - kButton * 0.5f, x + bw, cy + kButton * 0.5f);
        if (pv > 0.01f) {
            p.Ctx()->PushAxisAlignedClip(it.rect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            p.PushOpacity(pv);
            const D2D1_RECT_F full = D2D1::RectF(x + (bw - kButton) * 0.5f, it.rect.top, x + (bw + kButton) * 0.5f, it.rect.bottom);
            const bool pressed = pressed_hit_ == Hit::App && idx == pressed_index_;
            p.FillRoundRect(full, iis::rounding::kNormal, pressed ? colors_.layer1_active : Over(colors_.layer1_hover, it.hover.value));

            const float icx = (full.left + full.right) * 0.5f;
            const float icon_top = full.top + (kButton - (kIconSize + 2.0f + kDotH)) * 0.5f;
            const D2D1_RECT_F icon_rect = D2D1::RectF(icx - kIconSize * 0.5f, icon_top, icx + kIconSize * 0.5f, icon_top + kIconSize);
            if (ID2D1Bitmap1* bmp = IconBitmap(ctx, it.app)) {
                p.DrawBitmap(bmp, icon_rect);
                p.TintBitmap(bmp, icon_rect, colors_.primary.WithAlpha(0.10f));  // ii: ColorOverlay primary @ 10%
            } else {
                p.FillRoundRect(icon_rect, iis::rounding::kSmall, colors_.secondary_container);
                p.Icon(L"apps", icx, (icon_rect.top + icon_rect.bottom) * 0.5f, 22.0f, colors_.on_secondary_container);
            }

            // Window count dots: up to three; dashes when <= 3 windows, dots beyond.
            const size_t n = it.app.windows.size();
            if (n > 0) {
                const size_t shown = std::min<size_t>(n, 3);
                const float dw = n <= 3 ? kDotW : kDotH;
                const float total = shown * dw + (shown - 1) * 3.0f;
                float dx = icx - total * 0.5f;
                const float dy = icon_rect.bottom + 2.0f;
                const ColorRgba dc = IsActiveApp(it.app) ? colors_.primary : colors_.on_layer0.Transparentize(0.4f);
                for (size_t d = 0; d < shown; ++d) {
                    p.FillRoundRect(D2D1::RectF(dx, dy, dx + dw, dy + kDotH), iis::rounding::kFull, dc);
                    dx += dw + 3.0f;
                }
            }
            p.PopLayer();
            p.Ctx()->PopAxisAlignedClip();
        }
        x += (kButton + kAppSpacing) * pv;
    }
    if (std::any_of(items_.begin(), items_.end(), [](const Item& i) { return i.presence.value > 0.0f; })) x -= kAppSpacing;
    x += kRowSpacing;

    separator(x, 1.0f);
    x += 1.0f + kRowSpacing;
    start_left_ ? draw_pin() : draw_start();
}

} // namespace loom::shell
