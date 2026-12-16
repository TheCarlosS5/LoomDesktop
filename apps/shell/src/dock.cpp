#include "dock.h"
#include "seasonal.h"
#include "shell_layout.h"
#include "start_icons.h"

#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/sys/system_info.h"
#include "loom/sys/secrets.h"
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
/// Hiding slides the dock off its screen edge: down at the bottom, up at the top.
float SlideDir() { return g_flipped ? -1.0f : 1.0f; }
constexpr float kPad = 5.0f;
constexpr float kRowSpacing = 3.0f;
constexpr float kAppSpacing = 2.0f;
constexpr float kButton = 50.0f;
constexpr float kPinButton = 35.0f;
constexpr float kIconSize = 35.0f;
constexpr float kDotW = 10.0f;
constexpr float kDotH = 4.0f;
// macOS-style zoom: the button under the pointer grows to kMagMax, its neighbours less,
// within kMagRange (dock units).
constexpr float kMagMax = 1.6f;
constexpr float kMagRange = 140.0f;
constexpr float kMagHead = (kMagMax - 1.0f) * kButton + 6.0f;  // room above the bar
constexpr float kMagExtraW = 150.0f;                           // and beside it
constexpr float kPi = 3.14159265f;

// Preview popup (compact, sharp DWM thumbnails preserving exact aspect ratio)
constexpr float kPreviewMaxW = 212.0f;
constexpr float kPreviewMaxH = 132.0f;
constexpr float kPreviewControls = 26.0f;
constexpr float kPreviewPad = 5.0f;
constexpr size_t kPreviewMaxWindows = 8;

constexpr UINT_PTR kHideTimer = 1;
constexpr UINT_PTR kPreviewTimer = 2;
constexpr UINT_PTR kEdgeTimer = 3;

bool DockSpanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* DT(const wchar_t* en, const wchar_t* es) { return DockSpanish() ? es : en; }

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
        // Source size is in physical pixels of that window: fit cleanly into the compact preview box.
        const float sw = std::max(1.0f, static_cast<float>(t.source.cx));
        const float sh = std::max(1.0f, static_cast<float>(t.source.cy));
        const float s = std::min(kPreviewMaxW / sw, kPreviewMaxH / sh);
        const float tw = std::max(118.0f, std::round(sw * s));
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
    // `bottom_y` is the dock's edge facing the screen: the preview opens above a bottom dock and
    // below a top one.
    SetBounds(x, g_flipped ? bottom_y : bottom_y - h, w, h);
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
        SetBounds(cx - w / 2, g_flipped ? r.top : r.bottom - h, w, h);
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
    if (macos_mode_) {
        p.GlassPanel(bg, 16.0f, colors_.layer0, dark_, 0.78f, true);
    } else {
        p.Shadow(bg, iis::rounding::kNormal, ColorRgba{0, 0, 0, 0.45f});
        p.FillRoundRect(bg, iis::rounding::kNormal, SurfaceFill(colors_.layer2));
    }

    for (size_t i = 0; i < thumbs_.size(); ++i) {
        const Thumb& t = thumbs_[i];
        const bool hovered = static_cast<int>(i) == hover_;
        if (hovered) {
            const bool pressed = pressed_ == static_cast<int>(i) && !pressed_close_;
            p.FillRoundRect(Inset(t.item, -3, -3), iis::rounding::kSmall, pressed ? colors_.layer2_active : colors_.layer2_hover);
        }
        p.Text(t.title, D2D1::RectF(t.item.left + 5, t.item.top, t.close.left - 2, t.close.bottom), colors_.on_layer2,
               FontSpec{fonts::kMain, 11.5f, 500.0f, -1.0f});
        if (hovered && hover_close_) {
            p.FillRoundRect(t.close, iis::rounding::kFull, pressed_ == static_cast<int>(i) && pressed_close_ ? colors_.layer2_active : colors_.layer2_hover.Mix(colors_.on_layer2, 0.9f));
        }
        p.Icon(L"close", (t.close.left + t.close.right) * 0.5f, (t.close.top + t.close.bottom) * 0.5f,
               15.0f, colors_.on_layer2);
        // Under the live thumbnail; shows for windows DWM cannot preview (minimized ones).
        p.FillRoundRect(t.image, iis::rounding::kSmall, colors_.layer1);
    }
    p.PopLayer();
    PushThumbProperties();
}

// ======================================================================================
// DockContextMenu

void DockContextMenu::SetColors(const iis::Colors& c) {
    colors_ = c;
    if (IsVisible()) RequestFrame();
}

void DockContextMenu::Present(const sys::AppEntry& app, int anchor_x, int bottom_y, const RECT& work_area) {
    app_ = app;
    rows_.clear();
    hover_ = -1;
    pressed_ = -1;

    const bool running = !app_.windows.empty();
    rows_.push_back({Action::Launch, L"open_in_new",
                     running ? DT(L"New window", L"Nueva ventana") : DT(L"Open", L"Abrir"), false, {}});
    rows_.push_back({Action::TogglePin, app_.pinned ? L"keep_off" : L"keep",
                     app_.pinned ? DT(L"Unpin from dock", L"Desfijar del dock") : DT(L"Pin to dock", L"Fijar en el dock"),
                     false, {}});
    if (running) {
        const HWND fg = GetForegroundWindow();
        const bool is_front = std::any_of(app_.windows.begin(), app_.windows.end(),
                                          [fg](const sys::TrackedWindow& w) { return w.hwnd == fg; });
        rows_.push_back({Action::MinimizeOrFocus, is_front ? L"minimize" : L"open_in_full",
                         is_front ? DT(L"Minimize", L"Minimizar") : DT(L"Bring to front", L"Traer al frente"),
                         false, {}});
    }
    if (!app_.exe_path.empty()) {
        rows_.push_back({Action::OpenLocation, L"folder_open",
                         DT(L"Open file location", L"Abrir ubicación"), false, {}});
    }
    if (running) {
        const std::wstring close_lbl = app_.windows.size() > 1
            ? (std::wstring(DT(L"Close all (", L"Cerrar todas (")) + std::to_wstring(app_.windows.size()) + L")")
            : std::wstring(DT(L"Close window", L"Cerrar ventana"));
        rows_.push_back({Action::CloseAll, L"close", close_lbl, true, {}});
    }

    constexpr float kMenuW = 224.0f;
    constexpr float kHeadH = 30.0f;
    constexpr float kRowH = 34.0f;
    constexpr float kPadM = 8.0f;
    content_w_ = kMenuW;
    content_h_ = kPadM + kHeadH + 4.0f + static_cast<float>(rows_.size()) * kRowH + kPadM;
    float y = kElev + kPadM + kHeadH + 4.0f;
    for (Row& row : rows_) {
        row.rect = D2D1::RectF(kElev + kPadM, y, kElev + content_w_ - kPadM, y + kRowH - 2.0f);
        y += kRowH;
    }

    if (!Hwnd()) {
        HMONITOR mon = MonitorFromPoint(POINT{anchor_x, bottom_y}, MONITOR_DEFAULTTONEAREST);
        WindowOptions opts;
        opts.no_activate = false;
        opts.topmost = true;
        if (!Create(L"LoomDesktop Dock Menu", 0, 0, 1, 1, loom::m3e::LoomDpiForMonitor(mon), opts)) return;
    }
    const float scale = DpiScale();
    const int w = static_cast<int>(std::lround((content_w_ + 2.0f * kElev) * scale));
    const int h = static_cast<int>(std::lround((content_h_ + 2.0f * kElev) * scale));
    const int x = std::clamp(anchor_x - w / 2, static_cast<int>(work_area.left),
                             std::max(static_cast<int>(work_area.left), static_cast<int>(work_area.right) - w));
    const int top_y = g_flipped ? std::min(static_cast<int>(work_area.bottom) - h, bottom_y)
                                : std::max(static_cast<int>(work_area.top), bottom_y - h);
    SetBounds(x, top_y, w, h);
    open_ = true;
    alpha_.Snap(0.18f);
    alpha_.SetTarget(1.0f);
    ShowActivated();
    SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    RequestFrame();
}

void DockContextMenu::Dismiss() {
    if (!open_) return;
    open_ = false;
    hover_ = -1;
    pressed_ = -1;
    alpha_.SetTarget(0.0f);
    RequestFrame();
    dock_.OnMenuClosed();
}

bool DockContextMenu::OnTick(float dt) {
    const bool active = alpha_.Step(dt);
    if (!open_ && !active && alpha_.value <= 0.01f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return active;
}

void DockContextMenu::OnPointerMove(float x, float y) {
    int h = -1;
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (Contains(rows_[i].rect, x, y)) {
            h = static_cast<int>(i);
            break;
        }
    }
    if (h != hover_) {
        hover_ = h;
        RequestFrame();
    }
}

void DockContextMenu::OnPointerLeave() {
    if (hover_ != -1) {
        hover_ = -1;
        RequestFrame();
    }
}

void DockContextMenu::OnPointerDown(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    pressed_ = -1;
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (Contains(rows_[i].rect, x, y)) {
            pressed_ = static_cast<int>(i);
            break;
        }
    }
    RequestFrame();
}

void DockContextMenu::OnPointerUp(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    const int was = pressed_;
    pressed_ = -1;
    int hit = -1;
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (Contains(rows_[i].rect, x, y)) {
            hit = static_cast<int>(i);
            break;
        }
    }
    if (hit < 0 || hit != was) {
        RequestFrame();
        return;
    }
    const Action act = rows_[static_cast<size_t>(hit)].action;
    const sys::AppEntry app = app_;
    Dismiss();
    switch (act) {
        case Action::Launch:
            if (!app.launch.empty()) sys::LaunchShell(app.launch.c_str());
            else if (!app.exe_path.empty()) sys::LaunchShell(app.exe_path.c_str());
            break;
        case Action::TogglePin:
            dock_.TogglePinById(app.id);
            break;
        case Action::MinimizeOrFocus:
            if (!app.windows.empty()) {
                const HWND fg = GetForegroundWindow();
                const bool is_front = std::any_of(app.windows.begin(), app.windows.end(),
                                                  [fg](const sys::TrackedWindow& w) { return w.hwnd == fg; });
                if (is_front) {
                    for (const auto& w : app.windows) sys::MinimizeWindow(w.hwnd);
                } else {
                    sys::ActivateWindow(app.windows.back().hwnd);
                }
            }
            break;
        case Action::OpenLocation:
            if (!app.exe_path.empty()) {
                const std::wstring arg = L"/select,\"" + app.exe_path + L"\"";
                ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
            }
            break;
        case Action::CloseAll:
            for (const auto& w : app.windows) sys::RequestClose(w.hwnd);
            break;
    }
}

void DockContextMenu::OnKeyDown(UINT vk) {
    if (vk == VK_ESCAPE) Dismiss();
}

bool DockContextMenu::OnMessage(UINT msg, WPARAM wp, LPARAM, LRESULT&) {
    if (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE && open_) {
        Dismiss();
    }
    return false;
}

void DockContextMenu::OnRender(ID2D1DeviceContext5* ctx, float, float) {
    Painter p(ctx);
    const float v = std::clamp(alpha_.value, 0.0f, 1.0f);
    const D2D1_RECT_F bg = D2D1::RectF(kElev, kElev, kElev + content_w_, kElev + content_h_);
    const float rad = macos_mode_ ? 16.0f : iis::rounding::kNormal;
    const float dy = (1.0f - v) * 8.0f;
    ctx->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, dy));
    p.PushOpacity(v);
    if (macos_mode_) {
        p.GlassPanel(bg, rad, colors_.layer0, dark_, 0.90f, true);
    } else {
        p.Shadow(bg, rad, ColorRgba{0, 0, 0, 0.48f}, 10.0f, 3.0f);
        p.FillRoundRect(bg, rad, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(bg, rad, colors_.layer0_border, 1.0f);
    }

    // App name header + subtle status badge
    const D2D1_RECT_F head = D2D1::RectF(bg.left + 12.0f, bg.top + 8.0f, bg.right - 12.0f, bg.top + 34.0f);
    const std::wstring title = app_.name.empty() ? DT(L"Application", L"Aplicación") : app_.name;
    p.Text(title, D2D1::RectF(head.left, head.top, head.right - 56.0f, head.bottom),
           colors_.on_layer0, FontSpec{fonts::kMain, 12.5f, 700.0f, -1.0f});
    const std::wstring sub = !app_.windows.empty()
        ? (std::to_wstring(app_.windows.size()) + (app_.windows.size() == 1 ? DT(L" win", L" vent.") : DT(L" wins", L" vents.")))
        : (app_.pinned ? DT(L"Pinned", L"Fijada") : L"");
    if (!sub.empty()) {
        p.Text(sub, D2D1::RectF(head.right - 56.0f, head.top, head.right, head.bottom),
               colors_.subtext, FontSpec{fonts::kMain, 11.0f, 500.0f, -1.0f}, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    p.FillRect(D2D1::RectF(bg.left + 10.0f, bg.top + 37.0f, bg.right - 10.0f, bg.top + 38.0f),
               colors_.outline_variant.WithAlpha(0.45f));

    for (size_t i = 0; i < rows_.size(); ++i) {
        const Row& row = rows_[i];
        const bool hov = static_cast<int>(i) == hover_;
        const bool prs = static_cast<int>(i) == pressed_;
        if (hov || prs) {
            const ColorRgba hbg = row.destructive
                ? colors_.error.WithAlpha(prs ? 0.24f : 0.16f)
                : (macos_mode_ ? ColorRgba{0.04f, 0.52f, 1.0f, prs ? 0.85f : 0.72f}
                               : (prs ? colors_.layer1_active : colors_.layer1_hover));
            p.FillRoundRect(row.rect, macos_mode_ ? 8.0f : iis::rounding::kSmall, hbg);
        }
        const ColorRgba fg = row.destructive
            ? (hov ? colors_.error : colors_.on_layer0)
            : ((hov && macos_mode_) ? ColorRgba{1.0f, 1.0f, 1.0f, 1.0f} : colors_.on_layer0);
        const float rcy = (row.rect.top + row.rect.bottom) * 0.5f;
        p.Icon(row.icon, row.rect.left + 16.0f, rcy, 17.5f, fg, 0.0f);
        p.Text(row.label, D2D1::RectF(row.rect.left + 32.0f, row.rect.top, row.rect.right - 8.0f, row.rect.bottom),
               fg, FontSpec{fonts::kMain, 12.5f, 500.0f, -1.0f});
    }

    p.PopLayer();
    ctx->SetTransform(D2D1::Matrix3x2F::Identity());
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
    dpi = loom::m3e::LoomDpiForMonitor(monitor);
    (void)dpi_y;
    const float scale = static_cast<float>(dpi) / 96.0f * size_;
    const int h = static_cast<int>(std::lround(kWindowHeight * scale));
    const int w = static_cast<int>(std::lround(300.0f * scale));
    if (!Create(L"LoomDesktop Dock", mi.rcWork.left, mi.rcWork.bottom - h, w, h, dpi)) return false;
    window_width_px_ = w;

    preview_ = std::make_unique<DockPreview>(*this);
    preview_->SetColors(colors_);
    menu_ = std::make_unique<DockContextMenu>(*this);
    menu_->SetColors(colors_);

    // An auto-hiding bottom taskbar reveals itself from that edge: leave it alone.
    bool auto_hide = false;
    if (taskbar_hidden || !(sys::AppBar::TaskbarEdge(&auto_hide) == ABE_BOTTOM && auto_hide)) {
        edge_ = std::make_unique<DockEdgeTrigger>(*this);
        const int strip = std::max(2, static_cast<int>(std::lround(2.0f * scale)));
        const int edge_y = g_flipped ? mi.rcWork.top : mi.rcWork.bottom - strip;
        if (edge_->Create(L"LoomDesktop Dock Edge", mi.rcWork.left, edge_y, w, strip, dpi)) {
            edge_->Show();
        }
    }

    // Big enough for the largest dock size and the zoom; drawn down with high-quality filtering.
    const int icon_px = std::clamp(static_cast<int>(std::lround(kIconSize * static_cast<float>(dpi) / 96.0f * 2.4f)), 32, 256);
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
    if (menu_) menu_->SetColors(colors);
    if (IsVisible()) RequestFrame();
}

void Dock::SetForeground(const sys::ActiveWindowInfo& info) {
    if (info.shell_overlay != shell_overlay_) {
        shell_overlay_ = info.shell_overlay;
        if (shell_overlay_ && preview_) preview_->Dismiss();
        if (shell_overlay_ && menu_) menu_->Dismiss();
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
    const bool hide_now = !enabled_ || (fullscreen_hidden_ && !start_open_);
    if (hide_now) {
        if (preview_) preview_->Dismiss();
        if (menu_) menu_->Dismiss();
        reveal_.Snap(0.0f);
        Hide();
        if (edge_) edge_->Hide();
        if (!enabled_ && pinned_) {
            appbar_.Unregister();  // give the reserved space back
            g_dock_reserve = RECT{};
            g_dock_bar = RECT{};
            if (on_layout_changed) on_layout_changed();
        }
    } else {
        if (edge_ && !pinned_ && !fullscreen_hidden_) edge_->Show();
        if (pinned_ && !fullscreen_hidden_) {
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
    if (start_open_ == open) return;
    start_open_ = open;
    if (fullscreen_hidden_) {
        ApplySuppression();
    } else {
        UpdateReveal();
    }
    if (open && enabled_ && Hwnd()) {
        SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

void Dock::SetSize(int percent) {
    const float size = static_cast<float>(std::clamp(percent, 60, 160)) / 100.0f;
    if (std::fabs(size - size_) < 0.001f) return;
    size_ = size;
    eff_scale_ = size;
    if (!Hwnd()) return;  // Init creates the window at this size
    window_width_px_ = 0;
    Relayout();
    Reposition();
    RequestFrame();
}

void Dock::ApplyLayout() {
    if (!Hwnd()) return;
    if (preview_) preview_->Dismiss();
    SetMagnify(magnify_pref_);
    window_width_px_ = 0;
    Relayout();
    Reposition();
    UpdateReveal();
    RequestFrame();
}

void Dock::SetMagnify(bool on) {
    magnify_pref_ = on;
    on = on && !g_flipped;  // the zoom grows away from the edge: no room under the screen's top
    if (on != magnify_) {
        magnify_ = on;
        if (!on) grown_ = false;
        window_width_px_ = 0;
        if (Hwnd()) Relayout();
    }
    UpdateMagnify();
    RequestFrame();
}

void Dock::SetChristmas(bool on) {
    if (on == christmas_) return;
    christmas_ = on;
    RequestFrame();
}

void Dock::SetMacOsMode(bool on, bool dark) {
    if (macos_mode_ == on && dark_ == dark) return;
    macos_mode_ = on;
    dark_ = dark;
    if (preview_) preview_->SetMacOsMode(on, dark);
    if (menu_) menu_->SetMacOsMode(on, dark);
    const SpringSpec spec = on ? SpringSpec{460.0f, 0.72f} : iis::motion::kElementMoveFast;
    apps_mag_.spec = spec;
    for (auto& it : items_) it.mag.spec = spec;
    if (IsVisible()) RequestFrame();
}

void Dock::Grow(bool on) {
    if (on == grown_) return;
    grown_ = on;
    ApplyHitRegion();
}

void Dock::ApplyHitRegion() {
    if (!Hwnd()) return;
    if (!magnify_ || grown_) {
        SetWindowRgn(Hwnd(), nullptr, TRUE);
        return;
    }
    RECT r{};
    GetWindowRect(Hwnd(), &r);
    const int win_w = r.right - r.left, win_h = r.bottom - r.top;
    const float scale = U();
    const int bar_w = static_cast<int>(std::ceil((std::max(ContentWidth(false), ContentWidth(true)) + 2 * kPad + 2 * kElev) * scale)) + 2;
    const int bar_h = static_cast<int>(std::ceil(kWindowHeight * scale));
    const int x0 = std::max(0, (win_w - bar_w) / 2);
    // The system owns the region once set.
    SetWindowRgn(Hwnd(), CreateRectRgn(x0, std::max(0, win_h - bar_h), std::min(win_w, x0 + bar_w), win_h), TRUE);
}

void Dock::UpdateFitScale(int monitor_w_px) {
    const float dpi_scale = std::max(0.5f, DpiScale());
    const float monitor_w_dip = static_cast<float>(monitor_w_px) / dpi_scale;
    const float max_pill_dip = std::max(160.0f, monitor_w_dip - 16.0f);
    const float raw_pill = std::max(ContentWidth(false), ContentWidth(true)) + 2.0f * kPad;
    if (raw_pill > 0.0f && raw_pill * size_ > max_pill_dip) {
        eff_scale_ = std::max(0.25f, max_pill_dip / raw_pill);
    } else {
        eff_scale_ = size_;
    }
    const float slack = std::max(0.0f, max_pill_dip - raw_pill * eff_scale_);
    mag_gain_ = magnify_ ? std::clamp(slack / (kMagExtraW * eff_scale_), 0.0f, 1.0f) : 0.0f;
}

void Dock::UpdateMagnify() {
    const bool on = magnify_ && hovered_ && pointer_x_ >= 0.0f && mag_gain_ > 0.01f;
    const float peak = 1.0f + (kMagMax - 1.0f) * mag_gain_;
    auto zoom = [&](float base_cx) {
        if (!on) return 1.0f;
        const float d = std::fabs(pointer_x_ - base_cx);
        if (d >= kMagRange) return 1.0f;
        const float c = std::cos(d / kMagRange * kPi * 0.5f);
        return 1.0f + (peak - 1.0f) * c * c;
    };
    for (auto& it : items_) it.mag.SetTarget(it.gone ? 1.0f : zoom(it.base_cx));
    apps_mag_.SetTarget(zoom(apps_base_cx_));
}

bool Dock::WantShown() const {
    return pinned_ || hovered_ || preview_hovered_ || edge_hovered_ || desktop_focused_ || start_open_ ||
           drag_active_ || (preview_ && preview_->IsOpen()) || (menu_ && menu_->IsOpen());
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

void Dock::SetIconShape(int shape) {
    shape = std::clamp(shape, 0, 3);
    if (shape == icon_shape_) return;
    icon_shape_ = shape;
    if (IsVisible()) RequestFrame();
}

void Dock::DrawIconPlate(Painter& p, D2D1_RECT_F r) {
    // macOS: white plates, as Big Sur icons. M3E: the theme's tonal containers (Android themed icons).
    const ColorRgba plate = macos_mode_ ? ColorRgba{0.97f, 0.97f, 0.98f, 1.0f}
                                        : (monochrome_ ? colors_.primary_container : colors_.secondary_container);
    const float side = std::min(r.right - r.left, r.bottom - r.top);
    const float cx = (r.left + r.right) * 0.5f, cy = (r.top + r.bottom) * 0.5f;
    if (icon_shape_ == 1) {
        p.FillCircle(cx, cy, side * 0.5f, plate);
        return;
    }
    if (icon_shape_ == 3) {
        p.FillRoundRect(r, side * 0.24f, plate);
        return;
    }
    ID2D1DeviceContext5* ctx = p.Ctx();
    const uint64_t gen = GpuContext::Get().Generation();
    if (!squircle_ || squircle_gen_ != gen) {
        squircle_.Reset();
        squircle_gen_ = gen;
        Microsoft::WRL::ComPtr<ID2D1Factory> factory;
        ctx->GetFactory(&factory);
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (factory && SUCCEEDED(factory->CreatePathGeometry(&squircle_)) && SUCCEEDED(squircle_->Open(&sink))) {
            constexpr int kSteps = 96;
            for (int i = 0; i <= kSteps; ++i) {
                const float t = 2.0f * kPi * static_cast<float>(i) / kSteps;
                const float c = std::cos(t), s = std::sin(t);
                // Superellipse n = 5: x = sign(c)|c|^(2/5), y = sign(s)|s|^(2/5).
                const D2D1_POINT_2F pt{std::copysign(std::pow(std::fabs(c), 0.4f), c), std::copysign(std::pow(std::fabs(s), 0.4f), s)};
                if (i == 0) sink->BeginFigure(pt, D2D1_FIGURE_BEGIN_FILLED);
                else sink->AddLine(pt);
            }
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            if (FAILED(sink->Close())) squircle_.Reset();
        }
    }
    if (!squircle_) {
        p.FillRoundRect(r, side * 0.3f, plate);
        return;
    }
    D2D1_MATRIX_3X2_F was{};
    ctx->GetTransform(&was);
    ctx->SetTransform(D2D1::Matrix3x2F::Scale(side * 0.5f, side * 0.5f) * D2D1::Matrix3x2F::Translation(cx, cy) * was);
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
    ctx->CreateSolidColorBrush(D2D1::ColorF(plate.r, plate.g, plate.b, plate.a), &brush);
    if (brush) ctx->FillGeometry(squircle_.Get(), brush.Get());
    ctx->SetTransform(was);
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

void Dock::OnMenuClosed() {
    UpdateReveal();
}

void Dock::TogglePinById(const std::wstring& id) {
    for (size_t i = 0; i < items_.size(); ++i) {
        if (!items_[i].gone && items_[i].app.id == id) {
            TogglePin(i);
            return;
        }
    }
    auto it = std::find_if(pins_.begin(), pins_.end(), [&](const sys::PinnedApp& p) { return p.id == id; });
    if (it != pins_.end()) {
        pins_.erase(it);
        SavePins();
        tracker_.SetPins(pins_);
    }
}

void Dock::RebuildPinsFromItems() {
    std::vector<sys::PinnedApp> next;
    std::vector<std::wstring> running_order;
    for (const Item& it : items_) {
        if (it.gone) continue;
        if (!it.app.pinned) {
            running_order.push_back(it.app.id);
            continue;
        }
        auto existing = std::find_if(pins_.begin(), pins_.end(), [&](const sys::PinnedApp& p) { return p.id == it.app.id; });
        if (existing != pins_.end()) {
            next.push_back(*existing);
        } else {
            next.push_back({it.app.id, it.app.launch, it.app.name, it.app.exe_path});
        }
    }
    pins_ = std::move(next);
    SavePins();
    tracker_.SetOrder(pins_, std::move(running_order));
}

void Dock::OpenContextMenu(size_t index) {
    if (!menu_ || index >= items_.size() || items_[index].gone) return;
    if (preview_) preview_->Dismiss();
    RECT r{};
    GetWindowRect(Hwnd(), &r);
    const float scale = U();
    const Item& it = items_[index];
    const int anchor = r.left + static_cast<int>(std::lround((it.rect.left + it.rect.right) * 0.5f * scale));
    const int bottom = g_flipped ? r.top + static_cast<int>(std::lround((kWindowHeight - kGaps + 4.0f) * scale))
                                 : r.top + static_cast<int>(std::lround((std::min(it.rect.top, apps_rect_.top) - 4.0f) * scale));
    menu_->Present(it.app, anchor, bottom, work_);
    UpdateReveal();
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
    return kButton + kRowSpacing + 1.0f + kRowSpacing + apps + run_sep;
}

void Dock::Relayout() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const int mon_w = std::max(1, static_cast<int>(mi.rcMonitor.right - mi.rcMonitor.left));
    UpdateFitScale(mon_w);

    // Always with the zoom's room when it is on (see ApplyHitRegion), clamped to the monitor.
    const float logical = std::max(ContentWidth(false), ContentWidth(true)) + 2 * kPad + 2 * kElev + (magnify_ ? kMagExtraW * mag_gain_ : 0.0f);
    const int width = std::min(mon_w, static_cast<int>(std::ceil(logical * U())) + 2);
    const int content_px = std::min(mon_w, static_cast<int>(std::lround((ContentWidth(false) + 2 * kPad) * U())));
    if (width == window_width_px_ && content_px == last_content_px_ && std::fabs(eff_scale_ - last_eff_scale_) < 0.001f) return;
    window_width_px_ = width;
    last_content_px_ = content_px;
    last_eff_scale_ = eff_scale_;
    Reposition();
}

void Dock::Reposition() {
    if (repositioning_) return;
    repositioning_ = true;

    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const int mon_w = std::max(1, static_cast<int>(mi.rcMonitor.right - mi.rcMonitor.left));
    UpdateFitScale(mon_w);
    const float scale = U();
    const float logical = std::max(ContentWidth(false), ContentWidth(true)) + 2 * kPad + 2 * kElev + (magnify_ ? kMagExtraW * mag_gain_ : 0.0f);
    window_width_px_ = std::min(mon_w, static_cast<int>(std::ceil(logical * scale)) + 2);
    const int h = static_cast<int>(std::lround((kWindowHeight + (magnify_ ? kMagHead : 0.0f)) * scale));
    const int cx = (mi.rcMonitor.left + mi.rcMonitor.right) / 2;
    const int content = std::min(mon_w, static_cast<int>(std::lround((ContentWidth(false) + 2 * kPad) * scale)));
    last_content_px_ = content;
    last_eff_scale_ = eff_scale_;

    const RECT prev_reserve = g_dock_reserve;
    const RECT prev_bar = g_dock_bar;

    int bottom = mi.rcWork.bottom;
    g_dock_reserve = RECT{};
    g_dock_bar = RECT{};
    if (pinned_ && enabled_) {
        // ii's exclusive zone: the dock minus its shadow margin and bottom gap.
        const int thickness = static_cast<int>(std::lround((kWindowHeight - kElev) * scale));
        RECT area = mi.rcMonitor;
        const RECT granted = g_flipped ? appbar_.ReserveTop(area, thickness) : appbar_.ReserveBottom(area, thickness);
        bottom = granted.bottom;
        GetMonitorInfoW(monitor, &mi);
        // The side panels may use the band beside the dock.
        g_dock_reserve = granted;
        // The dock's visible pill (no shadow): a panel may come right up beside it.
        g_dock_bar = RECT{std::max<LONG>(mi.rcMonitor.left, cx - content / 2), granted.top,
                          std::min<LONG>(mi.rcMonitor.right, cx + content / 2), granted.bottom};
    }
    work_ = mi.rcWork;
    const int win_x = std::clamp(cx - window_width_px_ / 2, static_cast<int>(mi.rcMonitor.left),
                                 static_cast<int>(mi.rcMonitor.right) - window_width_px_);
    if (g_flipped) {
        // At the top: the pill sits kGaps under the work area's top, its shadow margin off screen.
        const RECT granted = g_dock_reserve;
        const int top = IsRectEmpty(&granted) ? static_cast<int>(mi.rcWork.top) : static_cast<int>(granted.top);
        SetBounds(win_x, top + static_cast<int>(std::lround((kGaps - kElev) * scale)), window_width_px_, h);
    } else {
        SetBounds(win_x, bottom - h, window_width_px_, h);
    }
    ApplyHitRegion();
    if (edge_) {
        if (pinned_ || fullscreen_hidden_ || !enabled_) {
            edge_->Hide();
        } else {
            const int strip = std::max(2, static_cast<int>(std::lround(2.0f * DpiScale())));
            const int edge_x = std::clamp(cx - content / 2, static_cast<int>(mi.rcMonitor.left),
                                          static_cast<int>(mi.rcMonitor.right) - content);
            // Bottom of the work area: the screen edge, or the line just above a bottom taskbar
            // (the top of the screen with the Windows Glass layout).
            edge_->SetBounds(edge_x, g_flipped ? mi.rcWork.top : mi.rcWork.bottom - strip, content, strip);
            edge_->Show();
        }
    }

    const bool layout_changed = !EqualRect(&prev_reserve, &g_dock_reserve) || !EqualRect(&prev_bar, &g_dock_bar);
    repositioning_ = false;
    if (layout_changed && on_layout_changed) on_layout_changed();
}

RECT Dock::PillScreenRect() const {
    if (!Hwnd() || !enabled_ || fullscreen_hidden_ || shell_overlay_ || !IsVisible() || reveal_.value < 0.85f) return RECT{};
    RECT wr{};
    if (!GetWindowRect(Hwnd(), &wr)) return RECT{};
    const float scale = U();
    if (scale <= 0.01f) return RECT{};
    const float w_u = static_cast<float>(wr.right - wr.left) / scale;
    const float h_u = static_cast<float>(wr.bottom - wr.top) / scale;
    const float top_u = h_u - kWindowHeight;
    const float offset_u = std::round((1.0f - reveal_.value) * kWindowHeight) * SlideDir();
    const float bg_w = ContentWidth(true) + 2.0f * kPad;
    const float left_u = std::round((w_u - bg_w) * 0.5f);
    // Inset slightly from the rounded pill corners so snow piles naturally across the flat top edge.
    const float inset_u = iis::rounding::kLarge * 0.42f;
    const LONG l = wr.left + static_cast<LONG>(std::lround((left_u + inset_u) * scale));
    const LONG r = wr.left + static_cast<LONG>(std::lround((left_u + bg_w - inset_u) * scale));
    const LONG t = wr.top + static_cast<LONG>(std::lround((top_u + kElev + offset_u) * scale));
    const LONG b = wr.top + static_cast<LONG>(std::lround((top_u + kWindowHeight - kGaps + offset_u) * scale));
    if (r - l < 24 || b <= t) return RECT{};
    return RECT{l, t, r, b};
}

RECT Dock::IconScreenRectFor(HWND hwnd) const {
    if (Hwnd() && enabled_) {
        RECT wr{};
        const float scale = U();
        if (scale > 0.01f && GetWindowRect(Hwnd(), &wr)) {
            for (const Item& item : items_) {
                if (item.gone) continue;
                const bool match = std::any_of(item.app.windows.begin(), item.app.windows.end(),
                                               [hwnd](const sys::TrackedWindow& w) { return w.hwnd == hwnd; });
                if (match && item.rect.right > item.rect.left) {
                    const LONG l = wr.left + static_cast<LONG>(std::lround(item.rect.left * scale));
                    const LONG r = wr.left + static_cast<LONG>(std::lround(item.rect.right * scale));
                    const LONG t = wr.top + static_cast<LONG>(std::lround(item.rect.top * scale));
                    const LONG b = wr.top + static_cast<LONG>(std::lround(item.rect.bottom * scale));
                    // If auto-hidden offscreen, clamp vertically to the bottom edge so Genie still sucks into the dock column.
                    if (!g_flipped && t >= work_.bottom - 8) {
                        const LONG h = std::max<LONG>(32, b - t);
                        return RECT{l, work_.bottom - h - 6, r, work_.bottom - 6};
                    }
                    if (g_flipped && b <= work_.top + 8) {
                        const LONG h = std::max<LONG>(32, b - t);
                        return RECT{l, work_.top + 6, r, work_.top + 6 + h};
                    }
                    return RECT{l, t, r, b};
                }
            }
        }
    }
    HMONITOR mon = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)
                        : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    const LONG cx = (mi.rcMonitor.left + mi.rcMonitor.right) / 2;
    if (g_flipped) return RECT{cx - 24, mi.rcMonitor.top + 6, cx + 24, mi.rcMonitor.top + 52};
    return RECT{cx - 24, mi.rcMonitor.bottom - 52, cx + 24, mi.rcMonitor.bottom - 6};
}

void Dock::BounceIconFor(HWND hwnd, int fallback_screen_x, float strength) {
    if (!Hwnd() || !enabled_ || fullscreen_hidden_ || shell_overlay_) return;
    const float s = std::clamp(strength, 0.25f, 1.5f);
    Item* target = nullptr;
    for (Item& it : items_) {
        if (it.gone) continue;
        const bool match = std::any_of(it.app.windows.begin(), it.app.windows.end(),
                                       [hwnd](const sys::TrackedWindow& w) { return w.hwnd == hwnd; });
        if (match) {
            target = &it;
            break;
        }
    }
    if (!target && fallback_screen_x >= 0) {
        RECT wr{};
        const float scale = U();
        if (scale > 0.01f && GetWindowRect(Hwnd(), &wr)) {
            const float target_u = static_cast<float>(fallback_screen_x - wr.left) / scale;
            float best_d = 42.0f;
            for (Item& it : items_) {
                if (it.gone || it.rect.right <= it.rect.left) continue;
                const float d = std::fabs((it.rect.left + it.rect.right) * 0.5f - target_u);
                if (d < best_d) {
                    best_d = d;
                    target = &it;
                }
            }
        }
    }
    if (!target) return;
    target->bounce.target = 0.0f;
    target->bounce.velocity = -270.0f * s;  // lively upward spring impulse (~12 DIP apex + gentle rebound)
    // If the Dock is auto-hidden, briefly peek it so the user sees the app land & jump on its icon,
    // then glide cleanly back down (staying open if hovered).
    if (!WantShown()) {
        reveal_.SetTarget(1.0f);
        if (!IsVisible()) Show();
        SetTimer(Hwnd(), kHideTimer, 780, nullptr);
    }
    RequestFrame();
}

std::shared_ptr<const sys::IconPixels> Dock::IconPixelsFor(HWND hwnd) const {
    for (const Item& it : items_) {
        if (it.gone) continue;
        const bool match = std::any_of(it.app.windows.begin(), it.app.windows.end(),
                                       [hwnd](const sys::TrackedWindow& w) { return w.hwnd == hwnd; });
        if (match && it.app.icon) return it.app.icon;
    }
    return nullptr;
}

// ------------------------------------------------------------------------------ reveal

void Dock::UpdateReveal() {
    if ((fullscreen_hidden_ && !start_open_) || shell_overlay_ || !enabled_) return;
    if (WantShown()) {
        KillTimer(Hwnd(), kHideTimer);
        reveal_.SetTarget(1.0f);
        if (!IsVisible()) Show();
        if (start_open_ && Hwnd()) {
            SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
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
                const float scale = U();
                const int anchor = r.left + static_cast<int>(std::lround((it.rect.left + it.rect.right) * 0.5f * scale));
                const int bottom = g_flipped ? r.top + static_cast<int>(std::lround((kWindowHeight - kGaps + 2.0f) * scale))
                                             : r.top + static_cast<int>(std::lround((std::min(it.rect.top, apps_rect_.top) - 2.0f) * scale));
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
    std::wstring out;
    for (const auto& p : pins_) {
        out += p.id + L'\t' + p.launch + L'\t' + p.name + L'\t' + p.exe + L'\n';
    }
    if (!sys::WriteTextFile(PinsPath(), out)) core::LogWarn(L"Could not save dock pins");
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
        const std::wstring& target = !app.launch.empty() ? app.launch : app.exe_path;
        if (!target.empty()) {
            items_[index].bounce.target = 0.0f;
            items_[index].bounce.velocity = -210.0f;
            sys::LaunchShell(target.c_str());
        }
        return;
    }
    const size_t n = app.windows.size();
    const HWND fg = GetForegroundWindow();
    const bool active = std::any_of(app.windows.begin(), app.windows.end(), [&](const auto& w) { return w.hwnd == fg; });
    if (n == 1 && active) {
        sys::MinimizeWindow(app.windows[0].hwnd);  // the taskbar's own behaviour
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
    const float top = LogicalHeight() / eff_scale_ - kWindowHeight;  // room above the bar while zoomed
    const float offset = (1.0f - reveal_.value) * kWindowHeight * SlideDir();
    const float bar_top = top + kElev + offset, bar_bottom = top + kWindowHeight - kGaps + offset;
    if (y > bar_bottom) return Hit::None;
    for (size_t i = 0; i < items_.size(); ++i) {
        const auto& it = items_[i];
        if (!it.gone && x >= it.rect.left && x < it.rect.right && y >= std::min(bar_top, it.rect.top)) {
            if (index) *index = i;
            return Hit::App;
        }
    }
    if (Contains(apps_rect_, x, y)) return Hit::Apps;
    if (y < bar_top) return Hit::None;
    if (Contains(pin_rect_, x, y)) return Hit::Pin;
    return Hit::None;
}

void Dock::OnPointerMove(float x, float y) {
    x /= eff_scale_;
    y /= eff_scale_;
    if (!hovered_ && magnify_) Grow(true);
    hovered_ = true;
    pointer_x_ = x;
    if (drag_index_ != static_cast<size_t>(-1) && drag_index_ < items_.size()) {
        if (!drag_active_ && std::fabs(x - drag_start_x_) > 5.0f) {
            drag_active_ = true;
            if (preview_) preview_->Dismiss();
            if (menu_) menu_->Dismiss();
        }
        if (drag_active_) {
            drag_x_ = x;
            // Live swap with adjacent item when dragged across its horizontal center.
            const bool cur_pinned = items_[drag_index_].app.pinned;
            size_t swap_to = drag_index_;
            if (drag_index_ > 0) {
                const Item& left = items_[drag_index_ - 1];
                if (!left.gone && left.app.pinned == cur_pinned && x < (left.rect.left + left.rect.right) * 0.5f) {
                    swap_to = drag_index_ - 1;
                }
            }
            if (swap_to == drag_index_ && drag_index_ + 1 < items_.size()) {
                const Item& right = items_[drag_index_ + 1];
                if (!right.gone && right.app.pinned == cur_pinned && x > (right.rect.left + right.rect.right) * 0.5f) {
                    swap_to = drag_index_ + 1;
                }
            }
            // Dragging an unpinned running app left into the pinned group auto-pins it right there!
            if (swap_to == drag_index_ && !cur_pinned && drag_index_ > 0) {
                const Item& left = items_[drag_index_ - 1];
                if (!left.gone && left.app.pinned && x < (left.rect.left + left.rect.right) * 0.5f) {
                    items_[drag_index_].app.pinned = true;
                    swap_to = drag_index_ - 1;
                    drag_reordered_ = true;
                }
            }
            if (swap_to != drag_index_) {
                std::swap(items_[drag_index_], items_[swap_to]);
                // Swap slot rects immediately so continuous dragging across multiple icons never oscillates.
                std::swap(items_[drag_index_].rect, items_[swap_to].rect);
                drag_index_ = swap_to;
                pressed_index_ = swap_to;
                hover_index_ = swap_to;
                drag_reordered_ = true;
            }
            RequestFrame();
            return;
        }
    }
    UpdateMagnify();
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
    if (drag_active_) return;
    hovered_ = false;
    pointer_x_ = -1.0f;
    UpdateMagnify();
    hover_hit_ = Hit::None;
    pin_hover_.SetTarget(0.0f);
    apps_hover_.SetTarget(0.0f);
    for (auto& it : items_) it.hover.SetTarget(0.0f);
    ScheduleHoverPreview();
    UpdateReveal();
    RequestFrame();
}

void Dock::OnPointerDown(PointerButton button, float x, float y) {
    // Clicking the WS_EX_NOACTIVATE dock doesn't deactivate DockContextMenu; dismiss it explicitly!
    if (menu_ && menu_->IsOpen()) {
        menu_->Dismiss();
        if (button == PointerButton::Left) {
            pressed_hit_ = Hit::None;
            drag_index_ = static_cast<size_t>(-1);
            drag_active_ = false;
            RequestFrame();
            return;
        }
    }
    const float ux = x / eff_scale_;
    const float uy = y / eff_scale_;
    pressed_hit_ = HitTest(ux, uy, &pressed_index_);
    if (button == PointerButton::Left && pressed_hit_ == Hit::App && pressed_index_ < items_.size() && !items_[pressed_index_].gone) {
        drag_index_ = pressed_index_;
        drag_start_x_ = ux;
        drag_x_ = ux;
        drag_active_ = false;
        drag_reordered_ = false;
    }
    RequestFrame();
}

void Dock::OnPointerUp(PointerButton button, float x, float y) {
    const bool was_dragging = drag_active_;
    const bool was_reordered = drag_reordered_;
    if (drag_index_ != static_cast<size_t>(-1)) {
        drag_index_ = static_cast<size_t>(-1);
        drag_active_ = false;
        drag_reordered_ = false;
    }
    if (was_dragging) {
        pressed_hit_ = Hit::None;
        if (was_reordered) RebuildPinsFromItems();
        UpdateReveal();
        RequestFrame();
        return;
    }

    size_t index = 0;
    const Hit hit = HitTest(x / eff_scale_, y / eff_scale_, &index);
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
            else if (button == PointerButton::Right) OpenContextMenu(index);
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
    // Explorer restarted (or started after Loom, at login): it forgot every app bar, so the
    // space Loom reserves is gone and maximized windows would cover it. Register again.
    static const UINT kTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    if (msg == kTaskbarCreated) {
        Reposition();
        return false;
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
            SetDpi(loom::m3e::LoomDpi(HIWORD(wp)));
            Reposition();
            result = 0;
            return true;
        case WM_CAPTURECHANGED:
            // DCompWindow::PointerEvent calls ReleaseCapture() right before OnPointerUp();
            // ONLY abort a drag here if the left mouse button is still physically held (external capture loss).
            if (drag_index_ != static_cast<size_t>(-1) && (GetKeyState(VK_LBUTTON) & 0x8000) != 0) {
                const bool reordered = drag_reordered_;
                drag_index_ = static_cast<size_t>(-1);
                drag_active_ = false;
                drag_reordered_ = false;
                pressed_hit_ = Hit::None;
                if (reordered) RebuildPinsFromItems();
                UpdateReveal();
                RequestFrame();
            }
            return false;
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
    bool zooming = apps_mag_.Step(dt);
    bool items_moving = false;
    for (auto& it : items_) {
        items_moving |= it.presence.Step(dt);
        active |= it.hover.Step(dt);
        active |= it.bounce.Step(dt);
        zooming |= it.mag.Step(dt);
    }
    active |= items_moving || zooming;
    // The zoom settled after the pointer left: give the extra room back.
    if (grown_ && !hovered_ && !zooming) Grow(false);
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

ID2D1Bitmap1* Dock::IconBitmap(ID2D1DeviceContext5* ctx, const sys::AppEntry& app, D2D1_RECT_F* src) {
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
        const int iw = app.icon->width, ih = app.icon->height;
        const D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT32>(iw), static_cast<UINT32>(ih));
        const auto& pixels = monochrome_ ? app.icon->mono : app.icon->color;
        ctx->CreateBitmap(size, pixels.data(), size.width * 4, props, &icon.mono);
        // Many icons (Store apps, plated logos) leave a wide transparent margin and look smaller
        // than the rest: measure the opaque part and draw that part at full size.
        int x0 = iw, y0 = ih, x1 = -1, y1 = -1;
        const auto& color = app.icon->color;
        for (int y = 0; y < ih; ++y) {
            for (int x = 0; x < iw; ++x) {
                if (color[(static_cast<size_t>(y) * iw + x) * 4 + 3] > 24) {
                    x0 = std::min(x0, x);
                    y0 = std::min(y0, y);
                    x1 = std::max(x1, x);
                    y1 = std::max(y1, y);
                }
            }
        }
        icon.src = D2D1::RectF(0, 0, static_cast<float>(iw), static_cast<float>(ih));
        if (x1 >= x0 && y1 >= y0) {
            const float side = static_cast<float>(std::max(x1 - x0 + 1, y1 - y0 + 1));
            if (side < 0.88f * static_cast<float>(std::max(iw, ih))) {
                // Keep a thin margin (6%) so the zoomed-in part doesn't touch the edges.
                const float half = side / 0.94f * 0.5f;
                const float mx = (x0 + x1 + 1) * 0.5f, my = (y0 + y1 + 1) * 0.5f;
                icon.src = D2D1::RectF(mx - half, my - half, mx + half, my + half);
            }
        }
    }
    if (src) *src = icon.src;
    return icon.mono.Get();
}

void Dock::OnRender(ID2D1DeviceContext5* ctx, float w_dip, float h_dip) {
    Painter p(ctx);
    // Everything below is in dock units: DIPs times the effective dock scale.
    D2D1_MATRIX_3X2_F base{};
    ctx->GetTransform(&base);
    ctx->SetTransform(D2D1::Matrix3x2F::Scale(eff_scale_, eff_scale_) * base);
    const float w = w_dip / eff_scale_, h = h_dip / eff_scale_;
    const float top = h - kWindowHeight;  // room above the bar while the zoom is on
    const float offset = std::round((1.0f - reveal_.value) * kWindowHeight) * SlideDir();

    // Animated content width (presence springs) so apps grow and shrink in place.
    bool any_pinned = false;
    float unpinned_presence = 0.0f;
    float extra = (apps_mag_.value - 1.0f) * kButton;  // zoomed buttons widen the dock
    for (const auto& it : items_) {
        const float pv = std::clamp(it.presence.value, 0.0f, 1.0f);
        if (it.app.pinned) any_pinned = true;
        else unpinned_presence = std::max(unpinned_presence, pv);
        extra += kButton * pv * (it.mag.value - 1.0f);
    }
    const float content = ContentWidth(true);
    const float bg_w = content + extra + 2 * kPad;
    const float left = std::round((w - bg_w) * 0.5f);
    const float base_left = std::round((w - content - 2 * kPad) * 0.5f);
    const D2D1_RECT_F bg = D2D1::RectF(left, top + kElev + offset, left + bg_w, top + kWindowHeight - kGaps + offset);
    const float cy = (bg.top + bg.bottom) * 0.5f;
    const float line = cy + kButton * 0.5f;  // buttons stand on this line and grow upwards

    const float dock_rad = macos_mode_ ? 22.0f : iis::rounding::kLarge;
    if (macos_mode_) {
        p.GlassPanel(bg, dock_rad, colors_.layer0, dark_, 0.64f, true);
    } else {
        p.Shadow(bg, dock_rad, ColorRgba{0, 0, 0, 0.40f});
        p.FillRoundRect(bg, dock_rad, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(bg, dock_rad, colors_.layer0_border, 1.0f);
    }

    float x = bg.left + kPad;
    float bx = base_left + kPad;  // the same walk without zoom: where the zoom is measured from

    auto draw_icon = [&](ID2D1Bitmap1* bmp, D2D1_RECT_F src, D2D1_RECT_F dst) {
        if (icon_shape_ > 0) {
            // The icon goes inside its plate, small enough to fit even the circle's inscribed square.
            DrawIconPlate(p, dst);
            const float k = icon_shape_ == 1 ? 0.62f : 0.68f;
            const float icx = (dst.left + dst.right) * 0.5f, icy = (dst.top + dst.bottom) * 0.5f;
            const float hw = (dst.right - dst.left) * k * 0.5f, hh = (dst.bottom - dst.top) * k * 0.5f;
            dst = D2D1::RectF(icx - hw, icy - hh, icx + hw, icy + hh);
        }
        ctx->DrawBitmap(bmp, &dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src, nullptr);
        if (monochrome_) {
            // ii: ColorOverlay primary @ 10%
            const auto previous = ctx->GetAntialiasMode();
            ctx->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> tint;
            const ColorRgba t = colors_.primary.WithAlpha(0.10f);
            ctx->CreateSolidColorBrush(D2D1::ColorF(t.r, t.g, t.b, t.a), &tint);
            if (tint) ctx->FillOpacityMask(bmp, tint.Get(), &dst, &src);
            ctx->SetAntialiasMode(previous);
        }
    };

    // Start ("apps") button: first, as Windows' Start, or last, as in ii.
    auto draw_start = [&] {
        const float m = apps_mag_.value, side = kButton * m;
        const D2D1_RECT_F r = D2D1::RectF(x, line - side, x + side, line);
        apps_rect_ = r;
        apps_base_cx_ = bx + kButton * 0.5f;
        p.FillRoundRect(r, iis::rounding::kNormal * m, pressed_hit_ == Hit::Apps ? colors_.layer1_active : Over(colors_.layer1_hover, apps_hover_.value));
        // As big as the app icons around it.
        DrawStartIcon(p, start_icon_, (r.left + r.right) * 0.5f, (r.top + r.bottom) * 0.5f, (kIconSize - 3.0f) * m, colors_.on_layer0);
        if (christmas_) DrawSantaHat(p, (r.left + r.right) * 0.5f - 6.0f * m, r.top + 15.0f * m, 26.0f * m, -16.0f);
        x = r.right;
        bx += kButton;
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
        bx += kPinButton;
    };

    auto separator = [&](float sx, float alpha) {
        p.FillRect(D2D1::RectF(sx, cy - 8.0f, sx + 1.0f, cy + 8.0f), Over(colors_.outline_variant, alpha));
    };
    pin_rect_ = D2D1::RectF(0, 0, 0, 0);
    if (start_left_) {
        draw_start();
        x += kRowSpacing;
        bx += kRowSpacing;
        separator(x, 1.0f);
        x += 1.0f + kRowSpacing;
        bx += 1.0f + kRowSpacing;
    }

    // Apps
    bool separator_drawn = false;
    for (size_t idx = 0; idx < items_.size(); ++idx) {
        Item& it = items_[idx];
        const float pv = std::clamp(it.presence.value, 0.0f, 1.0f);
        if (!it.app.pinned && any_pinned && !separator_drawn) {
            separator_drawn = true;
            x += kAppSpacing * unpinned_presence;
            bx += kAppSpacing * unpinned_presence;
            separator(x, unpinned_presence);
            x += (1.0f + kAppSpacing) * unpinned_presence;
            bx += (1.0f + kAppSpacing) * unpinned_presence;
        }
        const float m = it.mag.value;
        const float side = kButton * m;
        const float bw = side * pv;
        it.base_cx = bx + kButton * pv * 0.5f;
        it.rect = D2D1::RectF(x, line - side, x + bw, line);
        if (pv > 0.01f) {
            const bool dragging_this = drag_active_ && idx == drag_index_;
            const float drag_dx = dragging_this ? std::clamp(drag_x_ - (x + bw * 0.5f), -26.0f, 26.0f) : 0.0f;
            const float drag_lift = dragging_this ? -6.0f : 0.0f;
            const float bounce_y = std::clamp(it.bounce.value, -16.0f, 5.0f) + drag_lift;
            const D2D1_RECT_F clip_r = D2D1::RectF(it.rect.left - 30.0f, it.rect.top + std::min(0.0f, bounce_y) - 6.0f,
                                                   it.rect.right + 30.0f, it.rect.bottom + 4.0f);
            p.Ctx()->PushAxisAlignedClip(clip_r, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            p.PushOpacity(pv);
            const D2D1_RECT_F full = D2D1::RectF(x + (bw - side) * 0.5f + drag_dx, it.rect.top,
                                                 x + (bw + side) * 0.5f + drag_dx, it.rect.bottom);
            const bool pressed = pressed_hit_ == Hit::App && idx == pressed_index_;
            if (dragging_this) {
                p.FillRoundRect(full, iis::rounding::kNormal * m, colors_.primary_container.WithAlpha(0.52f));
                p.StrokeRoundRect(full, iis::rounding::kNormal * m, colors_.primary.WithAlpha(0.75f), 1.4f);
            } else {
                p.FillRoundRect(full, iis::rounding::kNormal * m, pressed ? colors_.layer1_active : Over(colors_.layer1_hover, it.hover.value));
            }

            // The dots stay on the line; the icon grows above them and jumps smoothly on arrival/launch.
            const float icon = kIconSize * m * (dragging_this ? 1.08f : 1.0f);
            const float stretch = std::clamp(-bounce_y / 14.0f, -0.18f, 0.35f);
            const float iw = icon * (1.0f - stretch * 0.14f);
            const float ih = icon * (1.0f + stretch * 0.16f);
            const float icx = (full.left + full.right) * 0.5f;
            const float dots_y = full.bottom - (kButton - (kIconSize + 2.0f + kDotH)) * 0.5f - kDotH;
            const float icon_bottom = dots_y - 2.0f + bounce_y;
            const D2D1_RECT_F icon_rect = D2D1::RectF(icx - iw * 0.5f, icon_bottom - ih, icx + iw * 0.5f, icon_bottom);
            D2D1_RECT_F src{};
            if (ID2D1Bitmap1* bmp = IconBitmap(ctx, it.app, &src)) {
                draw_icon(bmp, src, icon_rect);
            } else {
                p.FillRoundRect(icon_rect, iis::rounding::kSmall, colors_.secondary_container);
                p.Icon(L"apps", icx, (icon_rect.top + icon_rect.bottom) * 0.5f, 22.0f * m, colors_.on_secondary_container);
            }

            // Window count dots: classic macOS single glowing circular dot in macOS mode; M3E dashes otherwise.
            const size_t n = it.app.windows.size();
            if (n > 0) {
                if (macos_mode_) {
                    const ColorRgba dc = IsActiveApp(it.app)
                        ? (dark_ ? ColorRgba{0.96f, 0.98f, 1.0f, 0.95f} : ColorRgba{0.08f, 0.08f, 0.12f, 0.85f})
                        : (dark_ ? ColorRgba{1.0f, 1.0f, 1.0f, 0.46f} : ColorRgba{0.08f, 0.08f, 0.12f, 0.42f});
                    p.FillCircle(icx, dots_y + kDotH * 0.5f, 2.2f, dc);
                } else {
                    const size_t shown = std::min<size_t>(n, 3);
                    const float dw = n <= 3 ? kDotW : kDotH;
                    const float total = shown * dw + (shown - 1) * 3.0f;
                    float dx = icx - total * 0.5f;
                    const ColorRgba dc = IsActiveApp(it.app) ? colors_.primary : colors_.on_layer0.Transparentize(0.4f);
                    for (size_t d = 0; d < shown; ++d) {
                        p.FillRoundRect(D2D1::RectF(dx, dots_y, dx + dw, dots_y + kDotH), iis::rounding::kFull, dc);
                        dx += dw + 3.0f;
                    }
                }
            }
            p.PopLayer();
            p.Ctx()->PopAxisAlignedClip();
        }
        x += (side + kAppSpacing) * pv;
        bx += (kButton + kAppSpacing) * pv;
    }
    if (std::any_of(items_.begin(), items_.end(), [](const Item& i) { return i.presence.value > 0.0f; })) {
        x -= kAppSpacing;
        bx -= kAppSpacing;
    }
    if (!start_left_) {
        x += kRowSpacing;
        bx += kRowSpacing;
        separator(x, 1.0f);
        x += 1.0f + kRowSpacing;
        bx += 1.0f + kRowSpacing;
        draw_start();
    }
    ctx->SetTransform(base);
    if (hovered_) UpdateMagnify();  // measured from this frame's layout
}

} // namespace loom::shell
