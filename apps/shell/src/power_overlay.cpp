#include "power_overlay.h"

#include "loom/m3e/render/gpu.h"

#include <algorithm>
#include <cmath>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

struct PowerTile {
    const wchar_t* icon;
    const wchar_t* label_en;
    const wchar_t* label_es;
    const wchar_t* key_hint;
    UINT hotkey_vk;
    sys::PowerAction action;
    bool danger;
};

constexpr PowerTile kTiles[5] = {
    {L"lock",               L"Lock",      L"Bloquear",      L"L", 'L', sys::PowerAction::Lock,     false},
    {L"bedtime",            L"Sleep",     L"Suspender",     L"S", 'S', sys::PowerAction::Sleep,    false},
    {L"restart_alt",        L"Restart",   L"Reiniciar",     L"R", 'R', sys::PowerAction::Restart,  false},
    {L"power_settings_new", L"Shut down", L"Apagar",        L"P", 'P', sys::PowerAction::Shutdown, true},
    {L"logout",             L"Sign out",  L"Cerrar sesión", L"O", 'O', sys::PowerAction::SignOut,  false},
};

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
std::wstring T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float CenterX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }
float CenterY(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }

} // namespace

bool PowerOverlay::Init(const iis::Colors& colors) {
    colors_ = colors;
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = loom::m3e::LoomDpiForMonitor(monitor);
    WindowOptions opts;
    opts.no_activate = false;
    opts.topmost = true;
    return Create(L"LoomDesktop Power", 0, 0, 1, 1, dpi, opts);
}

void PowerOverlay::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void PowerOverlay::SetMacOsMode(bool on, bool dark) {
    if (macos_mode_ == on && dark_ == dark) return;
    macos_mode_ = on;
    dark_ = dark;
    if (IsVisible()) RequestFrame();
}

void PowerOverlay::Reposition() {
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    const int w = mi.rcMonitor.right - mi.rcMonitor.left;
    // Keep 1 px shorter than monitor height so Windows never classifies this overlay
    // as an exclusive fullscreen app (which would trigger bar/dock auto-hide).
    const int h = std::max<int>(1, static_cast<int>(mi.rcMonitor.bottom - mi.rcMonitor.top) - 1);
    SetBounds(mi.rcMonitor.left, mi.rcMonitor.top, w, h);
}

void PowerOverlay::Toggle() {
    open_ ? Dismiss() : Open();
}

void PowerOverlay::Open() {
    if (open_) return;
    open_ = true;
    selected_ = -1;
    hover_ = pressed_ = Hot{};
    for (auto& s : tile_hover_) s.Snap(0.0f);
    Reposition();
    reveal_.SetTarget(1.0f);
    ShowActivated();
    RequestFrame();
}

void PowerOverlay::Dismiss() {
    if (!open_) return;
    open_ = false;
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

void PowerOverlay::RunAction(int index) {
    if (index < 0 || index >= 5) return;
    const sys::PowerAction act = kTiles[index].action;
    Dismiss();
    Hide();
    sys::RunPowerAction(act);
}

bool PowerOverlay::OnTick(float dt) {
    bool active = reveal_.Step(dt);
    for (int i = 0; i < 5; ++i) {
        const bool lit = (hover_.id == HotId::Action && hover_.index == i) || selected_ == i;
        tile_hover_[i].SetTarget(lit ? 1.0f : 0.0f);
        active |= tile_hover_[i].Step(dt);
    }
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return active;
}

bool PowerOverlay::OnMessage(UINT msg, WPARAM wp, LPARAM, LRESULT& result) {
    switch (msg) {
        case WM_CLOSE:
            Dismiss();
            result = 0;
            return true;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && open_) Dismiss();
            return false;
        default:
            return false;
    }
}

const PowerOverlay::Hot* PowerOverlay::HitTest(float x, float y) const {
    for (auto it = hots_.rbegin(); it != hots_.rend(); ++it) {
        if (Contains(it->rect, x, y)) return &*it;
    }
    return nullptr;
}

void PowerOverlay::OnPointerMove(float x, float y) {
    const Hot* h = HitTest(x, y);
    const Hot next = h ? *h : Hot{};
    if (next.id != hover_.id || next.index != hover_.index) {
        hover_ = next;
        RequestFrame();
    }
}

void PowerOverlay::OnPointerLeave() {
    hover_ = Hot{};
    RequestFrame();
}

void PowerOverlay::OnPointerDown(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    const Hot* h = HitTest(x, y);
    pressed_ = h ? *h : Hot{};
    RequestFrame();
}

void PowerOverlay::OnPointerUp(PointerButton button, float x, float y) {
    if (button != PointerButton::Left) return;
    const Hot* h = HitTest(x, y);
    const Hot hit = h ? *h : Hot{};
    const bool same = hit.id == pressed_.id && hit.index == pressed_.index;
    pressed_ = Hot{};
    RequestFrame();

    if (hit.id == HotId::None) {
        Dismiss();
        return;
    }
    if (!same) return;
    if (hit.id == HotId::Close) {
        Dismiss();
    } else if (hit.id == HotId::Action) {
        RunAction(hit.index);
    }
}

void PowerOverlay::OnKeyDown(UINT vk) {
    if (!open_) return;
    switch (vk) {
        case VK_ESCAPE:
            Dismiss();
            return;
        case VK_LEFT:
            selected_ = (selected_ <= 0) ? 4 : (selected_ - 1);
            RequestFrame();
            return;
        case VK_RIGHT:
        case VK_TAB:
            selected_ = (selected_ < 0 || selected_ >= 4) ? 0 : (selected_ + 1);
            RequestFrame();
            return;
        case VK_RETURN:
        case VK_SPACE:
            if (selected_ >= 0 && selected_ < 5) RunAction(selected_);
            return;
        default:
            break;
    }
    for (int i = 0; i < 5; ++i) {
        if (vk == kTiles[i].hotkey_vk) {
            RunAction(i);
            return;
        }
    }
}

void PowerOverlay::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    hots_.clear();

    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    if (v <= 0.001f) return;

    // Atmospheric dim backdrop scrim
    p.FillRect(D2D1::RectF(0.0f, 0.0f, w, h), ColorRgba{0.02f, 0.02f, 0.04f, (macos_mode_ ? 0.54f : 0.62f) * v});

    const float card_w = std::min(680.0f, w - 48.0f);
    const float card_h = 274.0f;
    const float dy = 20.0f * (1.0f - v);
    const float cx = w * 0.5f;
    const float cy = h * 0.5f + dy;

    // Subtle scale spring around center
    const float sc = 0.93f + 0.07f * v;
    const float sw = card_w * sc;
    const float sh = card_h * sc;
    const D2D1_RECT_F card = D2D1::RectF(cx - sw * 0.5f, cy - sh * 0.5f, cx + sw * 0.5f, cy + sh * 0.5f);
    const float radius = macos_mode_ ? 28.0f : 32.0f;

    p.PushOpacity(std::min(1.0f, v * 1.45f));
    if (macos_mode_) {
        p.GlassPanel(card, radius, colors_.layer0, dark_, 0.90f, true);
    } else {
        p.Shadow(card, radius, ColorRgba{0.0f, 0.0f, 0.0f, 0.52f});
        p.FillRoundRect(card, radius, SurfaceFill(colors_.layer0));
        p.StrokeRoundRect(card, radius, colors_.layer0_border, 1.1f);
    }
    hots_.push_back({card, HotId::Card, 0});

    // Header
    p.Text(T(L"Power options", L"Opciones de energía"),
           D2D1::RectF(card.left + 28.0f, card.top + 22.0f, card.right - 68.0f, card.top + 52.0f),
           colors_.on_layer0, Font(iis::font_size::kHuge, 700.0f));
    p.Text(T(L"Esc to cancel  ·  Arrows + Enter or L · S · R · P · O",
             L"Esc para cancelar  ·  Flechas + Enter o L · S · R · P · O"),
           D2D1::RectF(card.left + 28.0f, card.top + 52.0f, card.right - 68.0f, card.top + 74.0f),
           colors_.subtext, Font(iis::font_size::kSmaller));

    // Close pill button
    const D2D1_RECT_F close_r = D2D1::RectF(card.right - 56.0f, card.top + 22.0f, card.right - 22.0f, card.top + 56.0f);
    const bool close_hov = hover_.id == HotId::Close;
    p.FillRoundRect(close_r, 17.0f, close_hov ? colors_.layer2_hover : colors_.layer1);
    p.Icon(L"close", CenterX(close_r), CenterY(close_r), 20.0f, colors_.on_layer1);
    hots_.push_back({close_r, HotId::Close, 0});

    // 5 expressive centered action tiles
    const float pad_x = 24.0f;
    const float gap = 12.0f;
    const float avail_w = (card.right - card.left) - pad_x * 2.0f;
    const float tile_w = (avail_w - gap * 4.0f) / 5.0f;
    const float tile_h = 152.0f;
    const float row_top = card.top + 92.0f;

    for (int i = 0; i < 5; ++i) {
        const PowerTile& tile = kTiles[i];
        const float hv = std::clamp(tile_hover_[i].value, 0.0f, 1.0f);
        const bool is_pressed = pressed_.id == HotId::Action && pressed_.index == i;
        const bool is_sel = selected_ == i;

        const float lift = -4.5f * hv + (is_pressed ? 2.0f : 0.0f);
        const float grow = 2.0f * hv;
        const float left = card.left + pad_x + i * (tile_w + gap);
        const D2D1_RECT_F base_r = D2D1::RectF(left, row_top, left + tile_w, row_top + tile_h);
        const D2D1_RECT_F r = D2D1::RectF(base_r.left - grow, base_r.top + lift - grow,
                                          base_r.right + grow, base_r.bottom + lift + grow);
        const float tr = macos_mode_ ? 20.0f : 24.0f;

        // Tile background
        ColorRgba tile_bg = colors_.layer1;
        if (tile.danger) {
            tile_bg = ColorRgba::Lerp(colors_.error.WithAlpha(0.16f), colors_.error.WithAlpha(0.28f), hv);
        } else {
            tile_bg = ColorRgba::Lerp(colors_.layer1, colors_.primary_container.WithAlpha(0.65f), hv);
        }
        if (is_pressed) tile_bg = tile_bg.Mix(colors_.on_layer0, 0.88f);
        p.FillRoundRect(r, tr, tile_bg);

        if (hv > 0.05f || is_sel) {
            const ColorRgba border = tile.danger ? colors_.error.WithAlpha(0.65f * hv)
                                                 : colors_.primary.WithAlpha(0.65f * hv);
            p.StrokeRoundRect(r, tr, border, is_sel ? 2.0f : 1.25f);
        } else if (macos_mode_) {
            p.StrokeRoundRect(r, tr, ColorRgba{1.0f, 1.0f, 1.0f, 0.10f}, 1.0f);
        }

        // Circular icon medallion
        const float tcx = CenterX(r);
        const float icon_cy = r.top + 56.0f;
        const float badge_rad = 28.0f + 2.5f * hv;
        ColorRgba badge_bg = tile.danger
            ? ColorRgba::Lerp(colors_.error.WithAlpha(0.88f), colors_.error, hv)
            : ColorRgba::Lerp(colors_.layer2, colors_.primary, hv);
        ColorRgba icon_fg = tile.danger
            ? colors_.on_error
            : ColorRgba::Lerp(colors_.on_layer2, colors_.on_primary, hv);
        p.FillCircle(tcx, icon_cy, badge_rad, badge_bg);
        p.Icon(tile.icon, tcx, icon_cy, 27.0f + 2.0f * hv, icon_fg, hv > 0.45f);

        // Label
        const ColorRgba label_col = tile.danger && hv > 0.3f ? colors_.error : colors_.on_layer0;
        p.Text(T(tile.label_en, tile.label_es),
               D2D1::RectF(r.left + 6.0f, icon_cy + 36.0f, r.right - 6.0f, icon_cy + 62.0f),
               label_col, Font(iis::font_size::kSmallie, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);

        // Keycap shortcut badge
        const D2D1_RECT_F cap = D2D1::RectF(tcx - 13.0f, r.bottom - 26.0f, tcx + 13.0f, r.bottom - 9.0f);
        p.FillRoundRect(cap, 6.0f, colors_.layer2.WithAlpha(0.75f));
        p.Text(tile.key_hint, cap, colors_.subtext, Font(iis::font_size::kSmallest, 600.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);

        hots_.push_back({base_r, HotId::Action, i});
    }

    p.PopLayer();
}

} // namespace loom::shell
