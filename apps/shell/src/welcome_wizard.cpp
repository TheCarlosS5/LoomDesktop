#include "welcome_wizard.h"

#include "loom/m3e/render/gpu.h"
#include "loom/m3e/text/type_engine.h"

#include <algorithm>
#include <cmath>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr float kCardW = 980.0f;
constexpr float kCardH = 640.0f;
constexpr float kPad = 36.0f;
constexpr uint32_t kAccents[] = {0xFF6750A4, 0xFF1E88E5, 0xFF00ACC1, 0xFF00897B, 0xFF43A047, 0xFF9E9D24,
                                 0xFFFBC02D, 0xFFF4511E, 0xFFE53935, 0xFFD81B60, 0xFF6D4C41, 0xFF607D8B};

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
std::wstring T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float MidX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }
float MidY(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }

struct PresetInfo {
    LookPreset preset;
    const wchar_t* icon;
    const wchar_t* name_en;
    const wchar_t* name_es;
    const wchar_t* desc_en;
    const wchar_t* desc_es;
};

constexpr PresetInfo kPresetInfo[kLookPresetCount] = {
    {LookPreset::M3E, L"auto_awesome", L"Material 3 Expressive", L"Material 3 Expressive",
     L"Like illogical-impulse: solid bar on top, dock below, bold rounded shapes.",
     L"Como illogical-impulse: barra sólida arriba, dock abajo, formas redondas y expresivas."},
    {LookPreset::MacOs, L"laptop_mac", L"macOS / iOS Glass", L"macOS / iOS Glass",
     L"Frosted bar and dock, zoom under the pointer, Apple's soft springs.",
     L"Barra y dock esmerilados, zoom bajo el ratón y los resortes suaves de Apple."},
    {LookPreset::WindowsGlass, L"window", L"Windows Glass", L"Windows Glass",
     L"Windows, improved: apps on top, music and clock at the bottom, all in glass.",
     L"Windows, pero mejor: apps arriba, música y reloj abajo, todo en cristal."},
    {LookPreset::Minimal, L"crop_free", L"Minimal", L"Minimalista",
     L"Just a floating bar. Apps from Start, the launcher (Alt+Space) or Alt+Tab.",
     L"Solo una barra flotante. Las apps, desde Inicio, el buscador (Alt+Espacio) o Alt+Tab."},
};

}  // namespace

bool WelcomeWizard::Init(const iis::Colors& colors) {
    colors_ = colors;
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    WindowOptions opts;
    opts.no_activate = false;
    opts.topmost = true;
    return Create(L"LoomDesktop Welcome", 0, 0, 1, 1, LoomDpiForMonitor(monitor), opts);
}

void WelcomeWizard::SetColors(const iis::Colors& colors) {
    colors_ = colors;
    if (IsVisible()) RequestFrame();
}

void WelcomeWizard::Reposition() {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    // 1 px short of the monitor: Windows must not take it for a full-screen app (the bar and the
    // dock would hide).
    SetBounds(mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
              std::max<int>(1, static_cast<int>(mi.rcMonitor.bottom - mi.rcMonitor.top) - 1));
}

void WelcomeWizard::Open(const LoomSettings& current) {
    original_ = draft_ = current;
    step_ = 0;
    page_.Snap(0.0f);
    hover_ = Hot{};
    open_ = true;
    Reposition();
    reveal_.SetTarget(1.0f);
    ShowActivated();
    RequestFrame();
}

void WelcomeWizard::Apply() {
    draft_.setup_done = true;
    if (on_apply) on_apply(draft_);
    RequestFrame();
}

void WelcomeWizard::Finish(bool keep) {
    if (!open_) return;
    if (!keep) {
        // Skip: whatever was tried goes back; only "the wizard ran" stays.
        draft_ = original_;
    }
    Apply();
    if (keep && add_clock_ && draft_.clock_depth && on_add_depth_clock) on_add_depth_clock();
    open_ = false;
    reveal_.SetTarget(0.0f);
    RequestFrame();
}

void WelcomeWizard::Go(int step) {
    step = std::clamp(step, 0, kSteps - 1);
    if (step == step_) return;
    page_.Snap(step > step_ ? 1.0f : -1.0f);
    page_.SetTarget(0.0f);
    step_ = step;
    hover_ = Hot{};
    RequestFrame();
}

bool WelcomeWizard::OnTick(float dt) {
    bool active = reveal_.Step(dt);
    active |= page_.Step(dt);
    if (!open_ && reveal_.value <= 0.001f && IsVisible()) {
        Hide();
        ReleaseGpuSurface();
        return false;
    }
    return active;
}

bool WelcomeWizard::OnMessage(UINT msg, WPARAM, LPARAM, LRESULT& result) {
    if (msg == WM_CLOSE) {
        Finish(false);
        result = 0;
        return true;
    }
    return false;
}

const WelcomeWizard::Hot* WelcomeWizard::HitTest(float x, float y) const {
    for (auto it = hots_.rbegin(); it != hots_.rend(); ++it) {
        if (Contains(it->rect, x, y)) return &*it;
    }
    return nullptr;
}

void WelcomeWizard::OnPointerMove(float x, float y) {
    const Hot* h = HitTest(x, y);
    const Hot next = h ? *h : Hot{};
    if (next.id != hover_.id || next.index != hover_.index) {
        hover_ = next;
        SetCursor(LoadCursorW(nullptr, next.id == HotId::None ? IDC_ARROW : IDC_HAND));
        RequestFrame();
    }
}

void WelcomeWizard::OnPointerLeave() {
    hover_ = Hot{};
    RequestFrame();
}

void WelcomeWizard::OnPointerUp(PointerButton button, float x, float y) {
    if (button != PointerButton::Left || !open_) return;
    const Hot* h = HitTest(x, y);
    if (!h) return;
    switch (h->id) {
        case HotId::Preset:
            ApplyLookPreset(draft_, kPresetInfo[std::clamp(h->index, 0, kLookPresetCount - 1)].preset);
            Apply();
            break;
        case HotId::Dark:
        case HotId::Light:
            draft_.dark = h->id == HotId::Dark;
            Apply();
            break;
        case HotId::WallColor:
            draft_.wallpaper_color = true;
            Apply();
            break;
        case HotId::Swatch:
            draft_.wallpaper_color = false;
            draft_.accent = kAccents[std::clamp(h->index, 0, static_cast<int>(std::size(kAccents)) - 1)];
            Apply();
            break;
        case HotId::Toggle:
            switch (h->index) {
                case 0: add_clock_ = !add_clock_, draft_.clock_depth = draft_.clock_depth || add_clock_; break;
                case 1: draft_.replace_start = !draft_.replace_start; break;
                case 2: draft_.hide_taskbar = !draft_.hide_taskbar; break;
                case 3: draft_.notifications_enabled = !draft_.notifications_enabled; break;
                case 4: draft_.window_fx = draft_.window_fx == "none" ? "android" : "none"; break;
                default: break;
            }
            Apply();
            break;
        case HotId::Back: Go(step_ - 1); break;
        case HotId::Next:
            if (step_ == kSteps - 1) {
                Finish(true);
            } else {
                Go(step_ + 1);
            }
            break;
        case HotId::Skip: Finish(false); break;
        default: break;
    }
}

void WelcomeWizard::OnKeyDown(UINT vk) {
    if (!open_) return;
    switch (vk) {
        case VK_ESCAPE: Finish(false); break;
        case VK_RETURN:
        case VK_RIGHT:
            if (step_ == kSteps - 1 && vk == VK_RETURN) {
                Finish(true);
            } else {
                Go(step_ + 1);
            }
            break;
        case VK_LEFT:
        case VK_BACK: Go(step_ - 1); break;
        default: break;
    }
}

// ---------------------------------------------------------------------------------- drawing

void WelcomeWizard::Button(Painter& p, D2D1_RECT_F r, const std::wstring& label, HotId id, bool filled) {
    const bool hover = IsHover(id);
    const ColorRgba bg = filled ? (hover ? colors_.primary.Mix(colors_.on_primary, 0.88f) : colors_.primary)
                                : (hover ? colors_.layer2_hover : colors_.layer2);
    p.FillRoundRect(r, (r.bottom - r.top) * 0.5f, bg);
    p.Text(label, r, filled ? colors_.on_primary : colors_.on_layer2, Font(15.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    hots_.push_back({r, id, 0});
}

void WelcomeWizard::DrawMock(Painter& p, D2D1_RECT_F s, LookPreset preset) {
    // A tiny desktop: wallpaper in the theme's colors, then the bar and the dock where the look puts them.
    p.PushRoundMask(s, 12.0f);
    p.FillRect(s, colors_.primary_container.Mix(colors_.layer0, 0.35f));
    const float w = s.right - s.left, h = s.bottom - s.top;
    p.FillCircle(s.left + w * 0.78f, s.top + h * 0.38f, h * 0.22f, colors_.primary.WithAlpha(0.55f));
    // hills in front of the sun, like a wallpaper
    p.FillCircle(s.left + w * 0.25f, s.top + h * 1.05f, h * 0.55f, colors_.primary.Mix(colors_.layer0, 0.45f));
    p.FillCircle(s.left + w * 0.72f, s.top + h * 1.15f, h * 0.62f, colors_.primary.Mix(colors_.layer0, 0.62f));
    const bool glass = preset == LookPreset::MacOs || preset == LookPreset::WindowsGlass;
    const ColorRgba solid = colors_.layer1;
    const ColorRgba frost = ColorRgba{1, 1, 1, 0.30f};
    const ColorRgba surface = glass ? frost : solid;
    const float bar_h = h * 0.085f;
    const auto apps = [&](D2D1_RECT_F pill, int n) {
        const float d = (pill.bottom - pill.top) * 0.56f;
        const float gap = d * 0.45f;
        float x = MidX(pill) - (n * d + (n - 1) * gap) * 0.5f + d * 0.5f;
        for (int i = 0; i < n; ++i, x += d + gap) {
            const float hue = static_cast<float>(i) / static_cast<float>(n);
            const ColorRgba c = glass ? ColorRgba{0.55f + 0.4f * hue, 0.75f - 0.3f * hue, 0.95f - 0.5f * hue, 1.0f}
                                      : (i == 0 ? colors_.primary : colors_.on_layer1.WithAlpha(0.75f));
            if (glass) {
                p.FillRoundRect(D2D1::RectF(x - d * 0.5f, MidY(pill) - d * 0.5f, x + d * 0.5f, MidY(pill) + d * 0.5f), d * 0.28f, c);
            } else {
                p.FillCircle(x, MidY(pill), d * 0.42f, c);
            }
        }
    };
    switch (preset) {
        case LookPreset::M3E: {
            p.FillRect(D2D1::RectF(s.left, s.top, s.right, s.top + bar_h), solid);
            p.FillRoundRect(D2D1::RectF(s.left + w * 0.43f, s.top + bar_h * 0.22f, s.left + w * 0.57f, s.top + bar_h * 0.78f), bar_h * 0.3f,
                            colors_.primary.WithAlpha(0.7f));
            const D2D1_RECT_F dock = D2D1::RectF(MidX(s) - w * 0.2f, s.bottom - bar_h * 1.9f, MidX(s) + w * 0.2f, s.bottom - bar_h * 0.45f);
            p.FillRoundRect(dock, (dock.bottom - dock.top) * 0.42f, solid);
            apps(dock, 6);
            break;
        }
        case LookPreset::MacOs: {
            p.FillRect(D2D1::RectF(s.left, s.top, s.right, s.top + bar_h * 0.8f), frost);
            const D2D1_RECT_F dock = D2D1::RectF(MidX(s) - w * 0.24f, s.bottom - bar_h * 2.0f, MidX(s) + w * 0.24f, s.bottom - bar_h * 0.4f);
            p.FillRoundRect(dock, (dock.bottom - dock.top) * 0.32f, surface);
            p.StrokeRoundRect(dock, (dock.bottom - dock.top) * 0.32f, ColorRgba{1, 1, 1, 0.45f}, 1.0f);
            apps(dock, 7);
            break;
        }
        case LookPreset::WindowsGlass: {
            const D2D1_RECT_F dock = D2D1::RectF(MidX(s) - w * 0.24f, s.top + bar_h * 0.4f, MidX(s) + w * 0.24f, s.top + bar_h * 2.0f);
            p.FillRoundRect(dock, (dock.bottom - dock.top) * 0.32f, surface);
            p.StrokeRoundRect(dock, (dock.bottom - dock.top) * 0.32f, ColorRgba{1, 1, 1, 0.45f}, 1.0f);
            apps(dock, 7);
            // the bar at the bottom: islands, the music one in the middle
            const float by = s.bottom - bar_h * 1.25f;
            const D2D1_RECT_F left = D2D1::RectF(s.left + 6.0f, by, s.left + w * 0.16f, s.bottom - bar_h * 0.2f);
            const D2D1_RECT_F music = D2D1::RectF(MidX(s) - w * 0.17f, by, MidX(s) + w * 0.17f, s.bottom - bar_h * 0.2f);
            const D2D1_RECT_F right = D2D1::RectF(s.right - w * 0.2f, by, s.right - 6.0f, s.bottom - bar_h * 0.2f);
            for (const auto& r : {left, music, right}) {
                p.FillRoundRect(r, (r.bottom - r.top) * 0.5f, frost);
            }
            p.Icon(L"music_note", music.left + 12.0f, MidY(music), bar_h * 0.7f, ColorRgba{1, 1, 1, 0.95f}, 1.0f);
            p.FillRoundRect(D2D1::RectF(music.left + 24.0f, MidY(music) - 1.5f, music.right - 12.0f, MidY(music) + 1.5f), 1.5f,
                            ColorRgba{1, 1, 1, 0.75f});
            break;
        }
        case LookPreset::Minimal: {
            const D2D1_RECT_F bar = D2D1::RectF(s.left + w * 0.2f, s.top + bar_h * 0.35f, s.right - w * 0.2f, s.top + bar_h * 1.25f);
            p.FillRoundRect(bar, (bar.bottom - bar.top) * 0.5f, solid.WithAlpha(0.8f));
            p.FillRoundRect(D2D1::RectF(MidX(bar) - 18.0f, MidY(bar) - 3.0f, MidX(bar) + 18.0f, MidY(bar) + 3.0f), 3.0f,
                            colors_.primary.WithAlpha(0.8f));
            break;
        }
    }
    p.PopLayer();
}

void WelcomeWizard::DrawStyleStep(Painter& p, D2D1_RECT_F body) {
    const LookPreset current = DetectLookPreset(draft_);
    const float gap = 18.0f;
    const float cw = (body.right - body.left - gap) * 0.5f;
    const float ch = (body.bottom - body.top - gap) * 0.5f;
    for (int i = 0; i < kLookPresetCount; ++i) {
        const PresetInfo& info = kPresetInfo[i];
        const float x = body.left + (i % 2) * (cw + gap), y = body.top + (i / 2) * (ch + gap);
        const D2D1_RECT_F card = D2D1::RectF(x, y, x + cw, y + ch);
        const bool sel = info.preset == current;
        p.FillRoundRect(card, 22.0f, sel ? colors_.primary_container : (IsHover(HotId::Preset, i) ? colors_.layer2_hover : colors_.layer2));
        if (sel) p.StrokeRoundRect(card, 22.0f, colors_.primary, 2.0f);
        // The little desktop on top, the name and what it is under it.
        const D2D1_RECT_F mock = D2D1::RectF(card.left + 14.0f, card.top + 14.0f, card.right - 14.0f, card.bottom - 84.0f);
        DrawMock(p, mock, info.preset);
        const ColorRgba fg = sel ? colors_.on_primary_container : colors_.on_layer2;
        const float ty = mock.bottom + 8.0f;
        p.Icon(info.icon, card.left + 28.0f, ty + 14.0f, 22.0f, fg, sel ? 1.0f : 0.0f);
        p.Text(Spanish() ? info.name_es : info.name_en, D2D1::RectF(card.left + 48.0f, ty, card.right - 44.0f, ty + 28.0f), fg,
               Font(16.5f, 700.0f));
        float th = 0.0f;
        auto layout = TypeEngine::Get().ClampedLayout(Spanish() ? info.desc_es : info.desc_en, Font(12.8f), card.right - card.left - 32.0f, 2, &th);
        if (layout) p.DrawLayout(layout.Get(), card.left + 16.0f, ty + 30.0f, fg.WithAlpha(0.82f));
        if (sel) p.Icon(L"check_circle", card.right - 26.0f, ty + 14.0f, 24.0f, colors_.primary, 1.0f);
        hots_.push_back({card, HotId::Preset, i});
    }
}

void WelcomeWizard::DrawThemeStep(Painter& p, D2D1_RECT_F body) {
    // Light or dark: two big tiles with a sample of each.
    const float gap = 18.0f;
    const float tw = (body.right - body.left - gap) * 0.5f;
    const float th = 170.0f;
    for (int i = 0; i < 2; ++i) {
        const bool dark = i == 0;
        const D2D1_RECT_F tile = D2D1::RectF(body.left + i * (tw + gap), body.top, body.left + i * (tw + gap) + tw, body.top + th);
        const bool sel = draft_.dark == dark;
        const HotId id = dark ? HotId::Dark : HotId::Light;
        p.FillRoundRect(tile, 22.0f, sel ? colors_.primary_container : (IsHover(id) ? colors_.layer2_hover : colors_.layer2));
        if (sel) p.StrokeRoundRect(tile, 22.0f, colors_.primary, 2.0f);
        const D2D1_RECT_F sample = D2D1::RectF(tile.left + 18.0f, tile.top + 18.0f, tile.right - 18.0f, tile.bottom - 58.0f);
        const ColorRgba bg = dark ? ColorRgba{0.09f, 0.10f, 0.11f, 1} : ColorRgba{0.96f, 0.95f, 0.97f, 1};
        const ColorRgba fg = dark ? ColorRgba{0.9f, 0.9f, 0.92f, 1} : ColorRgba{0.12f, 0.12f, 0.14f, 1};
        p.FillRoundRect(sample, 14.0f, bg);
        p.FillRoundRect(D2D1::RectF(sample.left + 14.0f, sample.top + 14.0f, sample.right - 14.0f, sample.top + 30.0f), 8.0f, fg.WithAlpha(0.12f));
        p.FillRoundRect(D2D1::RectF(sample.left + 14.0f, sample.top + 40.0f, sample.left + 120.0f, sample.top + 52.0f), 6.0f, colors_.primary);
        p.FillRoundRect(D2D1::RectF(sample.left + 14.0f, sample.top + 60.0f, sample.right - 60.0f, sample.top + 70.0f), 5.0f, fg.WithAlpha(0.3f));
        const ColorRgba tfg = sel ? colors_.on_primary_container : colors_.on_layer2;
        p.Icon(dark ? L"dark_mode" : L"light_mode", tile.left + 32.0f, tile.bottom - 29.0f, 22.0f, tfg, sel ? 1.0f : 0.0f);
        p.Text(dark ? T(L"Dark", L"Oscuro") : T(L"Light", L"Claro"), D2D1::RectF(tile.left + 52.0f, tile.bottom - 44.0f, tile.right, tile.bottom - 14.0f),
               tfg, Font(16.0f, 700.0f));
        hots_.push_back({tile, id, 0});
    }

    // Colors: from the wallpaper (Material You) or a fixed accent.
    float y = body.top + th + 30.0f;
    p.Text(T(L"Colors", L"Colores"), D2D1::RectF(body.left, y, body.right, y + 26.0f), colors_.on_layer1, Font(17.0f, 700.0f));
    y += 34.0f;
    const D2D1_RECT_F wall = D2D1::RectF(body.left, y, body.left + 300.0f, y + 52.0f);
    const bool wsel = draft_.wallpaper_color;
    p.FillRoundRect(wall, 26.0f, wsel ? colors_.primary : (IsHover(HotId::WallColor) ? colors_.layer2_hover : colors_.layer2));
    p.Icon(L"wallpaper", wall.left + 28.0f, MidY(wall), 22.0f, wsel ? colors_.on_primary : colors_.on_layer2);
    p.Text(T(L"From the wallpaper", L"Del fondo de pantalla"), D2D1::RectF(wall.left + 50.0f, wall.top, wall.right - 12.0f, wall.bottom),
           wsel ? colors_.on_primary : colors_.on_layer2, Font(15.0f, 600.0f));
    hots_.push_back({wall, HotId::WallColor, 0});
    float x = wall.right + 22.0f;
    const float d = 40.0f;
    for (int i = 0; i < static_cast<int>(std::size(kAccents)); ++i) {
        if (x + d > body.right) break;
        const ColorRgba c = ColorRgba::FromArgb(kAccents[i]);
        const bool sel = !draft_.wallpaper_color && draft_.accent == kAccents[i];
        const float cx = x + d * 0.5f, cy = MidY(wall);
        if (sel || IsHover(HotId::Swatch, i)) p.FillCircle(cx, cy, d * 0.5f + 3.0f, sel ? colors_.primary : colors_.outline_variant);
        p.FillCircle(cx, cy, d * 0.5f - 1.0f, c);
        if (sel) p.Icon(L"check", cx, cy, 20.0f, ColorRgba{1, 1, 1, 0.95f});
        hots_.push_back({D2D1::RectF(x, cy - d * 0.5f, x + d, cy + d * 0.5f), HotId::Swatch, i});
        x += d + 10.0f;
    }
    y = wall.bottom + 22.0f;
    float lh = 0.0f;
    auto note = TypeEngine::Get().ClampedLayout(
        T(L"With the wallpaper's colors, every Loom surface follows your wallpaper whenever it changes (Material You). Change it all later in Settings › Style.",
          L"Con los colores del fondo, todo Loom sigue a tu fondo de pantalla cada vez que cambia (Material You). Todo se puede cambiar luego en Configuración › Estilo."),
        Font(13.0f), body.right - body.left, 3, &lh);
    if (note) p.DrawLayout(note.Get(), body.left, y, colors_.subtext);
}

void WelcomeWizard::DrawExtrasStep(Painter& p, D2D1_RECT_F body) {
    struct Row {
        const wchar_t* icon;
        std::wstring title, sub;
        bool on;
    };
    const Row rows[] = {
        {L"landscape", T(L"HyperOS clock with depth", L"Reloj HyperOS con profundidad"),
         T(L"A giant clock in the sky of your wallpaper, partly behind mountains, trees or people.",
           L"Un reloj gigante en el cielo de tu fondo, en parte detrás de montañas, árboles o personas."),
         add_clock_},
        {L"keyboard_command_key", T(L"Loom's Start on the Windows key", L"El Inicio de Loom en la tecla Windows"),
         T(L"Win, Win+Q/S, Win+A/N, Win+W and Win+C open Loom instead of Windows.",
           L"Win, Win+Q/S, Win+A/N, Win+W y Win+C abren Loom en vez de Windows."),
         draft_.replace_start},
        {L"dock_to_bottom", T(L"Hide the Windows taskbar", L"Ocultar la barra de tareas de Windows"),
         T(L"It comes back by itself when Loom closes.", L"Vuelve sola al cerrar Loom."), draft_.hide_taskbar},
        {L"notifications", T(L"Loom notifications", L"Notificaciones de Loom"),
         T(L"App notifications as Loom cards, in your colors.", L"Las notificaciones de las apps como tarjetas de Loom, con tus colores."),
         draft_.notifications_enabled},
        {L"animation", T(L"Window animations", L"Animaciones de ventanas"),
         T(L"Opening, closing and minimizing with smooth effects.", L"Abrir, cerrar y minimizar con efectos suaves."),
         draft_.window_fx != "none"},
    };
    float y = body.top;
    const float rh = 74.0f;
    for (int i = 0; i < static_cast<int>(std::size(rows)); ++i) {
        const Row& r = rows[i];
        const D2D1_RECT_F row = D2D1::RectF(body.left, y, body.right, y + rh - 10.0f);
        p.FillRoundRect(row, 20.0f, IsHover(HotId::Toggle, i) ? colors_.layer2_hover : colors_.layer2);
        p.Icon(r.icon, row.left + 34.0f, MidY(row), 24.0f, colors_.primary);
        p.Text(r.title, D2D1::RectF(row.left + 64.0f, row.top + 9.0f, row.right - 90.0f, row.top + 33.0f), colors_.on_layer2, Font(15.5f, 700.0f));
        p.Text(r.sub, D2D1::RectF(row.left + 64.0f, row.top + 33.0f, row.right - 90.0f, row.bottom - 8.0f), colors_.subtext, Font(12.8f));
        // switch
        const D2D1_RECT_F sw = D2D1::RectF(row.right - 76.0f, MidY(row) - 16.0f, row.right - 24.0f, MidY(row) + 16.0f);
        p.FillRoundRect(sw, 16.0f, r.on ? colors_.primary : colors_.layer1);
        if (!r.on) p.StrokeRoundRect(sw, 16.0f, colors_.outline_variant, 2.0f);
        const float kx = r.on ? sw.right - 16.0f : sw.left + 16.0f;
        p.FillCircle(kx, MidY(sw), r.on ? 12.0f : 8.0f, r.on ? colors_.on_primary : colors_.outline_variant);
        if (r.on) p.Icon(L"check", kx, MidY(sw), 15.0f, colors_.primary);
        hots_.push_back({row, HotId::Toggle, i});
        y += rh;
    }
}

void WelcomeWizard::DrawDoneStep(Painter& p, D2D1_RECT_F body) {
    p.FillCircle(MidX(body), body.top + 70.0f, 54.0f, colors_.primary_container);
    p.Icon(L"celebration", MidX(body), body.top + 70.0f, 52.0f, colors_.on_primary_container, 1.0f);
    p.Text(T(L"All set", L"Todo listo"), D2D1::RectF(body.left, body.top + 140.0f, body.right, body.top + 180.0f), colors_.on_layer1,
           Font(30.0f, 800.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    struct Tip {
        const wchar_t* icon;
        std::wstring text;
    };
    const Tip tips[] = {
        {L"keyboard", T(L"Win opens Start · Alt+Space searches · Alt+Tab switches windows",
                         L"Win abre el Inicio · Alt+Espacio busca · Alt+Tab cambia de ventana")},
        {L"right_click", T(L"Right-click the desktop › Customize Loom to arrange widgets",
                            L"Clic derecho en el escritorio › Personalizar Loom para ordenar widgets")},
        {L"settings", T(L"Everything can be changed in Loom's Settings (the gear in the right panel)",
                         L"Todo se cambia en la Configuración de Loom (el engranaje del panel derecho)")},
    };
    float y = body.top + 206.0f;
    for (const Tip& t : tips) {
        const D2D1_RECT_F row = D2D1::RectF(body.left + 90.0f, y, body.right - 90.0f, y + 50.0f);
        p.FillRoundRect(row, 25.0f, colors_.layer2);
        p.Icon(t.icon, row.left + 30.0f, MidY(row), 22.0f, colors_.primary);
        p.Text(t.text, D2D1::RectF(row.left + 56.0f, row.top, row.right - 18.0f, row.bottom), colors_.on_layer2, Font(14.0f, 500.0f));
        y += 60.0f;
    }
}

void WelcomeWizard::OnRender(ID2D1DeviceContext5* ctx, float w, float h) {
    Painter p(ctx);
    hots_.clear();
    const float v = std::clamp(reveal_.value, 0.0f, 1.0f);
    if (v <= 0.001f) return;
    // A light scrim: the chosen look shows behind the card as it is applied.
    p.FillRect(D2D1::RectF(0, 0, w, h), ColorRgba{0.0f, 0.0f, 0.02f, 0.38f * v});

    const float cw = std::min(kCardW, w - 40.0f), chh = std::min(kCardH, h - 40.0f);
    const float sc = 0.94f + 0.06f * v;
    const float cx = w * 0.5f, cy = h * 0.5f + 18.0f * (1.0f - v);
    const D2D1_RECT_F card = D2D1::RectF(cx - cw * sc * 0.5f, cy - chh * sc * 0.5f, cx + cw * sc * 0.5f, cy + chh * sc * 0.5f);
    p.PushOpacity(std::min(1.0f, v * 1.4f));
    p.Shadow(card, 32.0f, ColorRgba{0, 0, 0, 0.45f}, 24.0f, 8.0f);
    p.FillRoundRect(card, 32.0f, colors_.layer1);
    p.StrokeRoundRect(card, 32.0f, colors_.outline_variant.WithAlpha(0.6f), 1.0f);

    // header: step dots and the step's title
    static const wchar_t* const kTitlesEn[kSteps] = {L"Welcome to Loom. Pick your style", L"Theme and colors", L"Extras", L"Ready"};
    static const wchar_t* const kTitlesEs[kSteps] = {L"Bienvenido a Loom. Elige tu estilo", L"Tema y colores", L"Extras", L"Listo"};
    const float left = card.left + kPad, right = card.right - kPad;
    for (int i = 0; i < kSteps; ++i) {
        const float dx = left + i * 22.0f;
        const bool on = i == step_;
        p.FillRoundRect(D2D1::RectF(dx, card.top + 30.0f, dx + (on ? 26.0f : 10.0f) - 0.0f, card.top + 40.0f), 5.0f,
                        i <= step_ ? colors_.primary : colors_.outline_variant);
    }
    p.Text(Spanish() ? kTitlesEs[step_] : kTitlesEn[step_], D2D1::RectF(left, card.top + 50.0f, right, card.top + 92.0f), colors_.on_layer1,
           Font(26.0f, 800.0f));
    if (step_ == 0) {
        p.Text(T(L"Each choice is applied right away: look behind this window.",
                 L"Cada elección se aplica al momento: mira detrás de esta ventana."),
               D2D1::RectF(left, card.top + 92.0f, right, card.top + 116.0f), colors_.subtext, Font(14.0f));
    }

    // body, sliding with the page spring
    const float slide = page_.value * 60.0f;
    const D2D1_RECT_F body = D2D1::RectF(left + slide, card.top + 128.0f, right + slide, card.bottom - 92.0f);
    p.PushOpacity(std::clamp(1.0f - std::fabs(page_.value), 0.0f, 1.0f));
    switch (step_) {
        case 0: DrawStyleStep(p, body); break;
        case 1: DrawThemeStep(p, body); break;
        case 2: DrawExtrasStep(p, body); break;
        default: DrawDoneStep(p, body); break;
    }
    p.PopLayer();

    // footer
    const float fy = card.bottom - 70.0f;
    if (step_ < kSteps - 1) {
        Button(p, D2D1::RectF(left, fy, left + 190.0f, fy + 46.0f), T(L"Skip, keep mine", L"Saltar, dejar el mío"), HotId::Skip, false);
    }
    if (step_ > 0) Button(p, D2D1::RectF(right - 330.0f, fy, right - 190.0f, fy + 46.0f), T(L"Back", L"Atrás"), HotId::Back, false);
    Button(p, D2D1::RectF(right - 170.0f, fy, right, fy + 46.0f),
           step_ == kSteps - 1 ? T(L"Start", L"Empezar") : T(L"Next", L"Siguiente"), HotId::Next, true);
    p.PopLayer();
}

} // namespace loom::shell
