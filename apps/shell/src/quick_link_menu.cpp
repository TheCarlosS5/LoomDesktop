#include "quick_link_menu.h"

#include "shell_layout.h"
#include "loom/sys/system_info.h"

#include <shellapi.h>

#include <algorithm>
#include <cmath>

namespace loom::shell {
using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr float kElev = iis::sizes::kElevationMargin;
constexpr float kPadM = 8.0f;
constexpr float kRowH = 32.0f;
constexpr float kSepH = 9.0f;
constexpr float kDockSpace = 76.0f;  // room for the dock between the menu and the screen edge
constexpr float kSideGap = 12.0f;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }

/// Windows Terminal when installed (Windows 11 ships it), else PowerShell.
const wchar_t* TerminalExe() {
    static const bool wt = SearchPathW(nullptr, L"wt.exe", nullptr, 0, nullptr, nullptr) > 0;
    return wt ? L"wt.exe" : L"powershell.exe";
}

void Launch(const wchar_t* target) { sys::LaunchShell(target); }

}  // namespace

bool QuickLinkMenu::Init(const iis::Colors& colors) {
    colors_ = colors;
    HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    WindowOptions opts;
    opts.no_activate = false;
    opts.topmost = true;
    return Create(L"LoomDesktop Quick Link Menu", 0, 0, 1, 1, LoomDpiForMonitor(mon), opts);
}

void QuickLinkMenu::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void QuickLinkMenu::SetMacOsMode(bool on, bool dark) {
    macos_mode_ = on;
    dark_ = dark;
    if (IsVisible()) RequestFrame();
}

void QuickLinkMenu::BuildRows() {
    rows_.clear();
    const auto add = [this](const wchar_t* icon, const wchar_t* en, const wchar_t* es, wchar_t key, std::function<void()> run,
                            bool sep = false) {
        if (!run) return;
        rows_.push_back(Row{icon, T(en, es), key, std::move(run), sep, {}});
    };
    add(L"apps", L"Installed apps", L"Aplicaciones instaladas", L'F', [] { Launch(L"ms-settings:appsfeatures"); });
    add(L"bolt", L"Power options", L"Opciones de energía", L'O', [] { Launch(L"ms-settings:powersleep"); });
    add(L"receipt_long", L"Event Viewer", L"Visor de eventos", L'V', [] { Launch(L"eventvwr.msc"); });
    add(L"computer", L"System", L"Sistema", L'Y', [] { Launch(L"ms-settings:about"); });
    add(L"memory", L"Device Manager", L"Administrador de dispositivos", L'M', [] { Launch(L"devmgmt.msc"); });
    add(L"lan", L"Network connections", L"Conexiones de red", L'W', [] { Launch(L"ms-settings:network"); });
    add(L"storage", L"Disk Management", L"Administración de discos", L'K', [] { Launch(L"diskmgmt.msc"); });
    add(L"settings_applications", L"Computer Management", L"Administración de equipos", L'G', [] { Launch(L"compmgmt.msc"); });
    add(L"terminal", L"Terminal", L"Terminal", L'I', [] { Launch(TerminalExe()); }, true);
    add(L"admin_panel_settings", L"Terminal (Admin)", L"Terminal (administrador)", L'A',
        [] { ShellExecuteW(nullptr, L"runas", TerminalExe(), nullptr, nullptr, SW_SHOWNORMAL); });
    add(L"monitoring", L"Task Manager", L"Administrador de tareas", L'T', [] { Launch(L"taskmgr.exe"); });
    add(L"settings", L"Settings", L"Configuración", L'N', [] { Launch(L"ms-settings:"); });
    add(L"folder", L"File Explorer", L"Explorador de archivos", L'E', [] { Launch(L"explorer.exe"); });
    add(L"search", L"Search", L"Buscar", L'S', on_search);
    add(L"rocket_launch", L"Run", L"Ejecutar", L'R', on_run);
    add(L"power_settings_new", L"Shut down or sign out", L"Apagar o cerrar sesión", L'U', on_power, true);
    add(L"desktop_windows", L"Desktop", L"Escritorio", L'D', on_desktop);
    add(L"tune", L"Loom settings", L"Configuración de Loom", L'L', on_loom_settings, true);

    float y = kElev + kPadM;
    for (Row& row : rows_) {
        if (row.separator_before && &row != &rows_.front()) y += kSepH;
        row.rect = D2D1::RectF(kElev + kPadM, y, kElev + content_w_ - kPadM, y + kRowH - 2.0f);
        y += kRowH;
    }
    content_h_ = y - kElev + kPadM;
}

void QuickLinkMenu::Reposition() {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    const float s = DpiScale();
    const int w = static_cast<int>(std::lround((content_w_ + 2.0f * kElev) * s));
    const int h = static_cast<int>(std::lround((content_h_ + 2.0f * kElev) * s));
    const int gap = static_cast<int>(std::lround(kSideGap * s));
    // Where Windows puts it: at the Start button. Loom's Start is the dock's first icon, so the
    // menu lines up with the dock's left end (or the screen's left side without a pinned dock).
    int x = mi.rcWork.left + gap;
    if (!IsRectEmpty(&g_dock_bar)) x = g_dock_bar.left - static_cast<int>(std::lround(kElev * s));
    x = std::clamp(x, static_cast<int>(mi.rcWork.left), std::max(static_cast<int>(mi.rcWork.left), static_cast<int>(mi.rcWork.right) - w));
    const int dock = static_cast<int>(std::lround(kDockSpace * s));
    int y = 0;
    if (g_flipped) {
        y = std::max<int>(mi.rcWork.top, mi.rcMonitor.top + dock) - static_cast<int>(std::lround(kElev * s));
    } else {
        y = std::min<int>(mi.rcWork.bottom, mi.rcMonitor.bottom - dock) - h + static_cast<int>(std::lround(kElev * s));
    }
    y = std::clamp(y, static_cast<int>(mi.rcMonitor.top), std::max(static_cast<int>(mi.rcMonitor.top), static_cast<int>(mi.rcMonitor.bottom) - h));
    SetBounds(x, y, w, h);
}

void QuickLinkMenu::Toggle() {
    open_ ? Dismiss() : Open();
}

void QuickLinkMenu::Open() {
    if (open_ || !Hwnd()) return;
    BuildRows();
    hover_ = pressed_ = -1;
    Reposition();
    open_ = true;
    alpha_.Snap(0.18f);
    alpha_.SetTarget(1.0f);
    ShowActivated();
    SetWindowPos(Hwnd(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    RequestFrame();
}

void QuickLinkMenu::Dismiss() {
    if (!open_) return;
    open_ = false;
    hover_ = pressed_ = -1;
    alpha_.SetTarget(0.0f);
    RequestFrame();
}

void QuickLinkMenu::Activate(int index) {
    if (index < 0 || index >= static_cast<int>(rows_.size())) return;
    // Copy first: Dismiss() may run while rows_ is rebuilt by a later Open().
    const std::function<void()> run = rows_[static_cast<size_t>(index)].run;
    Dismiss();
    if (run) run();
}

bool QuickLinkMenu::OnTick(float dt) {
    const bool active = alpha_.Step(dt);
    if (!open_ && !active && alpha_.value <= 0.01f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return active;
}

int QuickLinkMenu::HitRow(float x, float y) const {
    for (size_t i = 0; i < rows_.size(); ++i) {
        const D2D1_RECT_F& r = rows_[i].rect;
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return static_cast<int>(i);
    }
    return -1;
}

void QuickLinkMenu::OnPointerMove(float x, float y) {
    const int h = HitRow(x, y);
    if (h != hover_ && h >= 0) {
        hover_ = h;
        RequestFrame();
    }
}

void QuickLinkMenu::OnPointerLeave() {
    if (hover_ != -1) {
        hover_ = -1;
        RequestFrame();
    }
}

void QuickLinkMenu::OnPointerDown(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    pressed_ = HitRow(x, y);
    RequestFrame();
}

void QuickLinkMenu::OnPointerUp(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    const int was = pressed_;
    pressed_ = -1;
    const int hit = HitRow(x, y);
    if (hit >= 0 && hit == was) {
        Activate(hit);
        return;
    }
    RequestFrame();
}

void QuickLinkMenu::OnKeyDown(UINT vk) {
    const int n = static_cast<int>(rows_.size());
    if (!open_ || n == 0) return;
    switch (vk) {
        case VK_ESCAPE: Dismiss(); return;
        case VK_UP: hover_ = hover_ <= 0 ? n - 1 : hover_ - 1; RequestFrame(); return;
        case VK_DOWN: hover_ = hover_ < 0 || hover_ >= n - 1 ? 0 : hover_ + 1; RequestFrame(); return;
        case VK_HOME: hover_ = 0; RequestFrame(); return;
        case VK_END: hover_ = n - 1; RequestFrame(); return;
        case VK_RETURN:
        case VK_SPACE: Activate(hover_); return;
        default: break;
    }
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        for (int i = 0; i < n; ++i) {
            if (rows_[static_cast<size_t>(i)].key == static_cast<wchar_t>(vk)) {
                Activate(i);
                return;
            }
        }
    }
}

bool QuickLinkMenu::OnMessage(UINT msg, WPARAM wp, LPARAM, LRESULT&) {
    if (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE && open_) Dismiss();
    return false;
}

void QuickLinkMenu::OnRender(ID2D1DeviceContext5* ctx, float, float) {
    Painter p(ctx);
    const float v = std::clamp(alpha_.value, 0.0f, 1.0f);
    const D2D1_RECT_F bg = D2D1::RectF(kElev, kElev, kElev + content_w_, kElev + content_h_);
    const float rad = macos_mode_ ? 16.0f : iis::rounding::kNormal;
    // Slides in from the edge the dock is on.
    const float dy = (1.0f - v) * (g_flipped ? -8.0f : 8.0f);
    ctx->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, dy));
    p.PushOpacity(v);
    if (macos_mode_) {
        p.GlassPanel(bg, rad, colors_.layer0, dark_, 0.90f, true);
    } else {
        p.Shadow(bg, rad, ColorRgba{0, 0, 0, 0.48f}, 10.0f, 3.0f);
        p.FillRoundRect(bg, rad, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(bg, rad, colors_.layer0_border, 1.0f);
    }

    const FontSpec label_font{fonts::kMain, 12.5f, 500.0f, -1.0f};
    const FontSpec key_font{fonts::kMain, 10.5f, 600.0f, -1.0f};
    for (size_t i = 0; i < rows_.size(); ++i) {
        const Row& row = rows_[i];
        if (row.separator_before && i > 0) {
            const float sy = row.rect.top - kSepH * 0.5f - 1.0f;
            p.FillRect(D2D1::RectF(bg.left + 12.0f, sy, bg.right - 12.0f, sy + 1.0f), colors_.outline_variant.WithAlpha(0.45f));
        }
        const bool hov = static_cast<int>(i) == hover_;
        const bool prs = static_cast<int>(i) == pressed_;
        const ColorRgba white{1.0f, 1.0f, 1.0f, 1.0f};
        if (hov || prs) {
            const ColorRgba hbg = macos_mode_ ? ColorRgba{0.04f, 0.52f, 1.0f, prs ? 0.85f : 0.72f}
                                              : (prs ? colors_.layer1_active : colors_.layer1_hover);
            p.FillRoundRect(row.rect, macos_mode_ ? 8.0f : iis::rounding::kSmall, hbg);
        }
        const ColorRgba fg = (hov && macos_mode_) ? white : colors_.on_layer0;
        const float cy = (row.rect.top + row.rect.bottom) * 0.5f;
        p.Icon(row.icon, row.rect.left + 16.0f, cy, 17.5f, fg, 0.0f);
        p.Text(row.label, D2D1::RectF(row.rect.left + 34.0f, row.rect.top, row.rect.right - 34.0f, row.rect.bottom), fg, label_font);
        // The row's key, as a small chip (Windows underlines it).
        if (row.key) {
            const D2D1_RECT_F chip = D2D1::RectF(row.rect.right - 28.0f, cy - 9.0f, row.rect.right - 8.0f, cy + 9.0f);
            const ColorRgba chip_fg = (hov && macos_mode_) ? white.WithAlpha(0.85f) : colors_.subtext;
            p.StrokeRoundRect(chip, 5.0f, chip_fg.WithAlpha(0.45f), 1.0f);
            p.Text(std::wstring(1, row.key), chip, chip_fg, key_font, DWRITE_TEXT_ALIGNMENT_CENTER);
        }
    }

    p.PopLayer();
    ctx->SetTransform(D2D1::Matrix3x2F::Identity());
}

} // namespace loom::shell
