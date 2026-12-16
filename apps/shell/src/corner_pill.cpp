#include "corner_pill.h"
#include "shell_layout.h"

#include "loom/sys/taskbar.h"

#include <shldisp.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cwctype>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

/// Explorer's taskbar is on screen along the bottom (Loom keeps it, or it is not hidden yet).
/// An auto-hidden one only peeks 2 px and does not count.
bool WindowsTaskbarShown() {
    const HWND tray = sys::FindExplorerTrayWindow();
    if (!tray || !IsWindowVisible(tray)) return false;
    RECT r{};
    GetWindowRect(tray, &r);
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    return r.top > mi.rcMonitor.top && r.top < mi.rcMonitor.bottom - 8 && r.bottom >= mi.rcMonitor.bottom - 8;
}

constexpr float kElev = 8.0f;
constexpr float kPillH = 42.0f;
constexpr float kLangW = 64.0f;
constexpr float kDeskW = 36.0f;
constexpr float kGap = 6.0f;
constexpr UINT_PTR kLangTimer = 1;

FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float CenterY(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }
float CenterX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }

std::wstring LayoutCodeForHkl(HKL hkl) {
    if (!hkl) hkl = GetKeyboardLayout(0);
    const LANGID lang_id = LOWORD(reinterpret_cast<uintptr_t>(hkl));
    const LCID lcid = MAKELCID(lang_id, SORT_DEFAULT);
    wchar_t iso[16]{};
    if (GetLocaleInfoW(lcid, LOCALE_SABBREVLANGNAME, iso, ARRAYSIZE(iso)) > 0 && iso[0]) {
        std::wstring s(iso);
        if (s.size() > 3) s.resize(3);
        for (wchar_t& ch : s) ch = static_cast<wchar_t>(std::towupper(ch));
        return s;
    }
    return L"ESP";
}

std::wstring LayoutNameForHkl(HKL hkl) {
    if (!hkl) hkl = GetKeyboardLayout(0);
    const LANGID lang_id = LOWORD(reinterpret_cast<uintptr_t>(hkl));
    const LCID lcid = MAKELCID(lang_id, SORT_DEFAULT);
    wchar_t name[96]{};
    if (GetLocaleInfoW(lcid, LOCALE_SLOCALIZEDDISPLAYNAME, name, ARRAYSIZE(name)) > 0 && name[0]) {
        return name;
    }
    if (GetLocaleInfoW(lcid, LOCALE_SNATIVELANGNAME, name, ARRAYSIZE(name)) > 0 && name[0]) {
        return name;
    }
    return LayoutCodeForHkl(hkl);
}

std::wstring LayoutCodeFor(HWND fg) {
    DWORD tid = 0;
    if (fg && IsWindow(fg)) tid = GetWindowThreadProcessId(fg, nullptr);
    return LayoutCodeForHkl(GetKeyboardLayout(tid));
}

bool IsBorderlessFullscreenOnPrimary(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd) || IsIconic(hwnd)) return false;
    wchar_t cls[64]{};
    if (GetClassNameW(hwnd, cls, ARRAYSIZE(cls)) > 0) {
        if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 ||
            wcscmp(cls, L"Shell_TrayWnd") == 0 || wcscmp(cls, L"LoomDesktop.DCompWindow") == 0) {
            return false;
        }
    }
    HMONITOR primary = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    if (MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) != primary) return false;
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(primary, &mi)) return false;
    RECT r{};
    if (!GetWindowRect(hwnd, &r)) return false;
    // Covers the entire primary monitor edge-to-edge AND is not a normal titled desktop window.
    const bool covers = r.left <= mi.rcMonitor.left + 1 && r.top <= mi.rcMonitor.top + 1 &&
                        r.right >= mi.rcMonitor.right - 1 && r.bottom >= mi.rcMonitor.bottom - 1;
    if (!covers) return false;
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    const bool has_caption = (style & WS_CAPTION) == WS_CAPTION && (style & WS_THICKFRAME) != 0;
    return !has_caption;
}

} // namespace

void CornerPill::ToggleShowDesktop() {
    Microsoft::WRL::ComPtr<IShellDispatch4> shell;
    if (SUCCEEDED(CoCreateInstance(CLSID_Shell, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shell))) && shell) {
        shell->ToggleDesktop();
        return;
    }
    // Fallback: Win+D
    INPUT in[4]{};
    in[0].type = in[1].type = in[2].type = in[3].type = INPUT_KEYBOARD;
    in[0].ki.wVk = VK_LWIN; in[0].ki.dwFlags = KEYEVENTF_EXTENDEDKEY;
    in[1].ki.wVk = 'D';
    in[2].ki.wVk = 'D'; in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].ki.wVk = VK_LWIN; in[3].ki.dwFlags = KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP;
    SendInput(4, in, sizeof(INPUT));
}

bool CornerPill::Init(const iis::Colors& colors) {
    colors_ = colors;
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = loom::m3e::LoomDpiForMonitor(monitor);
    WindowOptions opts;
    opts.no_activate = true;
    opts.topmost = true;
    if (!Create(L"LoomDesktop Corner", 0, 0, 1, 1, dpi, opts)) return false;
    RefreshLanguage();
    Reposition();
    SetTimer(Hwnd(), kLangTimer, 1200, nullptr);
    ApplyVisibility();
    return true;
}

void CornerPill::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void CornerPill::SetMacOsMode(bool on, bool dark) {
    if (macos_mode_ == on && dark_ == dark) return;
    macos_mode_ = on;
    dark_ = dark;
    if (IsVisible()) RequestFrame();
}

void CornerPill::SetEnabled(bool enabled) {
    if (enabled_ == enabled) return;
    enabled_ = enabled;
    ApplyVisibility();
}

void CornerPill::SetFullscreenHidden(bool hidden) {
    if (fullscreen_hidden_ == hidden) return;
    fullscreen_hidden_ = hidden;
    ApplyVisibility();
}

void CornerPill::SetForegroundHwnd(HWND hwnd) {
    if (hwnd && IsWindow(hwnd)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid != GetCurrentProcessId()) {
            last_fg_ = hwnd;
            const bool borderless = IsBorderlessFullscreenOnPrimary(hwnd);
            if (borderless != borderless_hidden_) {
                borderless_hidden_ = borderless;
                ApplyVisibility();
            }
        }
    }
    RefreshLanguage();
}

void CornerPill::ApplyVisibility() {
    if (!Hwnd()) return;
    // Windows' own taskbar already has the language and Show desktop in that corner: the
    // pill would sit on top of its clock.
    if (enabled_ && !fullscreen_hidden_ && !borderless_hidden_ && !WindowsTaskbarShown()) {
        Reposition();
        Show();
        RequestFrame();
    } else {
        Hide();
    }
}

void CornerPill::Reposition() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const float s = DpiScale();
    // Flush against the bottom-right corner of the monitor so slamming the pointer into
    // the bottom-right pixel always hits Show Desktop immediately!
    const float win_w_dip = kElev + kLangW + 1.0f + kDeskW + kGap;
    const float win_h_dip = kElev + kPillH + kGap;
    const int w = static_cast<int>(std::ceil(win_w_dip * s));
    const int h = static_cast<int>(std::ceil(win_h_dip * s));
    // With the bar at the bottom (Windows Glass) it sits just above the bar instead.
    SetBounds(mi.rcMonitor.right - w, (g_flipped ? mi.rcWork.bottom : mi.rcMonitor.bottom) - h, w, h);
}

void CornerPill::RefreshLanguage() {
    const std::wstring next = LayoutCodeFor(last_fg_);
    if (next != lang_code_) {
        lang_code_ = next;
        if (IsVisible()) RequestFrame();
    }
}

void CornerPill::CycleLanguage() {
    HWND target = (last_fg_ && IsWindow(last_fg_)) ? last_fg_ : GetForegroundWindow();
    HKL layouts[16]{};
    const int n = GetKeyboardLayoutList(16, layouts);
    HKL cur = GetKeyboardLayout(target ? GetWindowThreadProcessId(target, nullptr) : 0);
    if (!cur) cur = GetKeyboardLayout(0);
    HKL chosen = cur;
    if (n > 1) {
        int idx = 0;
        for (int i = 0; i < n; ++i) {
            if (layouts[i] == cur) {
                idx = (i + 1) % n;
                break;
            }
        }
        chosen = layouts[idx];
        if (target) PostMessageW(target, WM_INPUTLANGCHANGEREQUEST, 0, reinterpret_cast<LPARAM>(chosen));
        ActivateKeyboardLayout(chosen, KLF_SETFORPROCESS);
    } else if (target) {
        PostMessageW(target, WM_INPUTLANGCHANGEREQUEST, INPUTLANGCHANGE_FORWARD, 0);
    }
    lang_code_ = LayoutCodeForHkl(chosen);
    if (IsVisible()) RequestFrame();
    if (on_language_changed) {
        on_language_changed(lang_code_, LayoutNameForHkl(chosen));
    }
    SetTimer(Hwnd(), kLangTimer, 180, nullptr);
}

CornerPill::Hit CornerPill::HitTest(float x, float y) const {
    if (Contains(lang_r_, x, y)) return Hit::Lang;
    // Extend Show Desktop hit area all the way to the very bottom-right pixel of the window!
    if (x >= desk_r_.left && y >= pill_.top) return Hit::ShowDesktop;
    return Hit::None;
}

bool CornerPill::OnTick(float dt) {
    lang_hover_.SetTarget(hover_ == Hit::Lang ? 1.0f : 0.0f);
    desk_hover_.SetTarget(hover_ == Hit::ShowDesktop ? 1.0f : 0.0f);
    bool active = false;
    active |= lang_hover_.Step(dt);
    active |= desk_hover_.Step(dt);
    return active;
}

void CornerPill::OnTimer(UINT_PTR id) {
    if (id == kLangTimer) {
        RefreshLanguage();
        SetTimer(Hwnd(), kLangTimer, 1500, nullptr);
    }
}

void CornerPill::OnPointerMove(float x, float y) {
    const Hit h = HitTest(x, y);
    if (h != hover_) {
        hover_ = h;
        RequestFrame();
    }
}

void CornerPill::OnPointerLeave() {
    hover_ = Hit::None;
    pressed_ = Hit::None;
    RequestFrame();
}

void CornerPill::OnPointerDown(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    pressed_ = HitTest(x, y);
    RequestFrame();
}

void CornerPill::OnPointerUp(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    const Hit h = HitTest(x, y);
    const Hit p = pressed_;
    pressed_ = Hit::None;
    RequestFrame();
    if (h != p) return;
    if (h == Hit::Lang) {
        CycleLanguage();
    } else if (h == Hit::ShowDesktop) {
        ToggleShowDesktop();
        if (on_toggle_desktop) on_toggle_desktop();
    }
}

bool CornerPill::OnMessage(UINT msg, WPARAM, LPARAM, LRESULT& result) {
    if (msg == WM_SETTINGCHANGE) {
        // The taskbar was hidden, shown or switched to auto-hide: the work area changed.
        ApplyVisibility();
        return false;
    }
    if (msg == WM_DISPLAYCHANGE || msg == WM_DPICHANGED) {
        Reposition();
        result = 0;
        return msg == WM_DPICHANGED;
    }
    return false;
}

void CornerPill::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    pill_ = D2D1::RectF(kElev, h - kGap - kPillH, w - kGap, h - kGap);
    const float rad = macos_mode_ ? 16.0f : iis::rounding::kFull;
    if (macos_mode_) {
        p.GlassPanel(pill_, rad, colors_.layer0, dark_, 0.68f, true);
    } else {
        p.Shadow(pill_, rad, ColorRgba{0, 0, 0, 0.36f}, 7.0f, 2.0f);
        p.FillRoundRect(pill_, rad, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(pill_, rad, colors_.layer0_border, 1.0f);
    }

    lang_r_ = D2D1::RectF(pill_.left + 3.0f, pill_.top + 3.0f, pill_.left + kLangW - 2.0f, pill_.bottom - 3.0f);
    desk_r_ = D2D1::RectF(pill_.left + kLangW + 2.0f, pill_.top + 3.0f, pill_.right - 3.0f, pill_.bottom - 3.0f);

    // Keyboard Language segment
    const float lh = std::clamp(lang_hover_.value, 0.0f, 1.0f);
    if (lh > 0.01f || pressed_ == Hit::Lang) {
        const ColorRgba bg = pressed_ == Hit::Lang
            ? colors_.layer1_active
            : (macos_mode_ ? ColorRgba{1, 1, 1, (dark_ ? 0.14f : 0.45f) * lh} : colors_.layer1_hover.WithAlpha(lh));
        p.FillRoundRect(lang_r_, macos_mode_ ? 12.0f : iis::rounding::kFull, bg);
    }
    p.Icon(L"keyboard", lang_r_.left + 16.0f, CenterY(lang_r_), 15.0f, colors_.subtext);
    p.Text(lang_code_, D2D1::RectF(lang_r_.left + 26.0f, lang_r_.top, lang_r_.right - 4.0f, lang_r_.bottom),
           colors_.on_layer0, Font(12.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);

    // Divider
    const float dx = pill_.left + kLangW;
    p.FillRect(D2D1::RectF(dx, pill_.top + 10.0f, dx + 1.0f, pill_.bottom - 10.0f),
               macos_mode_ ? ColorRgba{1, 1, 1, dark_ ? 0.16f : 0.35f} : colors_.outline_variant);

    // Show Desktop corner button
    const float dh = std::clamp(desk_hover_.value, 0.0f, 1.0f);
    if (dh > 0.01f || pressed_ == Hit::ShowDesktop) {
        const ColorRgba bg = pressed_ == Hit::ShowDesktop
            ? colors_.primary_container
            : (macos_mode_ ? ColorRgba{1, 1, 1, (dark_ ? 0.16f : 0.50f) * dh} : colors_.primary_container.WithAlpha(0.75f * dh));
        p.FillRoundRect(desk_r_, macos_mode_ ? 12.0f : iis::rounding::kFull, bg);
    }
    p.Icon(L"desktop_windows", CenterX(desk_r_), CenterY(desk_r_), 17.0f,
           dh > 0.4f ? colors_.primary : colors_.on_layer0, dh > 0.4f ? 1.0f : 0.0f);
}

} // namespace loom::shell
