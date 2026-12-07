#pragma once

// Design tokens of end-4's "illogical-impulse" (ii) shell, re-expressed for LoomDesktop.
// Values mirror ii's Appearance.qml so surfaces line up with the original look; the code
// that uses them is LoomDesktop's own.

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/tokens/palette.h"

namespace loom::m3e::ii {

namespace rounding {
inline constexpr float kUnsharpen = 2.0f;
inline constexpr float kVerySmall = 8.0f;
inline constexpr float kSmall = 12.0f;
inline constexpr float kNormal = 17.0f;
inline constexpr float kLarge = 23.0f;
inline constexpr float kFull = 9999.0f;
inline constexpr float kScreen = kLarge;
inline constexpr float kWindow = 18.0f;
} // namespace rounding

namespace font_size {
inline constexpr float kSmallest = 10.0f;
inline constexpr float kSmaller = 12.0f;
inline constexpr float kSmallie = 13.0f;
inline constexpr float kSmall = 15.0f;
inline constexpr float kNormal = 16.0f;
inline constexpr float kLarge = 17.0f;
inline constexpr float kLarger = 19.0f;
inline constexpr float kHuge = 22.0f;
} // namespace font_size

namespace sizes {
inline constexpr float kBarHeight = 40.0f;
inline constexpr float kBarCenterSideModuleWidth = 360.0f;            // verbose
inline constexpr float kBarCenterSideModuleWidthShortened = 280.0f;
inline constexpr float kBarCenterSideModuleWidthHellaShortened = 190.0f;
inline constexpr float kBarShortenScreenWidthThreshold = 1200.0f;
inline constexpr float kBarHellaShortenScreenWidthThreshold = 1000.0f;
inline constexpr float kElevationMargin = 10.0f;
} // namespace sizes

/// ii's motion vocabulary mapped onto M3E springs.
namespace motion {
inline constexpr SpringSpec kElementMove = springs::kDefaultSpatial;       // expressiveDefaultSpatial
inline constexpr SpringSpec kElementMoveSmall = springs::kFastSpatial;     // expressiveFastSpatial
inline constexpr SpringSpec kElementMoveFast = springs::kFastEffects;      // expressiveEffects
inline constexpr SpringSpec kTrail{260.0f, 0.95f};                         // trailing edge of tab indicators
} // namespace motion

/// ii's layer colors (Appearance.colors.*), derived from a Material 3 scheme.
struct Colors {
    ColorRgba layer0, on_layer0, layer0_border, layer0_hover, layer0_active;
    ColorRgba layer1, on_layer1, on_layer1_inactive, layer1_hover, layer1_active;
    ColorRgba layer2, on_layer2, layer2_hover, layer2_active;
    ColorRgba subtext;
    ColorRgba primary, on_primary;
    ColorRgba primary_container, on_primary_container, primary_container_hover, primary_container_active;
    ColorRgba secondary_container, on_secondary_container;
    ColorRgba secondary_container_hover, secondary_container_active;
    ColorRgba error, on_error;
    ColorRgba outline_variant;
    ColorRgba tooltip, on_tooltip;  // ii: colTooltip / colOnTooltip (inverse surface)
};

/// background_transparency: 0 = opaque bar (ii's default).
inline Colors DeriveColors(const ColorScheme& m3, float background_transparency = 0.0f) {
    Colors c;
    c.layer0 = m3.background.Transparentize(background_transparency);
    c.on_layer0 = m3.on_background;
    c.layer0_border = m3.outline_variant.Mix(c.layer0, 0.4f);
    c.layer0_hover = c.layer0.Mix(c.on_layer0, 0.9f);
    c.layer0_active = c.layer0.Mix(c.on_layer0, 0.8f);

    c.layer1 = m3.surface_container_low;
    c.on_layer1 = m3.on_surface_variant;
    c.on_layer1_inactive = c.on_layer1.Mix(c.layer1, 0.45f);
    c.layer1_hover = c.layer1.Mix(c.on_layer1, 0.92f);
    c.layer1_active = c.layer1.Mix(c.on_layer1, 0.85f);

    c.layer2 = m3.surface_container;
    c.on_layer2 = m3.on_surface;
    c.layer2_hover = c.layer2.Mix(c.on_layer2, 0.90f);
    c.layer2_active = c.layer2.Mix(c.on_layer2, 0.80f);

    c.subtext = m3.outline;
    c.primary = m3.primary;
    c.on_primary = m3.on_primary;
    c.primary_container = m3.primary_container;
    c.on_primary_container = m3.on_primary_container;
    c.primary_container_hover = m3.primary_container.Mix(m3.on_primary_container, 0.90f);
    c.primary_container_active = m3.primary_container.Mix(m3.on_primary_container, 0.80f);
    c.secondary_container = m3.secondary_container;
    c.on_secondary_container = m3.on_secondary_container;
    c.secondary_container_hover = m3.secondary_container.Mix(m3.on_secondary_container, 0.90f);
    c.secondary_container_active = m3.secondary_container.Mix(m3.on_secondary_container, 0.54f);
    c.error = m3.error;
    c.on_error = m3.on_error;
    c.outline_variant = m3.outline_variant;
    c.tooltip = m3.inverse_surface;
    c.on_tooltip = m3.inverse_on_surface;
    return c;
}

/// Blend between two themes (ii animates palette changes instead of snapping).
inline Colors Lerp(const Colors& a, const Colors& b, float t) {
    Colors out;
    out.layer0 = ColorRgba::Lerp(a.layer0, b.layer0, t);
    out.on_layer0 = ColorRgba::Lerp(a.on_layer0, b.on_layer0, t);
    out.layer0_border = ColorRgba::Lerp(a.layer0_border, b.layer0_border, t);
    out.layer0_hover = ColorRgba::Lerp(a.layer0_hover, b.layer0_hover, t);
    out.layer0_active = ColorRgba::Lerp(a.layer0_active, b.layer0_active, t);
    out.layer1 = ColorRgba::Lerp(a.layer1, b.layer1, t);
    out.on_layer1 = ColorRgba::Lerp(a.on_layer1, b.on_layer1, t);
    out.on_layer1_inactive = ColorRgba::Lerp(a.on_layer1_inactive, b.on_layer1_inactive, t);
    out.layer1_hover = ColorRgba::Lerp(a.layer1_hover, b.layer1_hover, t);
    out.layer1_active = ColorRgba::Lerp(a.layer1_active, b.layer1_active, t);
    out.layer2 = ColorRgba::Lerp(a.layer2, b.layer2, t);
    out.on_layer2 = ColorRgba::Lerp(a.on_layer2, b.on_layer2, t);
    out.layer2_hover = ColorRgba::Lerp(a.layer2_hover, b.layer2_hover, t);
    out.layer2_active = ColorRgba::Lerp(a.layer2_active, b.layer2_active, t);
    out.subtext = ColorRgba::Lerp(a.subtext, b.subtext, t);
    out.primary = ColorRgba::Lerp(a.primary, b.primary, t);
    out.on_primary = ColorRgba::Lerp(a.on_primary, b.on_primary, t);
    out.secondary_container = ColorRgba::Lerp(a.secondary_container, b.secondary_container, t);
    out.on_secondary_container = ColorRgba::Lerp(a.on_secondary_container, b.on_secondary_container, t);
    out.primary_container = ColorRgba::Lerp(a.primary_container, b.primary_container, t);
    out.on_primary_container = ColorRgba::Lerp(a.on_primary_container, b.on_primary_container, t);
    out.primary_container_hover = ColorRgba::Lerp(a.primary_container_hover, b.primary_container_hover, t);
    out.primary_container_active = ColorRgba::Lerp(a.primary_container_active, b.primary_container_active, t);
    out.secondary_container_hover = ColorRgba::Lerp(a.secondary_container_hover, b.secondary_container_hover, t);
    out.secondary_container_active = ColorRgba::Lerp(a.secondary_container_active, b.secondary_container_active, t);
    out.error = ColorRgba::Lerp(a.error, b.error, t);
    out.on_error = ColorRgba::Lerp(a.on_error, b.on_error, t);
    out.outline_variant = ColorRgba::Lerp(a.outline_variant, b.outline_variant, t);
    out.tooltip = ColorRgba::Lerp(a.tooltip, b.tooltip, t);
    out.on_tooltip = ColorRgba::Lerp(a.on_tooltip, b.on_tooltip, t);
    return out;
}

} // namespace loom::m3e::ii
