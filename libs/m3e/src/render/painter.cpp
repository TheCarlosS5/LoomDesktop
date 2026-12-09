#include "loom/m3e/render/painter.h"

#include "loom/m3e/render/svg_path.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <unordered_map>

namespace loom::m3e {
namespace {

D2D1_POINT_2F PointOnCircle(float cx, float cy, float radius, float fraction) {
    const float angle = fraction * 2.0f * std::numbers::pi_v<float>;
    return D2D1::Point2F(cx + radius * std::sin(angle), cy - radius * std::cos(angle));
}

} // namespace

Painter::Painter(ID2D1DeviceContext5* ctx) : ctx_(ctx) {
    ctx_->GetFactory(&factory_);
}

void Painter::SvgPath(std::string_view data, D2D1_RECT_F box, const ColorRgba& c, float view) {
    if (!factory_ || data.empty() || view <= 0.0f) return;
    // Geometries are device independent: keep one per path (UI thread only).
    static ID2D1Factory* cache_factory = nullptr;
    static std::unordered_map<const char*, Microsoft::WRL::ComPtr<ID2D1PathGeometry>> cache;
    if (cache_factory != factory_.Get()) {
        cache.clear();
        cache_factory = factory_.Get();
    }
    auto it = cache.find(data.data());
    if (it == cache.end()) it = cache.emplace(data.data(), BuildSvgPath(factory_.Get(), data)).first;
    if (!it->second) return;
    D2D1_MATRIX_3X2_F old{};
    ctx_->GetTransform(&old);
    const float scale = std::min(box.right - box.left, box.bottom - box.top) / view;
    const D2D1::Matrix3x2F base = *D2D1::Matrix3x2F::ReinterpretBaseType(&old);
    ctx_->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(box.left, box.top) * base);
    ctx_->FillGeometry(it->second.Get(), Brush(c));
    ctx_->SetTransform(old);
}

ID2D1SolidColorBrush* Painter::Brush(const ColorRgba& c) {
    if (!brush_) {
        ctx_->CreateSolidColorBrush(c.ToD2D(), &brush_);
    } else {
        brush_->SetColor(c.ToD2D());
    }
    return brush_.Get();
}

ID2D1StrokeStyle* Painter::RoundCaps() {
    if (!round_caps_ && factory_) {
        const auto props = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
        factory_->CreateStrokeStyle(props, nullptr, 0, &round_caps_);
    }
    return round_caps_.Get();
}

void Painter::FillRect(D2D1_RECT_F r, const ColorRgba& c) {
    if (c.a <= 0.0f) return;
    ctx_->FillRectangle(r, Brush(c));
}

void Painter::FillRoundRect(D2D1_RECT_F r, float radius, const ColorRgba& c) {
    if (c.a <= 0.0f || r.right <= r.left || r.bottom <= r.top) return;
    const float rad = std::min({radius, (r.right - r.left) * 0.5f, (r.bottom - r.top) * 0.5f});
    ctx_->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), Brush(c));
}

void Painter::StrokeRoundRect(D2D1_RECT_F r, float radius, const ColorRgba& c, float width) {
    if (c.a <= 0.0f || width <= 0.0f) return;
    const float half = width * 0.5f;
    const D2D1_RECT_F inner = Inset(r, half, half);
    const float rad = std::max(0.0f, std::min({radius - half, (inner.right - inner.left) * 0.5f, (inner.bottom - inner.top) * 0.5f}));
    ctx_->DrawRoundedRectangle(D2D1::RoundedRect(inner, rad, rad), Brush(c), width);
}

void Painter::FillCircle(float cx, float cy, float radius, const ColorRgba& c) {
    if (c.a <= 0.0f || radius <= 0.0f) return;
    ctx_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), Brush(c));
}

void Painter::Arc(float cx, float cy, float radius, float fraction, const ColorRgba& c, float width) {
    fraction = std::clamp(fraction, 0.0f, 1.0f);
    if (c.a <= 0.0f || fraction <= 0.0f || !factory_) return;
    if (fraction >= 0.999f) {
        ctx_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), Brush(c), width);
        return;
    }
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> path;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
    sink->BeginFigure(PointOnCircle(cx, cy, radius, 0.0f), D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc(D2D1::ArcSegment(
        PointOnCircle(cx, cy, radius, fraction), D2D1::SizeF(radius, radius), 0.0f,
        D2D1_SWEEP_DIRECTION_CLOCKWISE, fraction > 0.5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    sink->Close();
    ctx_->DrawGeometry(path.Get(), Brush(c), width, RoundCaps());
}

Microsoft::WRL::ComPtr<ID2D1PathGeometry> Painter::PieGeometry(float cx, float cy, float radius, float fraction) {
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> path;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (!factory_ || FAILED(factory_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return nullptr;
    fraction = std::clamp(fraction, 0.0f, 0.9999f);
    sink->BeginFigure(D2D1::Point2F(cx, cy), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine(PointOnCircle(cx, cy, radius, 0.0f));
    sink->AddArc(D2D1::ArcSegment(
        PointOnCircle(cx, cy, radius, fraction), D2D1::SizeF(radius, radius), 0.0f,
        D2D1_SWEEP_DIRECTION_CLOCKWISE, fraction > 0.5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    return path;
}

void Painter::Pie(float cx, float cy, float radius, float fraction, const ColorRgba& c) {
    fraction = std::clamp(fraction, 0.0f, 1.0f);
    if (c.a <= 0.0f || fraction <= 0.0f) return;
    if (fraction >= 0.999f) {
        FillCircle(cx, cy, radius, c);
        return;
    }
    if (auto path = PieGeometry(cx, cy, radius, fraction)) ctx_->FillGeometry(path.Get(), Brush(c));
}

void Painter::PushPieMask(float cx, float cy, float radius, float fraction) {
    if (fraction >= 0.999f) {
        Microsoft::WRL::ComPtr<ID2D1EllipseGeometry> circle;
        factory_->CreateEllipseGeometry(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), &circle);
        ctx_->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), circle.Get()), nullptr);
        return;
    }
    auto path = PieGeometry(cx, cy, radius, std::max(0.0f, fraction));
    ctx_->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), path.Get()), nullptr);
}

void Painter::ScreenCorner(D2D1_RECT_F sq, Corner corner, const ColorRgba& c) {
    if (c.a <= 0.0f || !factory_) return;
    const float size = std::min(sq.right - sq.left, sq.bottom - sq.top);
    // The filled point is the screen corner itself; the arc bulges away from it.
    D2D1_POINT_2F tip{}, a{}, b{};
    D2D1_SWEEP_DIRECTION sweep = D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE;
    switch (corner) {
        case Corner::TopLeft:
            tip = {sq.left, sq.top}; a = {sq.left + size, sq.top}; b = {sq.left, sq.top + size};
            break;
        case Corner::TopRight:
            tip = {sq.right, sq.top}; a = {sq.right, sq.top + size}; b = {sq.right - size, sq.top};
            break;
        case Corner::BottomLeft:
            tip = {sq.left, sq.bottom}; a = {sq.left, sq.bottom - size}; b = {sq.left + size, sq.bottom};
            break;
        case Corner::BottomRight:
            tip = {sq.right, sq.bottom}; a = {sq.right - size, sq.bottom}; b = {sq.right, sq.bottom - size};
            break;
    }
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> path;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
    sink->BeginFigure(tip, D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine(a);
    sink->AddArc(D2D1::ArcSegment(b, D2D1::SizeF(size, size), 0.0f, sweep, D2D1_ARC_SIZE_SMALL));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    ctx_->FillGeometry(path.Get(), Brush(c));
}

void Painter::Text(std::wstring_view text, D2D1_RECT_F box, const ColorRgba& c, const FontSpec& font,
                   DWRITE_TEXT_ALIGNMENT align) {
    if (text.empty() || c.a <= 0.0f || box.right <= box.left) return;
    auto layout = TypeEngine::Get().Layout(text, font, box.right - box.left, box.bottom - box.top, align);
    if (!layout) return;
    ctx_->DrawTextLayout(D2D1::Point2F(box.left, box.top), layout.Get(), Brush(c),
                         D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT | D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void Painter::DrawLayout(IDWriteTextLayout* layout, float x, float y, const ColorRgba& c) {
    if (!layout || c.a <= 0.0f) return;
    ctx_->DrawTextLayout(D2D1::Point2F(x, y), layout, Brush(c), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
}

void Painter::Icon(std::wstring_view name, float cx, float cy, float size, const ColorRgba& c,
                   float fill, float weight) {
    if (name.empty() || c.a <= 0.0f) return;
    const FontSpec font{fonts::kIcons, size, weight, fill};
    // Generous box: the glyph is one em square, centered by the format's alignment.
    const float half = size;
    const D2D1_RECT_F box = D2D1::RectF(cx - half, cy - half, cx + half, cy + half);
    auto layout = TypeEngine::Get().Layout(name, font, box.right - box.left, box.bottom - box.top,
                                           DWRITE_TEXT_ALIGNMENT_CENTER);
    if (!layout) return;
    ctx_->DrawTextLayout(D2D1::Point2F(box.left, box.top), layout.Get(), Brush(c));
}

namespace {

/// Snap to device pixels. When the bitmap already has the destination's pixel size (icons
/// decoded for this DPI) it is then copied 1:1 instead of being resampled at a half-pixel
/// offset, which blurs or jags the edges.
D2D1_RECT_F SnapBitmapRect(ID2D1DeviceContext5* ctx, ID2D1Bitmap* bitmap, D2D1_RECT_F dest) {
    float dpi_x = 96.0f, dpi_y = 96.0f;
    ctx->GetDpi(&dpi_x, &dpi_y);
    const float sx = dpi_x / 96.0f, sy = dpi_y / 96.0f;
    const D2D1_SIZE_U px = bitmap->GetPixelSize();
    float w = std::round((dest.right - dest.left) * sx), h = std::round((dest.bottom - dest.top) * sy);
    if (std::fabs(w - static_cast<float>(px.width)) <= 2.0f && std::fabs(h - static_cast<float>(px.height)) <= 2.0f) {
        w = static_cast<float>(px.width);
        h = static_cast<float>(px.height);
    }
    const float cx = (dest.left + dest.right) * 0.5f * sx, cy = (dest.top + dest.bottom) * 0.5f * sy;
    const float left = std::round(cx - w * 0.5f), top = std::round(cy - h * 0.5f);
    return D2D1::RectF(left / sx, top / sy, (left + w) / sx, (top + h) / sy);
}

} // namespace

void Painter::DrawBitmap(ID2D1Bitmap* bitmap, D2D1_RECT_F dest, float opacity) {
    if (!bitmap || opacity <= 0.0f) return;
    dest = SnapBitmapRect(ctx_, bitmap, dest);
    ctx_->DrawBitmap(bitmap, &dest, opacity, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr, nullptr);
}

void Painter::TintBitmap(ID2D1Bitmap* bitmap, D2D1_RECT_F dest, const ColorRgba& c) {
    if (!bitmap || c.a <= 0.0f) return;
    dest = SnapBitmapRect(ctx_, bitmap, dest);
    const D2D1_SIZE_F size = bitmap->GetSize();
    const D2D1_RECT_F src = D2D1::RectF(0, 0, size.width, size.height);
    const auto previous = ctx_->GetAntialiasMode();
    ctx_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);  // required by FillOpacityMask
    ctx_->FillOpacityMask(bitmap, Brush(c), &dest, &src);
    ctx_->SetAntialiasMode(previous);
}

void Painter::Shadow(D2D1_RECT_F r, float radius, const ColorRgba& c, float spread, float offset_y) {
    if (c.a <= 0.0f || spread <= 0.0f) return;
    // Concentric strokes with falling alpha approximate a gaussian edge without an effect graph.
    constexpr int kSteps = 6;
    for (int i = kSteps; i >= 1; --i) {
        const float t = static_cast<float>(i) / kSteps;
        const float grow = spread * t;
        const D2D1_RECT_F rr = D2D1::RectF(r.left - grow, r.top - grow + offset_y, r.right + grow, r.bottom + grow + offset_y);
        const float alpha = c.a * (1.0f - t) * (1.0f - t) * 0.55f;
        FillRoundRect(rr, radius + grow, c.WithAlpha(alpha));
    }
}

void Painter::GlassPanel(D2D1_RECT_F r, float radius, const ColorRgba& base, bool dark, float alpha, bool shadow) {
    if (r.right <= r.left || r.bottom <= r.top) return;
    const float rad = std::min({radius, (r.right - r.left) * 0.5f, (r.bottom - r.top) * 0.5f});
    if (shadow) {
        Shadow(r, rad, ColorRgba{0.0f, 0.0f, 0.0f, dark ? 0.54f : 0.24f}, 14.0f, 5.0f);
    }
    const float eff = std::clamp(alpha * SurfaceOpacity(), 0.16f, 0.96f);
    const ColorRgba tint = dark
        ? ColorRgba::Lerp(base, ColorRgba{0.07f, 0.08f, 0.11f, 1.0f}, 0.42f).WithAlpha(eff)
        : ColorRgba::Lerp(base, ColorRgba{0.97f, 0.98f, 1.0f, 1.0f}, 0.55f).WithAlpha(std::max(eff, 0.24f));
    FillRoundRect(r, rad, tint);

    // Subtle Apple Liquid Glass vertical specular sheen inside the rounded bounds.
    PushRoundMask(r, rad);
    const D2D1_GRADIENT_STOP stops[3] = {
        {0.00f, D2D1::ColorF(1.0f, 1.0f, 1.0f, dark ? 0.13f : 0.42f)},
        {0.36f, D2D1::ColorF(1.0f, 1.0f, 1.0f, dark ? 0.02f : 0.07f)},
        {1.00f, D2D1::ColorF(1.0f, 1.0f, 1.0f, dark ? 0.05f : 0.16f)},
    };
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> coll;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> grad;
    if (SUCCEEDED(ctx_->CreateGradientStopCollection(stops, 3, &coll)) &&
        SUCCEEDED(ctx_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(0.0f, r.top), D2D1::Point2F(0.0f, r.bottom)), coll.Get(), &grad))) {
        ctx_->FillRectangle(r, grad.Get());
    }
    PopLayer();

    // Dual-rim edge: crisp bright inner glass catchlight + subtle outer contrast hairline.
    const D2D1_RECT_F inner = Inset(r, 1.0f, 1.0f);
    if (inner.right > inner.left && inner.bottom > inner.top) {
        StrokeRoundRect(inner, std::max(0.0f, rad - 1.0f),
                        ColorRgba{1.0f, 1.0f, 1.0f, dark ? 0.20f : 0.72f}, 1.0f);
    }
    StrokeRoundRect(r, rad, dark ? ColorRgba{0.0f, 0.0f, 0.0f, 0.46f} : ColorRgba{0.0f, 0.0f, 0.0f, 0.12f}, 1.0f);
}

void Painter::TrafficLights(float left_x, float cy, bool hover_group) {
    struct Dot { ColorRgba fill; ColorRgba stroke; const wchar_t* glyph; };
    static constexpr Dot kDots[3] = {
        {ColorRgba{1.00f, 0.373f, 0.341f, 1.0f}, ColorRgba{0.82f, 0.22f, 0.20f, 0.75f}, L"close"},
        {ColorRgba{0.996f, 0.737f, 0.180f, 1.0f}, ColorRgba{0.82f, 0.56f, 0.06f, 0.75f}, L"remove"},
        {ColorRgba{0.157f, 0.784f, 0.251f, 1.0f}, ColorRgba{0.08f, 0.60f, 0.16f, 0.75f}, L"open_in_full"},
    };
    constexpr float kR = 6.2f;
    constexpr float kStep = 20.0f;
    for (int i = 0; i < 3; ++i) {
        const float cx = left_x + static_cast<float>(i) * kStep;
        FillCircle(cx, cy, kR, kDots[i].fill);
        StrokeRoundRect(D2D1::RectF(cx - kR, cy - kR, cx + kR, cy + kR), kR, kDots[i].stroke, 0.8f);
        if (hover_group) {
            Icon(kDots[i].glyph, cx, cy, 9.0f, ColorRgba{0.15f, 0.05f, 0.02f, 0.80f}, 0.0f, 700.0f);
        }
    }
}

float Painter::TextWidth(std::wstring_view text, const FontSpec& font) {
    return TypeEngine::Get().MeasureWidth(text, font);
}

void Painter::PushRoundMask(D2D1_RECT_F r, float radius) {
    if (!factory_) return;
    const float rad = std::min({radius, (r.right - r.left) * 0.5f, (r.bottom - r.top) * 0.5f});
    Microsoft::WRL::ComPtr<ID2D1RoundedRectangleGeometry> geometry;
    factory_->CreateRoundedRectangleGeometry(D2D1::RoundedRect(r, rad, rad), &geometry);
    ctx_->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), geometry.Get()), nullptr);
}

void Painter::PushOpacity(float opacity) {
    ctx_->PushLayer(D2D1::LayerParameters1(
                        D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                        D2D1::IdentityMatrix(), std::clamp(opacity, 0.0f, 1.0f)),
                    nullptr);
}

void Painter::PopLayer() {
    ctx_->PopLayer();
}

} // namespace loom::m3e
