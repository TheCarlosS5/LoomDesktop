#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/text/type_engine.h"

#include <d2d1_3.h>
#include <wrl/client.h>

#include <string_view>

namespace loom::m3e {

enum class Corner { TopLeft, TopRight, BottomLeft, BottomRight };

/// Per-frame drawing helper over an ID2D1DeviceContext5 (all units in DIPs).
class Painter {
public:
    explicit Painter(ID2D1DeviceContext5* ctx);

    [[nodiscard]] ID2D1DeviceContext5* Ctx() const noexcept { return ctx_; }

    void FillRect(D2D1_RECT_F r, const ColorRgba& c);
    /// radius is clamped to half the shortest side (so kFull gives a pill).
    void FillRoundRect(D2D1_RECT_F r, float radius, const ColorRgba& c);
    void StrokeRoundRect(D2D1_RECT_F r, float radius, const ColorRgba& c, float width);
    void FillCircle(float cx, float cy, float radius, const ColorRgba& c);

    /// Arc starting at 12 o'clock, clockwise; `fraction` of a full turn (0..1).
    void Arc(float cx, float cy, float radius, float fraction, const ColorRgba& c, float width);
    /// Pie wedge from 12 o'clock, clockwise.
    void Pie(float cx, float cy, float radius, float fraction, const ColorRgba& c);

    /// The concave piece that rounds a screen corner: a square of `size` minus a quarter
    /// circle, filled so the empty side faces `corner`'s diagonal opposite.
    void ScreenCorner(D2D1_RECT_F square, Corner corner, const ColorRgba& c);

    /// Single line of text inside `box`, vertically centered, ellipsized if too long.
    void Text(std::wstring_view text, D2D1_RECT_F box, const ColorRgba& c, const FontSpec& font,
              DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);
    /// A prepared (e.g. wrapped) text layout with its top-left at (x, y).
    void DrawLayout(IDWriteTextLayout* layout, float x, float y, const ColorRgba& c);
    /// Material Symbols icon by ligature name, centered on (cx, cy).
    void Icon(std::wstring_view name, float cx, float cy, float size, const ColorRgba& c,
              float fill = 0.0f, float weight = 400.0f);

    /// Filled SVG path data (`d`, a static string: its geometry is cached) drawn from a
    /// `view` x `view` viewBox into the square `box`.
    void SvgPath(std::string_view data, D2D1_RECT_F box, const ColorRgba& c, float view = 24.0f);

    /// Bitmap scaled into `dest` with high-quality filtering.
    void DrawBitmap(ID2D1Bitmap* bitmap, D2D1_RECT_F dest, float opacity = 1.0f);
    /// Paints `c` through the bitmap's alpha (ii's ColorOverlay on icons).
    void TintBitmap(ID2D1Bitmap* bitmap, D2D1_RECT_F dest, const ColorRgba& c);
    /// Soft drop shadow under a rounded rectangle (ii's StyledRectangularShadow), cheap layered strokes.
    void Shadow(D2D1_RECT_F r, float radius, const ColorRgba& c, float spread = 8.0f, float offset_y = 2.0f);
    /// Apple Liquid Glass surface: translucent frosted tint, vertical specular sheen and dual-rim edge.
    void GlassPanel(D2D1_RECT_F r, float radius, const ColorRgba& base, bool dark, float alpha = 0.74f, bool shadow = true);
    /// macOS window traffic lights (red, yellow, green) starting with the first circle center at (left_x, cy).
    void TrafficLights(float left_x, float cy, bool hover_group);

    static float TextWidth(std::wstring_view text, const FontSpec& font);

    /// Clip following content to a rounded rectangle until PopMask().
    void PushRoundMask(D2D1_RECT_F r, float radius);
    /// Clip following content to a pie wedge (12 o'clock, clockwise) until PopLayer().
    void PushPieMask(float cx, float cy, float radius, float fraction);
    /// Draw following content at reduced opacity as one group (no double-blending of overlaps).
    void PushOpacity(float opacity);
    void PopLayer();

private:
    ID2D1SolidColorBrush* Brush(const ColorRgba& c);
    ID2D1StrokeStyle* RoundCaps();
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> PieGeometry(float cx, float cy, float radius, float fraction);

    ID2D1DeviceContext5* ctx_ = nullptr;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> round_caps_;
};

inline D2D1_RECT_F Inset(D2D1_RECT_F r, float dx, float dy) {
    return D2D1::RectF(r.left + dx, r.top + dy, r.right - dx, r.bottom - dy);
}

inline bool Contains(D2D1_RECT_F r, float x, float y) {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

/// Scales a background surface color's alpha by the global SurfaceOpacity() while keeping text/icons crisp.
inline ColorRgba SurfaceFill(const ColorRgba& c) noexcept {
    const float op = SurfaceOpacity();
    if (op >= 0.999f) return c;
    return c.WithAlpha(std::clamp(c.a * op, 0.14f, 1.0f));
}

} // namespace loom::m3e
