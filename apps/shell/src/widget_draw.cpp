// Drawing of each desktop widget type.
#include "widgets.h"
#include "seasonal.h"
#include "settings.h"
#include "loom/m3e/text/type_engine.h"

#include "loom/m3e/render/gpu.h"

#include <dwrite.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwctype>
#include <tuple>
#include <vector>

namespace loom::shell {

using namespace loom::m3e;
namespace iis = loom::m3e::ii;

namespace {

constexpr float kCardRadius = 28.0f;
constexpr float kPi = 3.14159265358979f;

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }
FontSpec Font(float size, float weight = 400.0f) { return FontSpec{fonts::kMain, size, weight, -1.0f}; }
float Center(D2D1_RECT_F r) { return (r.top + r.bottom) * 0.5f; }
float MidX(D2D1_RECT_F r) { return (r.left + r.right) * 0.5f; }

std::wstring DateText(const SYSTEMTIME& st) {
    wchar_t buf[96]{};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, Spanish() ? L"dddd, d 'de' MMMM" : L"dddd, MMMM d", buf, 96, nullptr);
    std::wstring out = buf;
    if (!out.empty()) out[0] = static_cast<wchar_t>(std::towupper(out[0]));
    return out;
}

std::wstring TwoDigits(int v) {
    wchar_t buf[8];
    swprintf_s(buf, L"%02d", v);
    return buf;
}

std::wstring Duration(double s) {
    const int total = static_cast<int>(std::max(0.0, s));
    wchar_t buf[16];
    swprintf_s(buf, L"%d:%02d", total / 60, total % 60);
    return buf;
}

/// Text with a soft dark shadow, so it reads on any wallpaper.
void ShadowText(Painter& p, std::wstring_view text, D2D1_RECT_F box, const ColorRgba& c, const FontSpec& f,
                DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING) {
    p.Text(text, D2D1::RectF(box.left, box.top + 2.0f, box.right, box.bottom + 2.0f), ColorRgba{0, 0, 0, 0.35f}, f, align);
    p.Text(text, box, c, f, align);
}

/// A clock hand pointing at `deg` (0 = 12 o'clock), drawn as a rotated pill.
void Hand(Painter& p, float cx, float cy, float deg, float length, float width, float tail, const ColorRgba& c) {
    ID2D1DeviceContext5* ctx = p.Ctx();
    D2D1_MATRIX_3X2_F old;
    ctx->GetTransform(&old);
    ctx->SetTransform(D2D1::Matrix3x2F::Rotation(deg, D2D1::Point2F(cx, cy)) * old);
    p.FillRoundRect(D2D1::RectF(cx - width * 0.5f, cy - length, cx + width * 0.5f, cy + tail), width * 0.5f, c);
    ctx->SetTransform(old);
}

/// Material 3's 9-sided "cookie" (ii's clock face), in a 24-unit box. Built once: SvgPath caches
/// geometry by the string's address.
const std::string& CookiePath() {
    static const std::string path = [] {
        std::string s;
        char buf[48];
        for (int i = 0; i < 360; i += 2) {
            const float a = i * kPi / 180.0f;
            const float r = 12.0f * (0.91f + 0.09f * std::cos(9.0f * a));
            std::snprintf(buf, sizeof(buf), "%c%.3f %.3f", i ? 'L' : 'M', 12.0f + r * std::sin(a), 12.0f - r * std::cos(a));
            s += buf;
        }
        s += "Z";
        return s;
    }();
    return path;
}

void DrawWidgetShadow(Painter& p, D2D1_RECT_F r, float radius, const DesktopWidgets& owner) {
    const int sh = std::clamp(owner.WidgetShadow(), 0, 3);
    if (sh == 0) return;
    const float sh_alpha = sh == 1 ? 0.22f : sh == 2 ? 0.40f : 0.62f;
    const float sh_spread = sh == 1 ? 7.0f : sh == 2 ? 12.0f : 18.0f;
    const float sh_off = sh == 1 ? 2.0f : sh == 2 ? 4.0f : 6.5f;
    p.Shadow(r, radius, ColorRgba{0, 0, 0, owner.MacOs() && !owner.Dark() ? sh_alpha * 0.7f : sh_alpha}, sh_spread, sh_off);
}

void Card(Painter& p, D2D1_RECT_F r, const DesktopWidgets& owner) {
    const iis::Colors& c = owner.Colors();
    if (owner.MacOs()) {
        DrawWidgetShadow(p, r, 24.0f, owner);
        p.GlassPanel(r, 24.0f, c.layer0, owner.Dark(), 0.72f, false);
        return;
    }
    DrawWidgetShadow(p, r, kCardRadius, owner);
    p.FillRoundRect(r, kCardRadius, SurfaceFill(c.layer0.WithAlpha(0.94f)));
    p.StrokeRoundRect(r, kCardRadius, c.layer0_border, 1.0f);
}

D2D1_COLOR_F Col(const ColorRgba& c) { return D2D1::ColorF(c.r, c.g, c.b, c.a); }

/// A rounded rectangle filled with a two-color gradient (top to bottom, or left to right).
void GradientRoundRect(Painter& p, D2D1_RECT_F r, float radius, const ColorRgba& from, const ColorRgba& to, bool vertical = true) {
    ID2D1DeviceContext5* ctx = p.Ctx();
    const D2D1_GRADIENT_STOP stops[2] = {{0.0f, Col(from)}, {1.0f, Col(to)}};
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> coll;
    if (FAILED(ctx->CreateGradientStopCollection(stops, 2, &coll))) return;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
    const D2D1_POINT_2F end = vertical ? D2D1::Point2F(r.left, r.bottom) : D2D1::Point2F(r.right, r.top);
    if (FAILED(ctx->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.left, r.top), end), coll.Get(), &brush))) return;
    ctx->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), brush.Get());
}

/// A soft round glow: `c` at the center fading to nothing at `radius`.
void Glow(Painter& p, float cx, float cy, float radius, const ColorRgba& c) {
    ID2D1DeviceContext5* ctx = p.Ctx();
    const D2D1_GRADIENT_STOP stops[2] = {{0.0f, Col(c)}, {1.0f, Col(c.WithAlpha(0.0f))}};
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> coll;
    if (FAILED(ctx->CreateGradientStopCollection(stops, 2, &coll))) return;
    Microsoft::WRL::ComPtr<ID2D1RadialGradientBrush> brush;
    if (FAILED(ctx->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(D2D1::Point2F(cx, cy), D2D1::Point2F(0, 0), radius, radius), coll.Get(), &brush))) {
        return;
    }
    ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), brush.Get());
}

/// An open line through `pts`, round caps and joins.
void Polyline(Painter& p, const std::vector<D2D1_POINT_2F>& pts, const ColorRgba& c, float width) {
    if (pts.size() < 2) return;
    ID2D1DeviceContext5* ctx = p.Ctx();
    Microsoft::WRL::ComPtr<ID2D1Factory> factory;
    ctx->GetFactory(&factory);
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) return;
    sink->BeginFigure(pts[0], D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddLines(pts.data() + 1, static_cast<UINT32>(pts.size() - 1));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close())) return;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> style;
    factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                           D2D1_LINE_JOIN_ROUND),
                               nullptr, 0, &style);
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(ctx->CreateSolidColorBrush(Col(c), &brush))) return;
    ctx->DrawGeometry(geo.Get(), brush.Get(), width, style.Get());
}

/// The lyric line being sung and the next one (synced, or by the share of the song played).
void LyricLines(const sys::MediaState& m, const Lyrics* lyrics, double pos, std::wstring& now_line, std::wstring& next_line) {
    now_line.clear();
    next_line.clear();
    if (!m.has_session || m.title.empty()) return;
    if (!lyrics || lyrics->lines.empty()) {
        now_line = T(L"No lyrics for this song", L"Sin letra para esta canción");
    } else if (lyrics->synced) {
        const int i = lyrics->LineAt(pos + 0.25);
        now_line = i >= 0 ? lyrics->lines[static_cast<size_t>(i)].text : L"♪";
        if (now_line.empty()) now_line = L"♪";
        if (static_cast<size_t>(i + 1) < lyrics->lines.size()) next_line = lyrics->lines[static_cast<size_t>(i + 1)].text;
    } else {
        const size_t n = lyrics->lines.size();
        const size_t i = m.duration_s > 0.0 ? std::min(n - 1, static_cast<size_t>(pos / m.duration_s * n)) : 0;
        now_line = lyrics->lines[i].text;
        if (i + 1 < n) next_line = lyrics->lines[i + 1].text;
    }
}

} // namespace

// ======================================================================================
// clock

void WidgetWindow::DrawClock(Painter& p, D2D1_RECT_F r) {
    const iis::Colors& c = owner_.Colors();
    SYSTEMTIME now{};
    GetLocalTime(&now);
    int hour = now.wHour;
    if (!owner_.Clock24h()) hour = hour % 12 == 0 ? 12 : hour % 12;
    const std::wstring hh = owner_.Clock24h() ? TwoDigits(hour) : std::to_wstring(hour);
    const std::wstring mm = TwoDigits(now.wMinute);
    const std::wstring date = DateText(now);

    const std::wstring ss = TwoDigits(now.wSecond);
    auto font_fam = [](const wchar_t* fam, float size, float weight = 400.0f) { return FontSpec{fam, size, weight, -1.0f}; };

    switch (config.style) {
        case 0: {  // Digital: big time, the date under it
            ShadowText(p, hh + L":" + mm, D2D1::RectF(r.left, r.top, r.right, r.top + 130.0f), c.primary, Font(110.0f, 500.0f),
                       DWRITE_TEXT_ALIGNMENT_CENTER);
            ShadowText(p, date, D2D1::RectF(r.left, r.top + 130.0f, r.right, r.bottom - 10.0f), c.on_layer0, Font(22.0f, 500.0f),
                       DWRITE_TEXT_ALIGNMENT_CENTER);
            break;
        }
        case 1: {  // Stacked (Pixel lock screen): hours over minutes
            ShadowText(p, hh, D2D1::RectF(r.left, r.top, r.right, r.top + 120.0f), c.primary, Font(128.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            ShadowText(p, mm, D2D1::RectF(r.left, r.top + 110.0f, r.right, r.top + 230.0f), c.on_layer0, Font(128.0f, 700.0f),
                       DWRITE_TEXT_ALIGNMENT_CENTER);
            ShadowText(p, date, D2D1::RectF(r.left, r.top + 240.0f, r.right, r.bottom), c.on_layer0, Font(18.0f, 500.0f),
                       DWRITE_TEXT_ALIGNMENT_CENTER);
            break;
        }
        case 2:
        case 3: {  // Analog: ii's cookie, or a minimal dial
            const float size = r.right - r.left - 10.0f;
            const D2D1_RECT_F face = D2D1::RectF(MidX(r) - size * 0.5f, r.top + 4.0f, MidX(r) + size * 0.5f, r.top + 4.0f + size);
            const float cx = MidX(face), cy = Center(face), rad = size * 0.5f;
            const bool cookie = config.style == 2;
            DrawWidgetShadow(p, Inset(face, 10.0f, 10.0f), rad, owner_);
            if (cookie) {
                p.SvgPath(CookiePath(), face, c.primary_container);
                for (int i = 0; i < 12; ++i) {
                    const float a = i * 30.0f * kPi / 180.0f;
                    p.FillCircle(cx + std::sin(a) * rad * 0.72f, cy - std::cos(a) * rad * 0.72f, i % 3 == 0 ? 4.5f : 2.5f,
                                 c.on_primary_container.WithAlpha(0.55f));
                }
            } else {
                p.FillCircle(cx, cy, rad, c.layer0.WithAlpha(0.94f));
                p.StrokeRoundRect(face, rad, c.layer0_border, 1.0f);
                for (int i = 0; i < 60; ++i) {
                    const float a = i * 6.0f * kPi / 180.0f;
                    const bool major = i % 5 == 0;
                    const float r0 = rad * (major ? 0.80f : 0.86f), r1 = rad * 0.90f;
                    const float w = major ? 3.0f : 1.5f;
                    const float x0 = cx + std::sin(a) * r0, y0 = cy - std::cos(a) * r0;
                    const float x1 = cx + std::sin(a) * r1, y1 = cy - std::cos(a) * r1;
                    // A short radial pill per tick.
                    Hand(p, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, i * 6.0f, (r1 - r0) * 0.5f, w, (r1 - r0) * 0.5f,
                         major ? c.on_layer0 : c.subtext.WithAlpha(0.6f));
                }
            }
            const float sec = now.wSecond;
            const float minute = now.wMinute + sec / 60.0f;
            const float hours = (now.wHour % 12) + minute / 60.0f;
            const ColorRgba hour_c = cookie ? c.primary : c.on_layer0;
            const ColorRgba min_c = cookie ? c.on_primary_container : c.on_layer0;
            Hand(p, cx, cy, hours * 30.0f, rad * 0.45f, cookie ? 16.0f : 7.0f, cookie ? 0.0f : 10.0f, hour_c);
            Hand(p, cx, cy, minute * 6.0f, rad * 0.66f, cookie ? 10.0f : 4.0f, cookie ? 0.0f : 14.0f, min_c);
            if (cookie) {
                // ii: the seconds are a dot travelling around the face.
                const float a = sec * 6.0f * kPi / 180.0f;
                p.FillCircle(cx + std::sin(a) * rad * 0.84f, cy - std::cos(a) * rad * 0.84f, 6.0f, c.primary);
                p.FillCircle(cx, cy, 6.0f, c.on_primary_container);
            } else {
                Hand(p, cx, cy, sec * 6.0f, rad * 0.78f, 2.0f, 18.0f, c.primary);
                p.FillCircle(cx, cy, 5.0f, c.primary);
            }
            // Date pill under the face.
            const FontSpec f = Font(15.0f, 600.0f);
            const float tw = Painter::TextWidth(date, f) + 28.0f;
            const D2D1_RECT_F pill = D2D1::RectF(MidX(r) - tw * 0.5f, face.bottom + 10.0f, MidX(r) + tw * 0.5f, face.bottom + 42.0f);
            p.FillRoundRect(pill, 16.0f, c.layer0.WithAlpha(0.9f));
            p.Text(date, pill, c.on_layer0, f, DWRITE_TEXT_ALIGNMENT_CENTER);
            break;
        }
        case 4: {  // Nothing Dot Matrix (LMO / Doto)
            Card(p, r, owner_);
            const D2D1_RECT_F inner = Inset(r, 18.0f, 16.0f);
            // Dot-matrix time with accent pulsing colon & seconds pill.
            const std::wstring sep = (now.wSecond % 2 == 0) ? L":" : L" ";
            p.Text(hh + sep + mm, D2D1::RectF(inner.left, inner.top + 4.0f, inner.right - 64.0f, inner.top + 102.0f), c.on_layer0,
                   font_fam(L"Doto", 84.0f, 800.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            const D2D1_RECT_F sec_pill = D2D1::RectF(inner.right - 62.0f, inner.top + 28.0f, inner.right - 4.0f, inner.top + 74.0f);
            p.FillRoundRect(sec_pill, 14.0f, c.primary_container);
            p.Text(ss, sec_pill, c.on_primary_container, font_fam(L"Doto", 28.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            // Dotted seconds bar + uppercase date.
            const float bar_y = inner.bottom - 38.0f;
            const float step = (inner.right - inner.left) / 30.0f;
            const int lit = now.wSecond / 2;
            for (int i = 0; i < 30; ++i) {
                p.FillCircle(inner.left + step * (i + 0.5f), bar_y, i <= lit ? 2.6f : 1.7f,
                             i <= lit ? c.primary : c.outline_variant);
            }
            p.Text(date, D2D1::RectF(inner.left, inner.bottom - 24.0f, inner.right, inner.bottom), c.subtext,
                   font_fam(L"Doto", 15.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            break;
        }
        case 5: {  // LMO Albert Split: oversized primary HH + light MM | accent bar | weekday + day + month
            const float split_x = r.left + 258.0f;
            ShadowText(p, hh, D2D1::RectF(r.left, r.top + 2.0f, split_x - 16.0f, r.top + 98.0f), c.primary,
                       font_fam(L"Albert Sans", 96.0f, 800.0f), DWRITE_TEXT_ALIGNMENT_TRAILING);
            ShadowText(p, mm, D2D1::RectF(r.left, r.top + 88.0f, split_x - 16.0f, r.top + 186.0f), c.on_layer0,
                       font_fam(L"Albert Sans", 96.0f, 300.0f), DWRITE_TEXT_ALIGNMENT_TRAILING);
            p.FillRoundRect(D2D1::RectF(split_x, r.top + 26.0f, split_x + 4.0f, r.bottom - 26.0f), 2.0f, c.primary);
            wchar_t dow[32]{}, mon[32]{};
            GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &now, L"dddd", dow, 32, nullptr);
            GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &now, L"MMMM", mon, 32, nullptr);
            std::wstring wdow = dow, wmon = mon;
            if (!wdow.empty()) wdow[0] = static_cast<wchar_t>(std::towupper(wdow[0]));
            if (!wmon.empty()) wmon[0] = static_cast<wchar_t>(std::towupper(wmon[0]));
            const float rx = split_x + 18.0f;
            ShadowText(p, wdow, D2D1::RectF(rx, r.top + 30.0f, r.right, r.top + 56.0f), c.primary,
                       font_fam(L"Albert Sans", 17.0f, 700.0f));
            ShadowText(p, std::to_wstring(now.wDay), D2D1::RectF(rx, r.top + 56.0f, r.right, r.top + 132.0f), c.on_layer0,
                       font_fam(L"Albert Sans", 68.0f, 700.0f));
            ShadowText(p, wmon, D2D1::RectF(rx, r.top + 134.0f, r.right, r.top + 162.0f), c.on_layer0.WithAlpha(0.8f),
                       font_fam(L"Albert Sans", 17.0f, 500.0f));
            break;
        }
        case 6: {  // crDroid Cyber (Audiowide)
            Card(p, r, owner_);
            const D2D1_RECT_F inner = Inset(r, 20.0f, 16.0f);
            p.Text(hh + L":" + mm, D2D1::RectF(inner.left, inner.top + 2.0f, inner.right, inner.top + 96.0f), c.primary,
                   font_fam(L"Audiowide", 76.0f, 400.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            const D2D1_RECT_F bar = D2D1::RectF(inner.left + 20.0f, inner.top + 104.0f, inner.right - 20.0f, inner.top + 110.0f);
            p.FillRoundRect(bar, 3.0f, c.secondary_container);
            const float frac = static_cast<float>(now.wSecond) / 59.0f;
            p.FillRoundRect(D2D1::RectF(bar.left, bar.top, bar.left + std::max(8.0f, (bar.right - bar.left) * frac), bar.bottom), 3.0f, c.primary);
            p.Text(date + L"  ·  " + ss + L"s", D2D1::RectF(inner.left, inner.bottom - 30.0f, inner.right, inner.bottom), c.on_layer0,
                   font_fam(L"Audiowide", 13.5f, 400.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            break;
        }
        case 7: {  // LMO Art Sketch (Cabin Sketch)
            ShadowText(p, hh, D2D1::RectF(r.left, r.top + 2.0f, r.right, r.top + 124.0f), c.primary,
                       font_fam(L"Cabin Sketch", 118.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            ShadowText(p, mm, D2D1::RectF(r.left, r.top + 110.0f, r.right, r.top + 234.0f), c.on_layer0,
                       font_fam(L"Cabin Sketch", 118.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            const FontSpec df = font_fam(L"Cabin Sketch", 17.0f, 700.0f);
            const float tw = Painter::TextWidth(date, df) + 28.0f;
            const D2D1_RECT_F pill = D2D1::RectF(MidX(r) - tw * 0.5f, r.bottom - 42.0f, MidX(r) + tw * 0.5f, r.bottom - 10.0f);
            p.FillRoundRect(pill, 16.0f, c.primary_container.WithAlpha(0.92f));
            p.Text(date, pill, c.on_primary_container, df, DWRITE_TEXT_ALIGNMENT_CENTER);
            break;
        }
        case 8: {  // LMO Editorial Serif (Playfair Display)
            ShadowText(p, hh + L":" + mm, D2D1::RectF(r.left, r.top + 6.0f, r.right, r.top + 136.0f), c.on_layer0,
                       font_fam(L"Playfair Display", 104.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            p.FillRoundRect(D2D1::RectF(MidX(r) - 44.0f, r.top + 144.0f, MidX(r) + 44.0f, r.top + 147.0f), 1.5f, c.primary);
            ShadowText(p, date, D2D1::RectF(r.left, r.top + 158.0f, r.right, r.bottom - 8.0f), c.on_layer0.WithAlpha(0.9f),
                       font_fam(L"Playfair Display", 20.0f, 500.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            break;
        }
        case 10:
        case 11:
        case 12: DrawBigClock(p, r, config.style, false); break;
        default: {  // 9: LMO Typewriter (Special Elite)
            Card(p, r, owner_);
            const D2D1_RECT_F inner = Inset(r, 20.0f, 16.0f);
            const D2D1_RECT_F badge = D2D1::RectF(MidX(inner) - 66.0f, inner.top + 2.0f, MidX(inner) + 66.0f, inner.top + 26.0f);
            p.FillRoundRect(badge, 12.0f, c.secondary_container);
            p.Text(T(L"LOCAL TIME", L"HORA LOCAL"), badge, c.on_secondary_container, font_fam(L"Special Elite", 11.5f),
                   DWRITE_TEXT_ALIGNMENT_CENTER);
            p.Text(hh + L":" + mm + L":" + ss, D2D1::RectF(inner.left, inner.top + 34.0f, inner.right, inner.top + 114.0f), c.primary,
                   font_fam(L"Special Elite", 58.0f, 400.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            p.Text(date, D2D1::RectF(inner.left, inner.bottom - 28.0f, inner.right, inner.bottom), c.subtext,
                   font_fam(L"Special Elite", 15.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            break;
        }
    }
}

namespace {

/// The HyperOS clocks' digits (settings `clockFont`, see kClockFontCount):
/// 0-2 from fonts every Windows 10/11 has: Bahnschrift Bold Condensed (tall and narrow, as HyperOS),
/// Bahnschrift Light (thin, as iOS), Segoe UI Variable Display Bold (round and heavy, as One UI);
/// 3-8 from the fonts Loom ships (assets/fonts): Google Sans Flex (Pixel), Doto (dot matrix, as
/// Nothing OS), Playfair Display (serif), Audiowide (futuristic), Syne (bold) and Space Grotesk.
Microsoft::WRL::ComPtr<IDWriteFontFace> ClockFace(int font) {
    struct Spec {
        const wchar_t* family;
        DWRITE_FONT_WEIGHT weight;
        DWRITE_FONT_STRETCH stretch;
        bool loom;  // one of Loom's fonts (private collection)
    };
    static const Spec kSpecs[kClockFontCount] = {
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STRETCH_CONDENSED, false},
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_LIGHT, DWRITE_FONT_STRETCH_NORMAL, false},
        {L"Segoe UI Variable Display", DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STRETCH_NORMAL, false},
        {L"Google Sans Flex", DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STRETCH_NORMAL, true},
        {L"Doto", DWRITE_FONT_WEIGHT_BLACK, DWRITE_FONT_STRETCH_NORMAL, true},
        {L"Playfair Display", DWRITE_FONT_WEIGHT_EXTRA_BOLD, DWRITE_FONT_STRETCH_NORMAL, true},
        {L"Audiowide", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, true},
        {L"Syne", DWRITE_FONT_WEIGHT_EXTRA_BOLD, DWRITE_FONT_STRETCH_NORMAL, true},
        {L"Space Grotesk", DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STRETCH_NORMAL, true},
    };
    font = std::clamp(font, 0, kClockFontCount - 1);
    static Microsoft::WRL::ComPtr<IDWriteFontFace> faces[kClockFontCount];
    static bool tried[kClockFontCount] = {};
    Microsoft::WRL::ComPtr<IDWriteFontFace>& face = faces[font];
    if (tried[font]) return face;
    tried[font] = true;
    const Spec& spec = kSpecs[font];
    if (spec.loom) {
        face = TypeEngine::Get().FontFace(spec.family, static_cast<float>(spec.weight));
        if (face) return face;  // else: the condensed face below
    }
    Microsoft::WRL::ComPtr<IDWriteFactory> dw;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dw.GetAddressOf())))) {
        return face;
    }
    Microsoft::WRL::ComPtr<IDWriteFontCollection> fonts;
    if (FAILED(dw->GetSystemFontCollection(&fonts))) return face;
    for (const wchar_t* family : {spec.loom ? L"Bahnschrift" : spec.family, L"Bahnschrift", L"Segoe UI"}) {
        UINT32 index = 0;
        BOOL exists = FALSE;
        if (FAILED(fonts->FindFamilyName(family, &index, &exists)) || !exists) continue;
        Microsoft::WRL::ComPtr<IDWriteFontFamily> fam;
        Microsoft::WRL::ComPtr<IDWriteFont> font;
        if (FAILED(fonts->GetFontFamily(index, &fam)) ||
            FAILED(fam->GetFirstMatchingFont(spec.weight, spec.stretch, DWRITE_FONT_STYLE_NORMAL, &font))) {
            continue;
        }
        if (SUCCEEDED(font->CreateFontFace(&face))) break;
    }
    return face;
}

}  // namespace

/// Outline of `text` in the clock face `font` at 100 DIP, cached until the text or the font changes.
static ID2D1PathGeometry* GlyphGeometry(WidgetWindow::Glyphs& g, const std::wstring& text, int font) {
    if (g.geo && g.text == text && g.font == font) return g.geo.Get();
    g.geo.Reset();
    g.text = text;
    g.font = font;
    const auto face = ClockFace(font);
    if (!face || text.empty()) return nullptr;
    std::vector<UINT32> cps(text.begin(), text.end());
    std::vector<UINT16> ids(cps.size());
    if (FAILED(face->GetGlyphIndices(cps.data(), static_cast<UINT32>(cps.size()), ids.data()))) return nullptr;
    DWRITE_FONT_METRICS fm{};
    face->GetMetrics(&fm);
    std::vector<DWRITE_GLYPH_METRICS> gm(ids.size());
    face->GetDesignGlyphMetrics(ids.data(), static_cast<UINT32>(ids.size()), gm.data(), FALSE);
    constexpr float kEm = 100.0f;
    std::vector<float> advances(ids.size());
    for (size_t i = 0; i < ids.size(); ++i) {
        advances[i] = gm[i].advanceWidth * kEm / fm.designUnitsPerEm;
        if (text[i] == L':') advances[i] *= 0.82f;  // a tighter colon, like the lock screens
    }
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
    if (FAILED(GpuContext::Get().D2DFactory()->CreatePathGeometry(&geo))) return nullptr;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(&sink))) return nullptr;
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    face->GetGlyphRunOutline(kEm, ids.data(), advances.data(), nullptr, static_cast<UINT32>(ids.size()), FALSE, FALSE, sink.Get());
    if (FAILED(sink->Close())) return nullptr;
    // Variable fonts overlap their contours (a "4" is a stem plus a bar): merge them so strokes
    // only follow the silhouette.
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> merged;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> merged_sink;
    if (SUCCEEDED(GpuContext::Get().D2DFactory()->CreatePathGeometry(&merged)) && SUCCEEDED(merged->Open(&merged_sink)) &&
        SUCCEEDED(geo->Outline(nullptr, merged_sink.Get())) && SUCCEEDED(merged_sink->Close())) {
        geo = merged;
    }
    g.geo = geo;
    g.em = kEm;
    geo->GetBounds(nullptr, &g.bounds);
    return g.geo.Get();
}

void WidgetWindow::DrawBigClock(Painter& p, D2D1_RECT_F r, int style, bool labels) {
    const iis::Colors& c = owner_.Colors();
    ID2D1DeviceContext5* ctx = p.Ctx();
    SYSTEMTIME now{};
    GetLocalTime(&now);
    int hour = now.wHour;
    if (!owner_.Clock24h()) hour = hour % 12 == 0 ? 12 : hour % 12;
    const std::wstring hh = owner_.Clock24h() ? TwoDigits(hour) : std::to_wstring(hour);
    const std::wstring mm = TwoDigits(now.wMinute);
    wchar_t wd[32]{}, mo[48]{}, up[32]{}, md[64]{};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &now, L"ddd", wd, 32, nullptr);
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &now, L"MMMM", mo, 48, nullptr);
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &now, Spanish() ? L"d 'de' MMMM" : L"MMMM d", md, 64, nullptr);
    // Locale-aware upper case ("mié" -> "MIÉ"; towupper leaves accented letters alone).
    LCMapStringEx(LOCALE_NAME_USER_DEFAULT, LCMAP_UPPERCASE, wd, -1, up, 32, nullptr, nullptr, 0);
    std::wstring weekday = up, month = mo, monthday = md;
    if (!weekday.empty() && weekday.back() == L'.') weekday.pop_back();
    if (!month.empty()) month[0] = static_cast<wchar_t>(std::towupper(month[0]));
    if (!monthday.empty()) monthday[0] = static_cast<wchar_t>(std::towupper(monthday[0]));

    // Colors (Settings): two tones of the theme (the accent and a lighter one), white, or the accent.
    const ColorRgba white{1, 1, 1, 1};
    ColorRgba tone1 = c.primary, tone2 = c.primary.Mix(white, 0.55f);
    if (owner_.ClockTone() == 1) tone1 = white, tone2 = white.WithAlpha(0.88f);
    if (owner_.ClockTone() == 2) tone2 = tone1;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> b1, b2, shade;
    ctx->CreateSolidColorBrush(D2D1::ColorF(tone1.r, tone1.g, tone1.b, tone1.a), &b1);
    ctx->CreateSolidColorBrush(D2D1::ColorF(tone2.r, tone2.g, tone2.b, tone2.a), &b2);
    ctx->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 0.22f), &shade);
    if (!b1 || !b2 || !shade) return;

    // Draws `geo` fitted into `box` (keeping its proportions, aligned left or centered).
    const auto draw = [&](Glyphs& g, const std::wstring& text, D2D1_RECT_F box, bool fill, ID2D1Brush* brush, bool center) {
        ID2D1PathGeometry* geo = GlyphGeometry(g, text, owner_.ClockFont());
        if (!geo) {
            ShadowText(p, text, box, fill ? tone1 : tone2, Font((box.bottom - box.top) * 0.9f, 800.0f),
                       center ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);
            return;
        }
        const D2D1_RECT_F gb = g.bounds;
        const float gw = gb.right - gb.left, gh = gb.bottom - gb.top;
        if (gw <= 0.0f || gh <= 0.0f) return;
        const float k = std::min((box.right - box.left) / gw, (box.bottom - box.top) / gh);
        const float x = center ? MidX(box) - gw * k * 0.5f : box.left;
        const float y = box.top + ((box.bottom - box.top) - gh * k) * 0.5f;
        D2D1_MATRIX_3X2_F old;
        ctx->GetTransform(&old);
        const auto place = [&](float dx, float dy) {
            ctx->SetTransform(D2D1::Matrix3x2F::Translation(-gb.left, -gb.top) * D2D1::Matrix3x2F::Scale(k, k) *
                              D2D1::Matrix3x2F::Translation(x + dx, y + dy) * old);
        };
        if (fill) {
            place(0.0f, 3.0f);
            ctx->FillGeometry(geo, shade.Get());
            place(0.0f, 0.0f);
            ctx->FillGeometry(geo, brush);
        } else {
            place(0.0f, 2.0f);
            ctx->DrawGeometry(geo, shade.Get(), 3.2f / k);
            place(0.0f, 0.0f);
            ctx->DrawGeometry(geo, brush, 2.6f / k);
        }
        ctx->SetTransform(old);
    };

    switch (style) {
        case 10: {  // Giant: the time fills the widget, weekday pill and date on the right
            const float side = 150.0f;
            const D2D1_RECT_F time = D2D1::RectF(r.left, r.top + 6.0f, r.right - side - 14.0f, r.bottom - 6.0f);
            if (!labels) {
                draw(glyphs_[0], hh + L":" + mm, time, true, b1.Get(), false);
                break;
            }
            const D2D1_RECT_F col = D2D1::RectF(r.right - side, r.top, r.right, r.bottom);
            const float cy = Center(col);
            const D2D1_RECT_F pill = D2D1::RectF(col.left, cy - 92.0f, col.left + 96.0f, cy - 54.0f);
            p.FillRoundRect(pill, 19.0f, tone1);
            p.Text(weekday, pill, c.on_primary, Font(19.0f, 800.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            draw(glyphs_[2], std::to_wstring(now.wDay), D2D1::RectF(col.left, cy - 40.0f, col.right, cy + 40.0f), true, b2.Get(), false);
            ShadowText(p, month, D2D1::RectF(col.left, cy + 48.0f, col.right, cy + 80.0f), tone2, Font(22.0f, 700.0f));
            break;
        }
        case 11: {  // Stacked: filled hours over outlined minutes, the date at the side
            const D2D1_RECT_F top = D2D1::RectF(r.left, r.top, r.right, r.top + 268.0f);
            const D2D1_RECT_F bottom = D2D1::RectF(r.left, r.top + 282.0f, r.right, r.top + 550.0f);
            if (!labels) {
                draw(glyphs_[0], hh, top, true, b1.Get(), true);
                draw(glyphs_[1], mm, bottom, false, b2.Get(), true);
                break;
            }
            const D2D1_RECT_F line = D2D1::RectF(r.left, r.bottom - 40.0f, r.right, r.bottom);
            ShadowText(p, weekday + L"  ·  " + monthday, line, tone2, Font(22.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            break;
        }
        default: {  // 12: Outline: the whole time drawn in strokes, the date under it
            const D2D1_RECT_F time = D2D1::RectF(r.left, r.top, r.right, r.bottom - 56.0f);
            if (!labels) {
                draw(glyphs_[0], hh + L":" + mm, time, false, b1.Get(), true);
                break;
            }
            const D2D1_RECT_F line = D2D1::RectF(r.left, r.bottom - 46.0f, r.right, r.bottom);
            ShadowText(p, weekday + L"  ·  " + monthday, line, tone2, Font(24.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            break;
        }
    }
}

// ======================================================================================
// photo

void WidgetWindow::DrawPhoto(Painter& p, D2D1_RECT_F r) {
    const iis::Colors& c = owner_.Colors();
    const float radius = config.style == 1 ? (r.right - r.left) * 0.5f : kCardRadius;
    DrawWidgetShadow(p, r, radius, owner_);
    if (!photo_ || photo_->frames.empty()) {
        p.FillRoundRect(r, radius, c.layer0.WithAlpha(0.94f));
        p.Icon(L"add_photo_alternate", MidX(r), Center(r) - 14.0f, 40.0f, c.subtext);
        p.Text(T(L"Choose a photo with the image button", L"Elige una foto con el botón de imagen"),
               D2D1::RectF(r.left + 16.0f, Center(r) + 14.0f, r.right - 16.0f, Center(r) + 40.0f), c.subtext, Font(13.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }
    const uint64_t gen = GpuContext::Get().Generation();
    if (photo_generation_ != gen || photo_bitmaps_.size() != photo_->frames.size()) {
        photo_bitmaps_.assign(photo_->frames.size(), nullptr);
        photo_generation_ = gen;
    }
    const size_t i = std::min(photo_frame_, photo_->frames.size() - 1);
    if (!photo_bitmaps_[i]) {
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        p.Ctx()->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(photo_->width), static_cast<UINT32>(photo_->height)), photo_->frames[i].data(),
                              static_cast<UINT32>(photo_->width) * 4, props, &photo_bitmaps_[i]);
    }
    if (!photo_bitmaps_[i]) return;
    // Cover: crop the middle of the picture to the widget's shape.
    const float iw = static_cast<float>(photo_->width), ih = static_cast<float>(photo_->height);
    const float dw = r.right - r.left, dh = r.bottom - r.top;
    const float scale = std::max(dw / iw, dh / ih);
    const float sw = dw / scale, sh = dh / scale;
    const D2D1_RECT_F src = D2D1::RectF((iw - sw) * 0.5f, (ih - sh) * 0.5f, (iw + sw) * 0.5f, (ih + sh) * 0.5f);
    p.PushRoundMask(r, radius);
    p.Ctx()->DrawBitmap(photo_bitmaps_[i].Get(), &r, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src, nullptr);
    p.PopLayer();
    p.StrokeRoundRect(r, radius, ColorRgba{1, 1, 1, 0.08f}, 1.0f);
}

// ======================================================================================
// resources

void WidgetWindow::DrawResources(Painter& p, D2D1_RECT_F r) {
    const iis::Colors& c = owner_.Colors();
    const sys::ResourceState& res = owner_.Resources();
    Card(p, r, owner_);
    struct Item {
        const wchar_t* icon;
        const wchar_t* label;
        float value;
    };
    const Item items[] = {{L"memory", L"CPU", res.cpu}, {L"memory_alt", L"RAM", res.memory}, {L"swap_horiz", L"Swap", res.swap}};
    if (config.style == 0) {
        // Rings, ii's circular progress.
        const float col = (r.right - r.left - 20.0f) / 3.0f;
        for (int i = 0; i < 3; ++i) {
            const float cx = r.left + 10.0f + col * (i + 0.5f), cy = r.top + 62.0f;
            const float rad = 40.0f;
            p.StrokeRoundRect(D2D1::RectF(cx - rad, cy - rad, cx + rad, cy + rad), rad, c.secondary_container, 9.0f);
            const float v = std::clamp(items[i].value, 0.0f, 0.999f);
            if (v > 0.005f) p.Arc(cx, cy, rad, v, v > 0.9f ? c.error : c.primary, 9.0f);
            p.Text(std::to_wstring(std::lround(items[i].value * 100.0f)) + L"%", D2D1::RectF(cx - rad, cy - 14.0f, cx + rad, cy + 14.0f),
                   c.on_layer0, Font(19.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
            p.Text(items[i].label, D2D1::RectF(cx - col * 0.5f, cy + rad + 8.0f, cx + col * 0.5f, cy + rad + 30.0f), c.subtext,
                   Font(14.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        }
    } else {
        // Bars.
        float y = r.top + 22.0f;
        for (const Item& it : items) {
            p.Icon(it.icon, r.left + 34.0f, y + 16.0f, 22.0f, c.primary);
            p.Text(it.label, D2D1::RectF(r.left + 56.0f, y, r.right - 80.0f, y + 20.0f), c.on_layer0, Font(15.0f, 600.0f));
            p.Text(std::to_wstring(std::lround(it.value * 100.0f)) + L"%", D2D1::RectF(r.right - 90.0f, y, r.right - 22.0f, y + 20.0f),
                   c.subtext, Font(14.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_TRAILING);
            const D2D1_RECT_F bar = D2D1::RectF(r.left + 56.0f, y + 24.0f, r.right - 22.0f, y + 32.0f);
            p.FillRoundRect(bar, 4.0f, c.secondary_container);
            const float v = std::clamp(it.value, 0.0f, 1.0f);
            if (v > 0.01f) {
                p.FillRoundRect(D2D1::RectF(bar.left, bar.top, bar.left + std::max(8.0f, (bar.right - bar.left) * v), bar.bottom), 4.0f,
                                v > 0.9f ? c.error : c.primary);
            }
            y += 46.0f;
        }
    }
}

// ======================================================================================
// music

void WidgetWindow::DrawMusic(Painter& p, D2D1_RECT_F r) {
    const iis::Colors& c = owner_.Colors();
    const sys::MediaState& m = owner_.Media();
    const bool has = m.has_session && !m.title.empty();
    const sys::ImagePixels* art = has && m.art ? m.art.get() : nullptr;
    ID2D1DeviceContext5* ctx = p.Ctx();

    // Background: the cover shrunk to 10x10 and drawn across the card is a soft, blurred banner.
    p.Shadow(r, kCardRadius, ColorRgba{0, 0, 0, 0.35f});
    ID2D1Bitmap1* banner = nullptr;
    if (art) {
        if (banner_key_ != art || banner_pixels_.empty()) {
            constexpr int n = 10;
            banner_pixels_.assign(n * n * 4, 0);
            for (int by = 0; by < n; ++by) {
                for (int bx = 0; bx < n; ++bx) {
                    unsigned sum[4] = {0, 0, 0, 0}, count = 0;
                    for (int y = by * art->height / n; y < (by + 1) * art->height / n; ++y) {
                        for (int x = bx * art->width / n; x < (bx + 1) * art->width / n; ++x) {
                            const uint8_t* px = &art->pbgra[(static_cast<size_t>(y) * art->width + x) * 4];
                            for (int k = 0; k < 4; ++k) sum[k] += px[k];
                            ++count;
                        }
                    }
                    for (int k = 0; k < 4; ++k) banner_pixels_[(by * n + bx) * 4 + k] = static_cast<uint8_t>(count ? sum[k] / count : 0);
                }
            }
            banner_bitmap_.Reset();
        }
        banner = Bitmap(ctx, banner_bitmap_, art, banner_key_, banner_generation_, 10, 10, banner_pixels_.data());
    }
    p.PushRoundMask(r, kCardRadius);
    if (banner) {
        const float side = std::max(r.right - r.left, r.bottom - r.top) * 1.2f;
        const D2D1_RECT_F dest = D2D1::RectF(MidX(r) - side * 0.5f, Center(r) - side * 0.5f, MidX(r) + side * 0.5f, Center(r) + side * 0.5f);
        ctx->DrawBitmap(banner, &dest, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr, nullptr);
        p.FillRect(r, c.layer0.WithAlpha(owner_.Dark() ? 0.55f : 0.45f));
    } else {
        p.FillRect(r, c.layer0.WithAlpha(0.94f));
    }
    p.PopLayer();
    p.StrokeRoundRect(r, kCardRadius, c.layer0_border, 1.0f);

    ID2D1Bitmap1* cover_bmp = art ? Bitmap(ctx, art_bitmap_, art, art_key_, art_generation_, art->width, art->height, art->pbgra.data()) : nullptr;
    if (config.style == 2) {
        DrawMusicRound(p, r, cover_bmp, art);
        return;
    }
    const bool square = config.style == 1;
    const float pad = square ? 16.0f : 20.0f;
    const float cover_size = square ? (r.right - r.left - pad * 2) : 140.0f;
    const D2D1_RECT_F cover = D2D1::RectF(r.left + pad, r.top + pad, r.left + pad + cover_size, r.top + pad + cover_size);
    if (cover_bmp) {
        const float iw = static_cast<float>(art->width), ih = static_cast<float>(art->height);
        const float side = std::min(iw, ih);
        const D2D1_RECT_F src = D2D1::RectF((iw - side) * 0.5f, (ih - side) * 0.5f, (iw + side) * 0.5f, (ih + side) * 0.5f);
        p.PushRoundMask(cover, 20.0f);
        ctx->DrawBitmap(cover_bmp, &cover, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src, nullptr);
        p.PopLayer();
    } else {
        p.FillRoundRect(cover, 20.0f, c.layer2);
        p.Icon(L"music_note", MidX(cover), Center(cover), cover_size * 0.36f, c.subtext);
    }

    // Text column: beside the cover, or under it on the square card.
    const D2D1_RECT_F col = square ? D2D1::RectF(r.left + pad, cover.bottom + 10.0f, r.right - pad, r.bottom)
                                   : D2D1::RectF(cover.right + 18.0f, r.top + pad, r.right - pad, r.top + 180.0f - pad);
    const ColorRgba fg = c.on_layer0;
    p.Text(has ? m.title : std::wstring(T(L"Nothing playing", L"Nada sonando")), D2D1::RectF(col.left, col.top + 2.0f, col.right, col.top + 28.0f), fg,
           Font(18.0f, 700.0f), square ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);
    p.Text(has ? m.artist : std::wstring(T(L"Play something in any app", L"Reproduce algo en cualquier app")),
           D2D1::RectF(col.left, col.top + 28.0f, col.right, col.top + 50.0f), fg.WithAlpha(fg.a * 0.75f), Font(14.0f, 500.0f),
           square ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);

    const double pos = m.PositionNow();
    if (has && m.duration_s > 0.0) {
        const D2D1_RECT_F bar = D2D1::RectF(col.left, col.top + 62.0f, col.right, col.top + 66.0f);
        p.FillRoundRect(bar, 2.0f, fg.WithAlpha(0.2f));
        const float f = static_cast<float>(std::clamp(pos / m.duration_s, 0.0, 1.0));
        p.FillRoundRect(D2D1::RectF(bar.left, bar.top, bar.left + std::max(4.0f, (bar.right - bar.left) * f), bar.bottom), 2.0f, c.primary);
        p.Text(Duration(pos), D2D1::RectF(col.left, bar.bottom + 2.0f, col.left + 60.0f, bar.bottom + 18.0f), fg.WithAlpha(fg.a * 0.7f),
               Font(11.0f));
        p.Text(Duration(m.duration_s), D2D1::RectF(col.right - 60.0f, bar.bottom + 2.0f, col.right, bar.bottom + 18.0f),
               fg.WithAlpha(fg.a * 0.7f), Font(11.0f), DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    // Controls: previous, play/pause (filled), next.
    const float cy = col.top + 106.0f;
    const float cx = square ? MidX(col) : col.left + 76.0f;
    struct Btn {
        Hot id;
        const wchar_t* icon;
        float x, radius;
        bool filled;
    };
    const Btn buttons[] = {{Hot::Prev, L"skip_previous", cx - 58.0f, 18.0f, false},
                           {Hot::Play, m.playing ? L"pause" : L"play_arrow", cx, 24.0f, true},
                           {Hot::Next, L"skip_next", cx + 58.0f, 18.0f, false}};
    p.PushOpacity(has ? 1.0f : 0.5f);
    for (const Btn& b : buttons) {
        const bool hover = hover_ == b.id;
        if (b.filled) p.FillCircle(b.x, cy, b.radius, hover ? c.primary.Mix(c.on_primary, 0.88f) : c.primary);
        else if (hover) p.FillCircle(b.x, cy, b.radius, fg.WithAlpha(0.12f));
        p.Icon(b.icon, b.x, cy, b.filled ? 28.0f : 24.0f, b.filled ? c.on_primary : fg, 1.0f);
        if (has && !editing_) AddHot(D2D1::RectF(b.x - b.radius, cy - b.radius, b.x + b.radius, cy + b.radius), b.id);
    }
    p.PopLayer();

    // Lyrics: the line being sung, the next one dimmed under it.
    if (!owner_.LyricsEnabled()) return;
    const D2D1_RECT_F ly = square ? D2D1::RectF(r.left + 16.0f, r.bottom - 64.0f, r.right - 16.0f, r.bottom - 10.0f)
                                  : D2D1::RectF(r.left + 20.0f, r.top + 182.0f, r.right - 20.0f, r.bottom - 12.0f);
    if (!square) p.FillRect(D2D1::RectF(ly.left, ly.top - 6.0f, ly.right, ly.top - 5.0f), fg.WithAlpha(0.12f));
    const Lyrics* lyrics = owner_.CurrentLyrics();
    std::wstring now_line, next_line;
    if (!has) {
        now_line = L"";
    } else if (!lyrics || lyrics->lines.empty()) {
        now_line = T(L"No lyrics for this song", L"Sin letra para esta canción");
    } else if (lyrics->synced) {
        const int i = lyrics->LineAt(pos + 0.25);
        now_line = i >= 0 ? lyrics->lines[static_cast<size_t>(i)].text : L"♪";
        if (now_line.empty()) now_line = L"♪";
        if (static_cast<size_t>(i + 1) < lyrics->lines.size()) next_line = lyrics->lines[static_cast<size_t>(i + 1)].text;
    } else {
        // Plain lyrics: follow along by the share of the song played.
        const size_t n = lyrics->lines.size();
        const size_t i = m.duration_s > 0.0 ? std::min(n - 1, static_cast<size_t>(pos / m.duration_s * n)) : 0;
        now_line = lyrics->lines[i].text;
        if (i + 1 < n) next_line = lyrics->lines[i + 1].text;
    }
    p.Text(now_line, D2D1::RectF(ly.left, ly.top, ly.right, ly.top + 26.0f), fg, Font(17.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    p.Text(next_line, D2D1::RectF(ly.left, ly.top + 26.0f, ly.right, ly.top + 48.0f), fg.WithAlpha(fg.a * 0.55f), Font(14.0f, 500.0f),
           DWRITE_TEXT_ALIGNMENT_CENTER);
}

} // namespace loom::shell

namespace loom::shell {

namespace {

/// WMO weather code -> Material Symbols icon and a short description.
struct WeatherLook {
    const wchar_t* icon;
    const wchar_t* en;
    const wchar_t* es;
};

WeatherLook LookFor(int code, bool day) {
    if (code == 0) return {day ? L"clear_day" : L"bedtime", L"Clear", L"Despejado"};
    if (code <= 2) return {day ? L"partly_cloudy_day" : L"partly_cloudy_night", L"Partly cloudy", L"Parcialmente nublado"};
    if (code == 3) return {L"cloud", L"Overcast", L"Nublado"};
    if (code == 45 || code == 48) return {L"foggy", L"Fog", L"Niebla"};
    if (code >= 51 && code <= 57) return {L"rainy", L"Drizzle", L"Llovizna"};
    if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return {L"rainy", L"Rain", L"Lluvia"};
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return {L"weather_snowy", L"Snow", L"Nieve"};
    if (code >= 95) return {L"thunderstorm", L"Thunderstorm", L"Tormenta"};
    return {L"cloud", L"Cloudy", L"Nublado"};
}

std::wstring Degrees(double v) { return std::to_wstring(std::lround(v)) + L"°"; }

} // namespace

// ======================================================================================
// weather

void WidgetWindow::DrawWeather(Painter& p, D2D1_RECT_F r) {
    const iis::Colors& c = owner_.Colors();
    Card(p, r, owner_);
    const WeatherState* w = owner_.Weather(config.path);
    const size_t semi = config.path.find(L';', config.path.find(L';') + 1);
    std::wstring place = semi == std::wstring::npos ? L"" : config.path.substr(semi + 1);
    const size_t comma = place.find(L',');
    const std::wstring city = comma == std::wstring::npos ? place : place.substr(0, comma);

    if (!w || !w->ok) {
        p.Icon(w && w->failed ? L"cloud_off" : L"cloud_sync", MidX(r), Center(r) - 14.0f, 36.0f, c.subtext);
        p.Text(w && w->failed ? T(L"Weather unavailable", L"Clima no disponible") : T(L"Loading weather…", L"Cargando el clima…"),
               D2D1::RectF(r.left + 16.0f, Center(r) + 14.0f, r.right - 16.0f, Center(r) + 38.0f), c.subtext, Font(13.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }
    if (config.style == 1) {
        DrawWeatherSky(p, r, *w);
        return;
    }
    const WeatherLook look = LookFor(w->code, w->day);

    // Header: big icon in a tonal circle, temperature, condition and place.
    const float pad = 22.0f;
    const float icx = r.left + pad + 38.0f, icy = r.top + pad + 38.0f;
    p.FillCircle(icx, icy, 38.0f, c.primary_container);
    p.Icon(look.icon, icx, icy, 44.0f, c.on_primary_container, 1.0f);
    const float tx = icx + 54.0f;
    p.Text(Degrees(w->temp), D2D1::RectF(tx, r.top + pad - 6.0f, r.right - pad, r.top + pad + 46.0f), c.on_layer0, Font(44.0f, 600.0f));
    p.Text(T(look.en, look.es), D2D1::RectF(tx, r.top + pad + 46.0f, r.right - pad, r.top + pad + 68.0f), c.on_layer0, Font(15.0f, 600.0f));
    p.Icon(L"location_on", tx + 7.0f, r.top + pad + 82.0f, 15.0f, c.subtext);
    p.Text(city, D2D1::RectF(tx + 18.0f, r.top + pad + 72.0f, r.right - pad, r.top + pad + 92.0f), c.subtext, Font(13.0f, 500.0f));

    // Feels like / humidity / wind on the right of the compact card, or as chips in the large one.
    wchar_t buf[64];
    if (config.style == 0) {
        swprintf_s(buf, L"%ls %ls", T(L"Feels", L"Sensación"), Degrees(w->feels).c_str());
        p.Text(buf, D2D1::RectF(r.left + pad, r.bottom - 36.0f, MidX(r), r.bottom - 14.0f), c.subtext, Font(13.0f, 500.0f));
        if (!w->days.empty()) {
            swprintf_s(buf, L"↑%ls  ↓%ls", Degrees(w->days[0].hi).c_str(), Degrees(w->days[0].lo).c_str());
            p.Text(buf, D2D1::RectF(MidX(r), r.bottom - 36.0f, r.right - pad, r.bottom - 14.0f), c.subtext, Font(13.0f, 600.0f),
                   DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
        return;
    }

    struct Chip {
        const wchar_t* icon;
        std::wstring text;
    };
    swprintf_s(buf, L"%.0f%%", w->humidity);
    std::wstring hum = buf;
    swprintf_s(buf, L"%.0f km/h", w->wind);
    const Chip chips[] = {{L"thermostat", Degrees(w->feels)}, {L"humidity_percentage", hum}, {L"air", buf}};
    const float chip_y = r.top + pad + 104.0f;
    const float cw = (r.right - r.left - pad * 2.0f - 16.0f) / 3.0f;
    for (int i = 0; i < 3; ++i) {
        const D2D1_RECT_F chip = D2D1::RectF(r.left + pad + i * (cw + 8.0f), chip_y, r.left + pad + i * (cw + 8.0f) + cw, chip_y + 30.0f);
        p.FillRoundRect(chip, iis::rounding::kFull, c.secondary_container);
        p.Icon(chips[i].icon, chip.left + 18.0f, Center(chip), 16.0f, c.on_secondary_container);
        p.Text(chips[i].text, D2D1::RectF(chip.left + 30.0f, chip.top + 6.0f, chip.right - 6.0f, chip.bottom - 5.0f), c.on_secondary_container,
               Font(12.5f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    // Next days: name, icon, high/low.
    const size_t n = std::min<size_t>(w->days.size(), 4);
    if (n == 0) return;
    const float row_top = chip_y + 42.0f;
    const float dw = (r.right - r.left - pad * 2.0f) / static_cast<float>(n);
    for (size_t i = 0; i < n; ++i) {
        const auto& d = w->days[i];
        const float x0 = r.left + pad + dw * static_cast<float>(i);
        const WeatherLook dl = LookFor(d.code, true);
        p.Text(i == 0 ? std::wstring(T(L"Today", L"Hoy")) : d.name, D2D1::RectF(x0, row_top, x0 + dw, row_top + 18.0f),
               i == 0 ? c.primary : c.subtext, Font(12.5f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        p.Icon(dl.icon, x0 + dw * 0.5f, row_top + 32.0f, 22.0f, c.on_layer0);
        p.Text(Degrees(d.hi) + L" " + Degrees(d.lo), D2D1::RectF(x0, row_top + 46.0f, x0 + dw, row_top + 64.0f), c.on_layer0,
               Font(12.5f, 500.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

} // namespace loom::shell

namespace loom::shell {

namespace {

std::wstring Greeting() {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    if (now.wHour >= 5 && now.wHour < 12) return T(L"Good morning", L"Buenos días");
    if (now.wHour >= 12 && now.wHour < 19) return T(L"Good afternoon", L"Buenas tardes");
    return T(L"Good evening", L"Buenas noches");
}

std::wstring Uptime() {
    const ULONGLONG min = GetTickCount64() / 60000;
    wchar_t buf[64];
    if (min >= 1440) swprintf_s(buf, L"%llu d %llu h", min / 1440, (min / 60) % 24);
    else if (min >= 60) swprintf_s(buf, L"%llu h %llu min", min / 60, min % 60);
    else swprintf_s(buf, L"%llu min", min);
    return std::wstring(T(L"Up for ", L"Encendido hace ")) + buf;
}

/// A small M3 switch (track and thumb).
void Switch(Painter& p, float x, float cy, bool on, const iis::Colors& c) {
    const D2D1_RECT_F track = D2D1::RectF(x, cy - 12.0f, x + 44.0f, cy + 12.0f);
    if (on) {
        p.FillRoundRect(track, 12.0f, c.primary);
        p.FillCircle(track.right - 12.0f, cy, 8.0f, c.on_primary);
    } else {
        p.FillRoundRect(track, 12.0f, c.layer2);
        p.StrokeRoundRect(track, 12.0f, c.subtext, 1.5f);
        p.FillCircle(track.left + 12.0f, cy, 6.0f, c.subtext);
    }
}

} // namespace

// ======================================================================================
// weather, Ambxst's sky: the sun (or moon) on its arc between sunrise and sunset

void WidgetWindow::DrawWeatherSky(Painter& p, D2D1_RECT_F r, const WeatherState& w) {
    const iis::Colors& c = owner_.Colors();
    Card(p, r, owner_);
    const D2D1_RECT_F sky = D2D1::RectF(r.left + 10.0f, r.top + 10.0f, r.right - 10.0f, r.top + 162.0f);
    const bool cloudy = w.code >= 3;
    ColorRgba top = w.day ? ColorRgba{0.30f, 0.52f, 0.86f} : ColorRgba{0.06f, 0.07f, 0.19f};
    ColorRgba bottom = w.day ? ColorRgba{0.62f, 0.78f, 0.96f} : ColorRgba{0.20f, 0.21f, 0.42f};
    if (cloudy) {
        // Overcast: greyer by day; at night it stays a deep blue.
        top = top.Mix(w.day ? ColorRgba{0.45f, 0.48f, 0.55f} : ColorRgba{0.10f, 0.11f, 0.18f}, 0.55f);
        bottom = bottom.Mix(w.day ? ColorRgba{0.55f, 0.58f, 0.64f} : ColorRgba{0.18f, 0.19f, 0.30f}, 0.55f);
    }
    // A touch of the theme's color, so the sky sits with the rest of the desktop.
    top = top.Mix(c.primary, 0.88f);
    bottom = bottom.Mix(c.primary, 0.90f);
    p.PushRoundMask(sky, 20.0f);
    GradientRoundRect(p, sky, 20.0f, top, bottom);
    if (w.code >= 1) {
        // Soft clouds: large translucent blobs.
        const float cw = sky.right - sky.left;
        const struct {
            float x, y, rx;
        } blobs[] = {{0.18f, 0.30f, 34.0f}, {0.30f, 0.36f, 26.0f}, {0.70f, 0.22f, 30.0f}, {0.82f, 0.30f, 24.0f}, {0.55f, 0.62f, 40.0f}};
        for (const auto& b : blobs) Glow(p, sky.left + cw * b.x, sky.top + (sky.bottom - sky.top) * b.y, b.rx * 1.6f, ColorRgba{1, 1, 1, cloudy ? 0.16f : 0.09f});
    }
    // The arc, low across the sky.
    const float acx = MidX(sky), acy = sky.bottom + 46.0f;
    const float rx = (sky.right - sky.left) * 0.56f, ry = 128.0f;
    std::vector<D2D1_POINT_2F> arc;
    for (int i = 0; i <= 90; ++i) {
        const float th = kPi * i / 90.0f;
        arc.push_back(D2D1::Point2F(acx - rx * std::cos(th), acy - ry * std::sin(th)));
    }
    Polyline(p, arc, ColorRgba{1, 1, 1, 0.08f}, 14.0f);
    Polyline(p, arc, ColorRgba{1, 1, 1, 0.30f}, 2.0f);
    // Where the sun (or the moon) is now.
    SYSTEMTIME now{};
    GetLocalTime(&now);
    const double h = now.wHour + now.wMinute / 60.0;
    double t;
    if (w.day) {
        t = (h - w.sunrise_h) / std::max(0.5, w.sunset_h - w.sunrise_h);
    } else {
        const double night = 24.0 - w.sunset_h + w.sunrise_h;
        t = (h >= w.sunset_h ? h - w.sunset_h : h + 24.0 - w.sunset_h) / std::max(0.5, night);
    }
    t = std::clamp(t, 0.03, 0.97);
    const float th = static_cast<float>(kPi * t);
    const float sx = acx - rx * std::cos(th), sy = acy - ry * std::sin(th);
    if (w.day) {
        Glow(p, sx, sy, 34.0f, ColorRgba{1.0f, 0.96f, 0.80f, 0.55f});
        p.FillCircle(sx, sy, 12.0f, ColorRgba{1.0f, 0.98f, 0.90f});
    } else {
        Glow(p, sx, sy, 30.0f, ColorRgba{0.85f, 0.88f, 1.0f, 0.35f});
        p.FillCircle(sx, sy, 11.0f, ColorRgba{0.93f, 0.94f, 1.0f});
        p.FillCircle(sx + 5.0f, sy - 3.0f, 9.0f, top.Mix(bottom, 0.5f));  // crescent
    }
    const ColorRgba white{1, 1, 1, 1};
    p.Text(Degrees(w.temp) + L"C", D2D1::RectF(sky.left + 16.0f, sky.top + 10.0f, sky.left + 200.0f, sky.top + 54.0f), white, Font(34.0f, 700.0f));
    const WeatherLook look = LookFor(w.code, w.day);
    p.Text(T(look.en, look.es), D2D1::RectF(MidX(sky), sky.top + 14.0f, sky.right - 16.0f, sky.top + 36.0f), white.WithAlpha(0.85f),
           Font(14.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_TRAILING);
    const size_t semi = config.path.find(L';', config.path.find(L';') + 1);
    std::wstring place = semi == std::wstring::npos ? L"" : config.path.substr(semi + 1);
    if (const size_t comma = place.find(L','); comma != std::wstring::npos) place.resize(comma);
    p.Text(place, D2D1::RectF(MidX(sky), sky.top + 36.0f, sky.right - 16.0f, sky.top + 56.0f), white.WithAlpha(0.65f), Font(12.5f, 500.0f),
           DWRITE_TEXT_ALIGNMENT_TRAILING);
    p.PopLayer();

    // Next days, in a row with dividers.
    const D2D1_RECT_F row = D2D1::RectF(r.left + 10.0f, sky.bottom + 8.0f, r.right - 10.0f, r.bottom - 10.0f);
    p.FillRoundRect(row, 20.0f, c.layer1);
    const size_t n = std::min<size_t>(w.days.size(), 5);
    if (n == 0) return;
    const float dw = (row.right - row.left) / static_cast<float>(n);
    for (size_t i = 0; i < n; ++i) {
        const auto& d = w.days[i];
        const float x0 = row.left + dw * static_cast<float>(i);
        if (i) p.FillRect(D2D1::RectF(x0, row.top + 14.0f, x0 + 1.0f, row.bottom - 14.0f), c.outline_variant);
        p.Text(i == 0 ? std::wstring(T(L"Today", L"Hoy")) : d.name, D2D1::RectF(x0, row.top + 8.0f, x0 + dw, row.top + 26.0f), c.on_layer1,
               Font(13.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        p.Icon(LookFor(d.code, true).icon, x0 + dw * 0.5f, row.top + 42.0f, 22.0f, c.primary, 1.0f);
        p.Text((d.hi >= 0 ? L"+" : L"") + Degrees(d.hi), D2D1::RectF(x0, row.top + 56.0f, x0 + dw, row.top + 74.0f), c.on_layer1,
               Font(13.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        p.Text(Degrees(d.lo), D2D1::RectF(x0, row.top + 73.0f, x0 + dw, row.top + 90.0f), c.subtext, Font(12.0f, 500.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

// ======================================================================================
// music, Ambxst's card: a round cover inside a wavy progress ring

void WidgetWindow::DrawMusicRound(Painter& p, D2D1_RECT_F r, ID2D1Bitmap1* cover, const sys::ImagePixels* art) {
    const iis::Colors& c = owner_.Colors();
    const sys::MediaState& m = owner_.Media();
    const bool has = m.has_session && !m.title.empty();
    const ColorRgba fg = c.on_layer0;
    p.StrokeRoundRect(r, kCardRadius, c.primary.WithAlpha(0.55f), 2.0f);

    const float cx = MidX(r), cy = r.top + 124.0f;
    const float radius = 82.0f, ring = 100.0f;
    if (cover && art) {
        const float iw = static_cast<float>(art->width), ih = static_cast<float>(art->height);
        const float side = std::min(iw, ih);
        const D2D1_RECT_F src = D2D1::RectF((iw - side) * 0.5f, (ih - side) * 0.5f, (iw + side) * 0.5f, (ih + side) * 0.5f);
        const D2D1_RECT_F dst = D2D1::RectF(cx - radius, cy - radius, cx + radius, cy + radius);
        p.PushRoundMask(dst, radius);
        p.Ctx()->DrawBitmap(cover, &dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src, nullptr);
        p.PopLayer();
    } else {
        p.FillCircle(cx, cy, radius, c.layer2);
        p.Icon(L"music_note", cx, cy, 56.0f, c.subtext);
    }
    // The ring: 270 degrees, open at the bottom. Played: a wave; still to play: a thin line.
    const double pos = m.PositionNow();
    const float f = has && m.duration_s > 0.0 ? static_cast<float>(std::clamp(pos / m.duration_s, 0.0, 1.0)) : 0.0f;
    const float a0 = -135.0f, sweep = 270.0f, split = a0 + sweep * f;
    const float phase = static_cast<float>(pos) * 3.0f;  // the wave drifts while the song plays
    std::vector<D2D1_POINT_2F> played, rest;
    for (float a = a0; a <= split; a += 1.5f) {
        const float rad = a * kPi / 180.0f;
        const float rr = ring + 4.0f * std::sin(rad * 22.0f - phase);
        played.push_back(D2D1::Point2F(cx + rr * std::sin(rad), cy - rr * std::cos(rad)));
    }
    for (float a = split + 4.0f; a <= a0 + sweep; a += 2.0f) {
        const float rad = a * kPi / 180.0f;
        rest.push_back(D2D1::Point2F(cx + ring * std::sin(rad), cy - ring * std::cos(rad)));
    }
    Polyline(p, rest, fg.WithAlpha(0.28f), 4.0f);
    Polyline(p, played, c.primary, 4.5f);

    float y = cy + ring + 18.0f;
    p.Text(has ? m.title : std::wstring(T(L"Nothing playing", L"Nada sonando")), D2D1::RectF(r.left + 16.0f, y, r.right - 16.0f, y + 26.0f), fg,
           Font(18.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    p.Text(has ? m.artist : std::wstring(T(L"Play something in any app", L"Reproduce algo en cualquier app")),
           D2D1::RectF(r.left + 16.0f, y + 26.0f, r.right - 16.0f, y + 46.0f), fg.WithAlpha(0.8f), Font(14.0f, 500.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    p.Text(m.album, D2D1::RectF(r.left + 16.0f, y + 46.0f, r.right - 16.0f, y + 64.0f), fg.WithAlpha(0.6f), Font(13.0f, 500.0f),
           DWRITE_TEXT_ALIGNMENT_CENTER);
    y += 70.0f;
    if (owner_.LyricsEnabled()) {
        std::wstring now_line, next_line;
        LyricLines(m, owner_.CurrentLyrics(), pos, now_line, next_line);
        p.Text(now_line, D2D1::RectF(r.left + 14.0f, y, r.right - 14.0f, y + 34.0f), c.primary, Font(15.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        y += 42.0f;
    }
    // Controls: previous, a big rounded play/pause, next.
    const float by = y + 24.0f;
    p.PushOpacity(has ? 1.0f : 0.5f);
    const D2D1_RECT_F play = D2D1::RectF(cx - 30.0f, by - 24.0f, cx + 30.0f, by + 24.0f);
    p.FillRoundRect(play, 18.0f, hover_ == Hot::Play ? c.primary.Mix(c.on_primary, 0.88f) : c.primary);
    p.Icon(m.playing ? L"pause" : L"play_arrow", cx, by, 30.0f, c.on_primary, 1.0f);
    struct Side {
        Hot id;
        const wchar_t* icon;
        float x;
    };
    for (const Side& b : {Side{Hot::Prev, L"skip_previous", cx - 70.0f}, Side{Hot::Next, L"skip_next", cx + 70.0f}}) {
        if (hover_ == b.id) p.FillCircle(b.x, by, 20.0f, fg.WithAlpha(0.12f));
        p.Icon(b.icon, b.x, by, 26.0f, fg, 1.0f);
        if (has && !editing_) AddHot(D2D1::RectF(b.x - 20.0f, by - 20.0f, b.x + 20.0f, by + 20.0f), b.id);
    }
    if (has && !editing_) AddHot(play, Hot::Play);
    p.PopLayer();
    if (has && m.duration_s > 0.0) {
        p.Text(Duration(pos) + L" / " + Duration(m.duration_s), D2D1::RectF(r.left, by + 30.0f, r.right, by + 48.0f), fg.WithAlpha(0.65f),
               Font(12.0f, 500.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

// ======================================================================================
// calendar (Ambxst's month card)

void WidgetWindow::DrawCalendar(Painter& p, D2D1_RECT_F r) {
    const iis::Colors& c = owner_.Colors();
    Card(p, r, owner_);
    SYSTEMTIME today{};
    GetLocalTime(&today);
    int year = today.wYear, month = today.wMonth + cal_offset_;
    while (month < 1) { month += 12; --year; }
    while (month > 12) { month -= 12; ++year; }
    SYSTEMTIME first{};
    first.wYear = static_cast<WORD>(year);
    first.wMonth = static_cast<WORD>(month);
    first.wDay = 1;
    FILETIME ft{};
    SystemTimeToFileTime(&first, &ft);
    FileTimeToSystemTime(&ft, &first);  // fills in the day of the week
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    auto days_in = [](int y, int mo) {
        const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
        return mo == 2 && leap ? 29 : kDays[mo - 1];
    };
    const int lead = (first.wDayOfWeek + 6) % 7;  // weeks start on Monday
    const int prev_days = days_in(month == 1 ? year - 1 : year, month == 1 ? 12 : month - 1);
    const int count = days_in(year, month);

    // Header: month pill (back to today) and arrows.
    wchar_t title[64]{};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &first, L"MMMM yyyy", title, 64, nullptr);
    const D2D1_RECT_F pill = D2D1::RectF(r.left + 14.0f, r.top + 14.0f, r.right - 100.0f, r.top + 48.0f);
    p.FillRoundRect(pill, 17.0f, hover_ == Hot::CalToday ? c.layer1_hover : c.layer1);
    p.Text(title, pill, c.on_layer1, Font(15.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    if (!editing_) AddHot(pill, Hot::CalToday);
    for (const auto& [id, icon, x] : {std::tuple{Hot::CalPrev, L"chevron_left", r.right - 76.0f}, std::tuple{Hot::CalNext, L"chevron_right", r.right - 34.0f}}) {
        p.FillCircle(x, Center(pill), 17.0f, hover_ == id ? c.layer1_hover : c.layer1);
        p.Icon(icon, x, Center(pill), 22.0f, c.on_layer1);
        if (!editing_) AddHot(D2D1::RectF(x - 17.0f, pill.top, x + 17.0f, pill.bottom), id);
    }

    // Weekday initials (from the user's locale), Monday first.
    const float gx = r.left + 14.0f, gw = (r.right - r.left - 28.0f) / 7.0f;
    float y = pill.bottom + 12.0f;
    SYSTEMTIME monday{};
    monday.wYear = 2024;
    monday.wMonth = 1;
    monday.wDay = 1;  // a Monday
    for (int i = 0; i < 7; ++i) {
        monday.wDay = static_cast<WORD>(1 + i);
        wchar_t name[16]{};
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &monday, L"ddd", name, 16, nullptr);
        std::wstring s = name;
        while (!s.empty() && s.back() == L'.') s.pop_back();
        if (s.size() > 2) s.resize(2);
        if (!s.empty()) s[0] = static_cast<wchar_t>(std::towupper(s[0]));
        p.Text(s, D2D1::RectF(gx + gw * i, y, gx + gw * (i + 1), y + 18.0f), c.subtext, Font(12.5f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    y += 24.0f;
    p.FillRect(D2D1::RectF(gx + 4.0f, y, r.right - 18.0f, y + 1.0f), c.outline_variant);
    y += 6.0f;

    const float rh = (r.bottom - 12.0f - y) / 6.0f;
    const int today_cell = cal_offset_ == 0 ? lead + today.wDay - 1 : -1;
    if (today_cell >= 0) {
        // This week's row, softly highlighted.
        const float ry = y + rh * static_cast<float>(today_cell / 7);
        p.FillRoundRect(D2D1::RectF(gx, ry + 2.0f, r.right - 14.0f, ry + rh - 2.0f), (rh - 4.0f) * 0.5f, c.layer1);
    }
    for (int cell = 0; cell < 42; ++cell) {
        int day = cell - lead + 1;
        bool other = false;
        if (day < 1) {
            day += prev_days;
            other = true;
        } else if (day > count) {
            day -= count;
            other = true;
        }
        const float x0 = gx + gw * static_cast<float>(cell % 7), y0 = y + rh * static_cast<float>(cell / 7);
        const D2D1_RECT_F box = D2D1::RectF(x0, y0, x0 + gw, y0 + rh);
        const bool is_today = cell == today_cell;
        if (is_today) p.FillCircle(MidX(box), Center(box), std::min(gw, rh) * 0.5f - 2.0f, c.primary);
        p.Text(std::to_wstring(day), box, is_today ? c.on_primary : other ? c.subtext.WithAlpha(0.5f) : c.on_layer0,
               Font(13.5f, is_today ? 700.0f : 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

// ======================================================================================
// profile (Noctalia's card): account picture, name, the wallpaper as a banner

void WidgetWindow::DrawProfile(Painter& p, D2D1_RECT_F r) {
    const iis::Colors& c = owner_.Colors();
    Card(p, r, owner_);
    ID2D1DeviceContext5* ctx = p.Ctx();
    const bool compact = config.style == 1;
    auto draw_avatar = [&](float cx, float cy, float radius) {
        p.FillCircle(cx, cy, radius + 5.0f, c.primary);
        p.FillCircle(cx, cy, radius + 2.0f, c.layer0);
        ID2D1Bitmap1* bmp = avatar_custom_ && avatar_ && !avatar_->frames.empty()
                                ? Bitmap(ctx, avatar_bitmap_, avatar_.get(), avatar_key_, avatar_generation_, avatar_->width, avatar_->height,
                                         avatar_->frames[0].data())
                                : nullptr;
        if (bmp) {
            const float iw = static_cast<float>(avatar_->width), ih = static_cast<float>(avatar_->height), side = std::min(iw, ih);
            const D2D1_RECT_F src = D2D1::RectF((iw - side) * 0.5f, (ih - side) * 0.5f, (iw + side) * 0.5f, (ih + side) * 0.5f);
            const D2D1_RECT_F dst = D2D1::RectF(cx - radius, cy - radius, cx + radius, cy + radius);
            p.PushRoundMask(dst, radius);
            ctx->DrawBitmap(bmp, &dst, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src, nullptr);
            p.PopLayer();
        } else {
            // No picture set in Windows: the initial, as Start shows it.
            p.FillCircle(cx, cy, radius, c.primary_container);
            const std::wstring initial = user_name_.empty() ? L"?" : std::wstring(1, static_cast<wchar_t>(std::towupper(user_name_[0])));
            p.Text(initial, D2D1::RectF(cx - radius, cy - radius, cx + radius, cy + radius), c.on_primary_container, Font(radius * 0.9f, 700.0f),
                   DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        if (owner_.Christmas()) DrawSantaHat(p, cx - radius * 0.3f, cy - radius * 0.55f, radius * 1.15f, -18.0f);
    };
    if (compact) {
        const float cx = MidX(r);
        draw_avatar(cx, r.top + 84.0f, 56.0f);
        p.Text(Greeting(), D2D1::RectF(r.left + 12.0f, r.top + 152.0f, r.right - 12.0f, r.top + 172.0f), c.primary, Font(13.0f, 600.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
        p.Text(user_name_, D2D1::RectF(r.left + 12.0f, r.top + 172.0f, r.right - 12.0f, r.top + 222.0f), c.on_layer0, Font(18.0f, 700.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
        p.Text(Uptime(), D2D1::RectF(r.left + 12.0f, r.bottom - 32.0f, r.right - 12.0f, r.bottom - 12.0f), c.subtext, Font(12.0f, 500.0f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
        return;
    }
    const D2D1_RECT_F banner = D2D1::RectF(r.left + 10.0f, r.top + 10.0f, r.right - 10.0f, r.bottom - 10.0f);
    p.PushRoundMask(banner, 20.0f);
    ID2D1Bitmap1* wall = wallpaper_ && !wallpaper_->frames.empty()
                             ? Bitmap(ctx, wallpaper_bitmap_, wallpaper_.get(), wallpaper_key_, wallpaper_generation_, wallpaper_->width,
                                      wallpaper_->height, wallpaper_->frames[0].data())
                             : nullptr;
    if (wall) {
        // Cover the banner, keeping the picture's shape.
        const float bw = banner.right - banner.left, bh = banner.bottom - banner.top;
        const float iw = static_cast<float>(wallpaper_->width), ih = static_cast<float>(wallpaper_->height);
        const float s = std::max(bw / iw, bh / ih);
        const float sw = bw / s, sh = bh / s;
        const D2D1_RECT_F src = D2D1::RectF((iw - sw) * 0.5f, (ih - sh) * 0.5f, (iw + sw) * 0.5f, (ih + sh) * 0.5f);
        ctx->DrawBitmap(wall, &banner, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src, nullptr);
        GradientRoundRect(p, banner, 20.0f, ColorRgba{0, 0, 0, 0.62f}, ColorRgba{0, 0, 0, 0.12f}, false);
    } else {
        GradientRoundRect(p, banner, 20.0f, c.primary_container, c.layer1, false);
    }
    p.PopLayer();
    const float acx = banner.left + 74.0f, acy = Center(banner);
    draw_avatar(acx, acy, 50.0f);
    const ColorRgba fg = wall ? ColorRgba{1, 1, 1, 1} : c.on_layer0;
    const float tx = acx + 72.0f;
    p.Text(Greeting(), D2D1::RectF(tx, acy - 54.0f, banner.right - 12.0f, acy - 34.0f), wall ? fg.WithAlpha(0.8f) : c.primary, Font(13.0f, 600.0f));
    p.Text(user_name_, D2D1::RectF(tx, acy - 34.0f, banner.right - 12.0f, acy - 4.0f), fg, Font(22.0f, 700.0f));
    p.Text(user_login_, D2D1::RectF(tx, acy + 2.0f, banner.right - 12.0f, acy + 22.0f), fg.WithAlpha(0.85f), Font(13.0f, 500.0f));
    p.Text(Uptime(), D2D1::RectF(tx, acy + 24.0f, banner.right - 12.0f, acy + 44.0f), fg.WithAlpha(0.85f), Font(13.0f, 500.0f));
}

// ======================================================================================
// Pomodoro (Ambxst's): phase chip, reset, big time, bar, -1m / start / +1m, Auto and music sync

void WidgetWindow::DrawTimer(Painter& p, D2D1_RECT_F r) {
    const iis::Colors& c = owner_.Colors();
    Card(p, r, owner_);
    const TimerConfig t = ReadTimerConfig();
    const int left = TimerRemainingMs();
    const int total = (timer_work_ ? t.work_min : t.break_min) * 60000 + timer_extra_ms_;

    std::wstring chip = timer_work_ ? T(L"Work session", L"Sesión de trabajo") : T(L"Break", L"Descanso");
    if (timer_rounds_ > 0) chip += L" · " + std::to_wstring(timer_rounds_);
    const FontSpec cf = Font(13.0f, 700.0f);
    const D2D1_RECT_F pill = D2D1::RectF(r.left + 16.0f, r.top + 16.0f, r.left + 16.0f + Painter::TextWidth(chip, cf) + 50.0f, r.top + 48.0f);
    p.FillRoundRect(pill, 12.0f, timer_work_ ? c.layer1 : c.primary_container);
    p.Icon(timer_work_ ? L"work" : L"self_improvement", pill.left + 18.0f, Center(pill), 18.0f, timer_work_ ? c.primary : c.on_primary_container, 1.0f);
    p.Text(chip, D2D1::RectF(pill.left + 34.0f, pill.top, pill.right - 8.0f, pill.bottom), timer_work_ ? c.on_layer1 : c.on_primary_container, cf);
    const float rx = r.right - 34.0f, ry = Center(pill);
    p.FillRoundRect(D2D1::RectF(rx - 18.0f, ry - 16.0f, rx + 18.0f, ry + 16.0f), 12.0f, hover_ == Hot::TimerReset ? c.layer1_hover : c.layer1);
    p.Icon(L"restart_alt", rx, ry, 20.0f, c.on_layer1);
    if (!editing_) AddHot(D2D1::RectF(rx - 18.0f, ry - 16.0f, rx + 18.0f, ry + 16.0f), Hot::TimerReset);

    const int secs = (left + 999) / 1000;
    wchar_t buf[32];
    swprintf_s(buf, L"%02d : %02d", secs / 60, secs % 60);
    p.Text(buf, D2D1::RectF(r.left, pill.bottom + 6.0f, r.right, pill.bottom + 64.0f), c.on_layer0, Font(44.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    const D2D1_RECT_F bar = D2D1::RectF(r.left + 60.0f, pill.bottom + 70.0f, r.right - 60.0f, pill.bottom + 76.0f);
    p.FillRoundRect(bar, 3.0f, c.secondary_container);
    const float frac = total > 0 ? std::clamp(static_cast<float>(left) / static_cast<float>(total), 0.0f, 1.0f) : 0.0f;
    if (frac > 0.0f) p.FillRoundRect(D2D1::RectF(bar.left, bar.top, bar.left + std::max(6.0f, (bar.right - bar.left) * frac), bar.bottom), 3.0f, c.primary);

    // -1m, start / pause, +1m
    const float by = bar.bottom + 16.0f;
    const D2D1_RECT_F minus = D2D1::RectF(r.left + 16.0f, by, r.left + 76.0f, by + 44.0f);
    const D2D1_RECT_F plus = D2D1::RectF(r.right - 76.0f, by, r.right - 16.0f, by + 44.0f);
    const D2D1_RECT_F start = D2D1::RectF(minus.right + 10.0f, by, plus.left - 10.0f, by + 44.0f);
    for (const auto& [rect, id, label] : {std::tuple{minus, Hot::TimerMinus, L"-1m"}, std::tuple{plus, Hot::TimerPlus, L"+1m"}}) {
        p.FillRoundRect(rect, 14.0f, hover_ == id ? c.layer1_hover : c.layer1);
        p.Text(label, rect, c.on_layer1, Font(14.0f, 600.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        if (!editing_) AddHot(rect, id);
    }
    const bool paused = !timer_running_ && timer_left_ms_ >= 0;
    const std::wstring action = timer_running_ ? T(L"PAUSE", L"PAUSAR")
                                : paused       ? T(L"RESUME", L"CONTINUAR")
                                : timer_work_  ? T(L"START WORK", L"EMPEZAR")
                                               : T(L"START BREAK", L"DESCANSAR");
    const ColorRgba sbg = timer_running_ ? c.primary : c.secondary_container;
    const ColorRgba sfg = timer_running_ ? c.on_primary : c.on_secondary_container;
    p.FillRoundRect(start, 14.0f, hover_ == Hot::TimerStart ? sbg.Mix(sfg, 0.9f) : sbg);
    p.Text(action, start, sfg, Font(14.0f, 700.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    if (!editing_) AddHot(start, Hot::TimerStart);

    // Auto (next phase starts by itself) and music sync (pauses the music on breaks).
    const float ty = start.bottom + 24.0f;
    const FontSpec lf = Font(13.0f, 500.0f);
    const std::wstring auto_label = T(L"Auto", L"Auto"), sync_label = T(L"Pause music", L"Pausar música");
    const float aw = Painter::TextWidth(auto_label, lf), sw = Painter::TextWidth(sync_label, lf);
    const float total_w = aw + 8.0f + 44.0f + 28.0f + sw + 8.0f + 44.0f;
    float x = MidX(r) - total_w * 0.5f;
    p.Text(auto_label, D2D1::RectF(x, ty - 10.0f, x + aw + 2.0f, ty + 10.0f), c.subtext, lf);
    Switch(p, x + aw + 8.0f, ty, t.auto_next, c);
    if (!editing_) AddHot(D2D1::RectF(x, ty - 14.0f, x + aw + 52.0f, ty + 14.0f), Hot::TimerAuto);
    x += aw + 8.0f + 44.0f + 28.0f;
    p.Text(sync_label, D2D1::RectF(x, ty - 10.0f, x + sw + 2.0f, ty + 10.0f), c.subtext, lf);
    Switch(p, x + sw + 8.0f, ty, t.sync_media, c);
    if (!editing_) AddHot(D2D1::RectF(x, ty - 14.0f, x + sw + 52.0f, ty + 14.0f), Hot::TimerSync);
}

} // namespace loom::shell
