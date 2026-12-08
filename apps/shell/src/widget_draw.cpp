// Drawing of each desktop widget type.
#include "widgets.h"

#include "loom/m3e/render/gpu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwctype>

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

void Card(Painter& p, D2D1_RECT_F r, const iis::Colors& c) {
    p.Shadow(r, kCardRadius, ColorRgba{0, 0, 0, 0.35f});
    p.FillRoundRect(r, kCardRadius, c.layer0.WithAlpha(0.94f));
    p.StrokeRoundRect(r, kCardRadius, c.layer0_border, 1.0f);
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
        default: {  // Analog: ii's cookie, or a minimal dial
            const float size = r.right - r.left - 10.0f;
            const D2D1_RECT_F face = D2D1::RectF(MidX(r) - size * 0.5f, r.top + 4.0f, MidX(r) + size * 0.5f, r.top + 4.0f + size);
            const float cx = MidX(face), cy = Center(face), rad = size * 0.5f;
            const bool cookie = config.style == 2;
            p.Shadow(Inset(face, 10.0f, 10.0f), rad, ColorRgba{0, 0, 0, 0.35f}, 12.0f, 3.0f);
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
    }
}

// ======================================================================================
// photo

void WidgetWindow::DrawPhoto(Painter& p, D2D1_RECT_F r) {
    const iis::Colors& c = owner_.Colors();
    const float radius = config.style == 1 ? (r.right - r.left) * 0.5f : kCardRadius;
    p.Shadow(r, radius, ColorRgba{0, 0, 0, 0.35f});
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
    Card(p, r, c);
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

    const bool square = config.style == 1;
    const float pad = square ? 16.0f : 20.0f;
    const float cover_size = square ? (r.right - r.left - pad * 2) : 140.0f;
    const D2D1_RECT_F cover = D2D1::RectF(r.left + pad, r.top + pad, r.left + pad + cover_size, r.top + pad + cover_size);
    ID2D1Bitmap1* cover_bmp = art ? Bitmap(ctx, art_bitmap_, art, art_key_, art_generation_, art->width, art->height, art->pbgra.data()) : nullptr;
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
    Card(p, r, c);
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
