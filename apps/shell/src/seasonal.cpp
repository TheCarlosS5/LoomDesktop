#include "seasonal.h"

#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace loom::shell {

using Microsoft::WRL::ComPtr;
using m3e::ColorRgba;

namespace {

D2D1_COLOR_F Col(const ColorRgba& c) { return D2D1::ColorF(c.r, c.g, c.b, c.a); }

ComPtr<ID2D1SolidColorBrush> MakeBrush(ID2D1DeviceContext5* ctx, const ColorRgba& c) {
    ComPtr<ID2D1SolidColorBrush> brush;
    ctx->CreateSolidColorBrush(Col(c), &brush);
    return brush;
}

} // namespace

void DrawSantaHat(m3e::Painter& p, float cx, float base_y, float width, float tilt_deg) {
    ID2D1DeviceContext5* ctx = p.Ctx();
    ComPtr<ID2D1Factory> factory;
    ctx->GetFactory(&factory);
    D2D1_MATRIX_3X2_F old{};
    ctx->GetTransform(&old);
    ctx->SetTransform(D2D1::Matrix3x2F::Rotation(tilt_deg, D2D1::Point2F(cx, base_y)) * old);

    const float w = width;
    const float brim_h = w * 0.24f;
    // The red cone: from the brim up to a tip that flops over to the right.
    ComPtr<ID2D1PathGeometry> cone;
    ComPtr<ID2D1GeometrySink> sink;
    if (SUCCEEDED(factory->CreatePathGeometry(&cone)) && SUCCEEDED(cone->Open(&sink))) {
        const float y0 = base_y - brim_h * 0.5f;
        sink->BeginFigure(D2D1::Point2F(cx - w * 0.44f, y0), D2D1_FIGURE_BEGIN_FILLED);
        sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(cx - w * 0.40f, y0 - w * 0.55f), D2D1::Point2F(cx + w * 0.05f, y0 - w * 0.86f),
                                            D2D1::Point2F(cx + w * 0.50f, y0 - w * 0.48f)));
        sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(cx + w * 0.30f, y0 - w * 0.52f), D2D1::Point2F(cx + w * 0.40f, y0 - w * 0.20f),
                                            D2D1::Point2F(cx + w * 0.44f, y0)));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        auto red = MakeBrush(ctx, ColorRgba{0.84f, 0.16f, 0.17f, 1.0f});
        auto shade = MakeBrush(ctx, ColorRgba{0.55f, 0.06f, 0.08f, 0.55f});
        ctx->FillGeometry(cone.Get(), red.Get());
        ctx->DrawGeometry(cone.Get(), shade.Get(), std::max(0.8f, w * 0.03f));
    }
    // Fur brim and pompom.
    const ColorRgba fur{0.97f, 0.97f, 0.97f, 1.0f};
    const ColorRgba fur_shade{0.78f, 0.80f, 0.84f, 1.0f};
    const D2D1_RECT_F brim = D2D1::RectF(cx - w * 0.5f, base_y - brim_h, cx + w * 0.5f, base_y);
    p.FillRoundRect(D2D1::RectF(brim.left, brim.top + 1.0f, brim.right, brim.bottom + 1.0f), brim_h * 0.5f, fur_shade);
    p.FillRoundRect(brim, brim_h * 0.5f, fur);
    const float px = cx + w * 0.50f, py = base_y - brim_h * 0.5f - w * 0.48f;
    p.FillCircle(px, py + 0.8f, w * 0.13f, fur_shade);
    p.FillCircle(px, py, w * 0.13f, fur);
    ctx->SetTransform(old);
}

void DrawFairyLights(m3e::Painter& p, float x0, float x1, float y, float spacing) {
    if (x1 - x0 < spacing) return;
    ID2D1DeviceContext5* ctx = p.Ctx();
    // The wire sags between hooks.
    ComPtr<ID2D1Factory> factory;
    ctx->GetFactory(&factory);
    const int n = static_cast<int>((x1 - x0) / spacing);
    const float step = (x1 - x0) / static_cast<float>(n);
    std::vector<D2D1_POINT_2F> pts;
    for (int i = 0; i <= n * 4; ++i) {
        const float t = static_cast<float>(i) / 4.0f;
        const float frac = t - std::floor(t);
        pts.push_back(D2D1::Point2F(x0 + step * t, y + 3.0f * std::sin(frac * 3.14159265f)));
    }
    ComPtr<ID2D1PathGeometry> wire;
    ComPtr<ID2D1GeometrySink> sink;
    if (SUCCEEDED(factory->CreatePathGeometry(&wire)) && SUCCEEDED(wire->Open(&sink))) {
        sink->BeginFigure(pts[0], D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLines(pts.data() + 1, static_cast<UINT32>(pts.size() - 1));
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        sink->Close();
        auto green = MakeBrush(ctx, ColorRgba{0.16f, 0.36f, 0.22f, 0.9f});
        ctx->DrawGeometry(wire.Get(), green.Get(), 1.2f);
    }
    static const ColorRgba kBulbs[] = {
        {1.00f, 0.32f, 0.30f, 1.0f}, {1.00f, 0.80f, 0.25f, 1.0f}, {0.35f, 0.85f, 0.45f, 1.0f}, {0.35f, 0.65f, 1.00f, 1.0f}, {0.95f, 0.45f, 0.90f, 1.0f}};
    for (int i = 0; i < n; ++i) {
        const float bx = x0 + step * (static_cast<float>(i) + 0.5f);
        const float by = y + 3.0f + 3.5f;
        const ColorRgba& c = kBulbs[i % 5];
        p.FillCircle(bx, by, 5.5f, c.WithAlpha(0.25f));  // glow
        p.FillRoundRect(D2D1::RectF(bx - 2.6f, by - 3.0f, bx + 2.6f, by + 4.0f), 2.6f, c);
        p.FillRect(D2D1::RectF(bx - 1.6f, by - 4.6f, bx + 1.6f, by - 2.6f), ColorRgba{0.25f, 0.27f, 0.25f, 1.0f});
    }
}

} // namespace loom::shell
