#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/tokens/palette.h"
#include "loom/m3e/tokens/shapes.h"

#include <d2d1_3.h>
#include <dwrite_3.h>
#include <string>

namespace loom::m3e {

/// Draws a rounded M3E surface with optional outline.
void DrawSurface(
    ID2D1DeviceContext5* ctx,
    D2D1_RECT_F rect,
    float radius,
    const ColorRgba& fill,
    const ColorRgba& border = ColorRgba{0, 0, 0, 0},
    float border_width = 0.0f);

/// Draws centered or left-aligned text using DirectWrite.
void DrawTextLabel(
    ID2D1DeviceContext5* ctx,
    IDWriteFactory5* dwrite,
    const std::wstring& text,
    D2D1_RECT_F rect,
    const ColorRgba& color,
    float font_size = 12.5f,
    DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_MEDIUM,
    DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_CENTER);

/// Interactive Material 3 Expressive pill button with spring-driven corner shape morphing
/// (pill <-> squircle) and tonal color transitions.
class ExpressiveTogglePill {
public:
    explicit ExpressiveTogglePill(std::wstring label = L"", bool initial_checked = false);

    void SetBounds(D2D1_RECT_F rect) noexcept { bounds_ = rect; }
    [[nodiscard]] D2D1_RECT_F Bounds() const noexcept { return bounds_; }
    [[nodiscard]] bool HitTest(float x, float y) const noexcept;

    void SetLabel(std::wstring label) { label_ = std::move(label); }
    void SetChecked(bool checked) noexcept;
    [[nodiscard]] bool IsChecked() const noexcept { return checked_; }

    void SetHovered(bool hovered) noexcept;
    void SetPressed(bool pressed) noexcept;
    bool Toggle() noexcept;

    /// Advances internal springs; returns true if still animating.
    bool Step(float dt) noexcept;

    void Render(ID2D1DeviceContext5* ctx, IDWriteFactory5* dwrite, const ColorScheme& scheme) const;

private:
    void UpdateTargets() noexcept;

    std::wstring label_;
    D2D1_RECT_F bounds_{};
    bool checked_ = false;
    bool hovered_ = false;
    bool pressed_ = false;

    SpringValue radius_spring_{shapes::kFull, springs::kFastSpatial, 0.05f};
    SpringValue active_blend_{0.0f, springs::kFastEffects, 0.002f};
    SpringValue hover_blend_{0.0f, springs::kFastEffects, 0.002f};
};

/// Interactive Material 3 Expressive thick-track slider with spring-animated handle width.
class ExpressiveSlider {
public:
    explicit ExpressiveSlider(float initial_value = 0.65f);

    void SetBounds(D2D1_RECT_F rect) noexcept { bounds_ = rect; }
    [[nodiscard]] D2D1_RECT_F Bounds() const noexcept { return bounds_; }
    [[nodiscard]] bool HitTest(float x, float y) const noexcept;

    void SetValue(float v) noexcept;
    [[nodiscard]] float Value() const noexcept { return value_; }

    void OnPointerDown(float x) noexcept;
    void OnPointerMove(float x) noexcept;
    void OnPointerUp() noexcept;
    [[nodiscard]] bool IsDragging() const noexcept { return dragging_; }

    bool Step(float dt) noexcept;
    void Render(ID2D1DeviceContext5* ctx, const ColorScheme& scheme) const;

private:
    void UpdateFromX(float x) noexcept;

    D2D1_RECT_F bounds_{};
    float value_ = 0.65f;
    bool dragging_ = false;
    SpringValue handle_width_{4.0f, springs::kFastSpatial, 0.05f};
};

} // namespace loom::m3e
