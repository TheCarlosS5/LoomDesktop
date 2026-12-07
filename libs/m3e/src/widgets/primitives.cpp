#include "loom/m3e/widgets/primitives.h"

#include <wrl/client.h>
#include <algorithm>

using Microsoft::WRL::ComPtr;

namespace loom::m3e {

void DrawSurface(
    ID2D1DeviceContext5* ctx,
    D2D1_RECT_F rect,
    float radius,
    const ColorRgba& fill,
    const ColorRgba& border,
    float border_width) {
    if (!ctx) return;

    const float w = rect.right - rect.left;
    const float h = rect.bottom - rect.top;
    if (w <= 0.0f || h <= 0.0f) return;

    const float r = shapes::ClampRadius(radius, w, h);
    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(rect, r, r);

    if (fill.a > 0.001f) {
        ComPtr<ID2D1SolidColorBrush> fill_brush;
        if (SUCCEEDED(ctx->CreateSolidColorBrush(fill.ToD2D(), &fill_brush))) {
            ctx->FillRoundedRectangle(rr, fill_brush.Get());
        }
    }

    if (border_width > 0.0f && border.a > 0.001f) {
        ComPtr<ID2D1SolidColorBrush> border_brush;
        if (SUCCEEDED(ctx->CreateSolidColorBrush(border.ToD2D(), &border_brush))) {
            ctx->DrawRoundedRectangle(rr, border_brush.Get(), border_width);
        }
    }
}

void DrawTextLabel(
    ID2D1DeviceContext5* ctx,
    IDWriteFactory5* dwrite,
    const std::wstring& text,
    D2D1_RECT_F rect,
    const ColorRgba& color,
    float font_size,
    DWRITE_FONT_WEIGHT weight,
    DWRITE_TEXT_ALIGNMENT align) {
    if (!ctx || !dwrite || text.empty()) return;

    ComPtr<IDWriteTextFormat> format;
    if (FAILED(dwrite->CreateTextFormat(
            L"Segoe UI Variable Text",
            nullptr,
            weight,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            font_size,
            L"",
            &format))) {
        return;
    }

    format->SetTextAlignment(align);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    ComPtr<ID2D1SolidColorBrush> brush;
    if (SUCCEEDED(ctx->CreateSolidColorBrush(color.ToD2D(), &brush))) {
        ctx->DrawText(
            text.c_str(),
            static_cast<UINT32>(text.size()),
            format.Get(),
            rect,
            brush.Get());
    }
}

ExpressiveTogglePill::ExpressiveTogglePill(std::wstring label, bool initial_checked)
    : label_(std::move(label)), checked_(initial_checked) {
    radius_spring_.Snap(checked_ ? shapes::kMedium : 18.0f);
    active_blend_.Snap(checked_ ? 1.0f : 0.0f);
    hover_blend_.Snap(0.0f);
}

bool ExpressiveTogglePill::HitTest(float x, float y) const noexcept {
    return x >= bounds_.left && x <= bounds_.right && y >= bounds_.top && y <= bounds_.bottom;
}

void ExpressiveTogglePill::SetChecked(bool checked) noexcept {
    if (checked_ != checked) {
        checked_ = checked;
        UpdateTargets();
    }
}

void ExpressiveTogglePill::SetHovered(bool hovered) noexcept {
    if (hovered_ != hovered) {
        hovered_ = hovered;
        UpdateTargets();
    }
}

void ExpressiveTogglePill::SetPressed(bool pressed) noexcept {
    if (pressed_ != pressed) {
        pressed_ = pressed;
        UpdateTargets();
    }
}

bool ExpressiveTogglePill::Toggle() noexcept {
    checked_ = !checked_;
    UpdateTargets();
    return checked_;
}

void ExpressiveTogglePill::UpdateTargets() noexcept {
    // M3E shape morphing: pill (18dp) -> squircle (8dp pressed / 11dp checked).
    if (pressed_) {
        radius_spring_.SetTarget(shapes::kSmall);
    } else if (checked_) {
        radius_spring_.SetTarget(shapes::kMedium);
    } else {
        radius_spring_.SetTarget(18.0f);
    }

    active_blend_.SetTarget(checked_ ? 1.0f : 0.0f);
    hover_blend_.SetTarget(pressed_ ? 1.0f : (hovered_ ? 0.65f : 0.0f));
}

bool ExpressiveTogglePill::Step(float dt) noexcept {
    bool moving = false;
    moving |= radius_spring_.Step(dt);
    moving |= active_blend_.Step(dt);
    moving |= hover_blend_.Step(dt);
    return moving;
}

void ExpressiveTogglePill::Render(
    ID2D1DeviceContext5* ctx,
    IDWriteFactory5* dwrite,
    const ColorScheme& scheme) const {
    const float t_active = active_blend_.value;
    const float t_hover = hover_blend_.value;

    ColorRgba base_fill = ColorRgba::Lerp(
        scheme.surface_container_high,
        scheme.primary_container,
        t_active);

    const ColorRgba state_tint = ColorRgba::Lerp(scheme.on_surface, scheme.on_primary_container, t_active);
    base_fill = ColorRgba::Lerp(base_fill, state_tint, t_hover * 0.12f);

    const ColorRgba text_color = ColorRgba::Lerp(
        scheme.on_surface_variant,
        scheme.on_primary_container,
        t_active);

    const ColorRgba border = ColorRgba::Lerp(
        scheme.outline_variant.WithAlpha(0.55f),
        scheme.primary.WithAlpha(0.35f),
        t_active);

    DrawSurface(ctx, bounds_, radius_spring_.value, base_fill, border, 1.0f);
    DrawTextLabel(ctx, dwrite, label_, bounds_, text_color, 12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD);
}

ExpressiveSlider::ExpressiveSlider(float initial_value)
    : value_(std::clamp(initial_value, 0.0f, 1.0f)) {}

bool ExpressiveSlider::HitTest(float x, float y) const noexcept {
    return x >= bounds_.left && x <= bounds_.right && y >= bounds_.top && y <= bounds_.bottom;
}

void ExpressiveSlider::SetValue(float v) noexcept {
    value_ = std::clamp(v, 0.0f, 1.0f);
}

void ExpressiveSlider::OnPointerDown(float x) noexcept {
    dragging_ = true;
    handle_width_.SetTarget(2.5f);
    UpdateFromX(x);
}

void ExpressiveSlider::OnPointerMove(float x) noexcept {
    if (dragging_) {
        UpdateFromX(x);
    }
}

void ExpressiveSlider::OnPointerUp() noexcept {
    dragging_ = false;
    handle_width_.SetTarget(4.0f);
}

void ExpressiveSlider::UpdateFromX(float x) noexcept {
    const float w = std::max(1.0f, bounds_.right - bounds_.left);
    value_ = std::clamp((x - bounds_.left) / w, 0.0f, 1.0f);
}

bool ExpressiveSlider::Step(float dt) noexcept {
    return handle_width_.Step(dt);
}

void ExpressiveSlider::Render(ID2D1DeviceContext5* ctx, const ColorScheme& scheme) const {
    if (!ctx) return;

    const float cy = 0.5f * (bounds_.top + bounds_.bottom);
    const float track_h = 10.0f;
    const float half_track = track_h * 0.5f;
    const float gap = 4.0f;
    const float handle_w = handle_width_.value;
    const float handle_h = 20.0f;

    const float usable_left = bounds_.left + handle_w * 0.5f;
    const float usable_right = bounds_.right - handle_w * 0.5f;
    const float handle_cx = usable_left + (usable_right - usable_left) * value_;

    // Active track (left of handle)
    const float active_right = handle_cx - handle_w * 0.5f - gap;
    if (active_right > bounds_.left + 2.0f) {
        D2D1_RECT_F active_rect = D2D1::RectF(bounds_.left, cy - half_track, active_right, cy + half_track);
        DrawSurface(ctx, active_rect, half_track, scheme.primary);
    }

    // Inactive track (right of handle)
    const float inactive_left = handle_cx + handle_w * 0.5f + gap;
    if (bounds_.right - inactive_left > 2.0f) {
        D2D1_RECT_F inactive_rect = D2D1::RectF(inactive_left, cy - half_track, bounds_.right, cy + half_track);
        DrawSurface(ctx, inactive_rect, half_track, scheme.surface_container_highest);
    }

    // Vertical M3E pill handle
    D2D1_RECT_F handle_rect = D2D1::RectF(
        handle_cx - handle_w * 0.5f,
        cy - handle_h * 0.5f,
        handle_cx + handle_w * 0.5f,
        cy + handle_h * 0.5f);
    DrawSurface(ctx, handle_rect, handle_w * 0.5f, scheme.primary);
}

} // namespace loom::m3e
