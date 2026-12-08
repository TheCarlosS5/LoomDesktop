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

} // namespace loom::shell
