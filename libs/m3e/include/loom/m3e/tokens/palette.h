#pragma once

#include "loom/m3e/motion/spring.h"
#include <cstdint>

namespace loom::m3e {

enum class SchemeVariant {
    Expressive,
    TonalSpot,
    Vibrant,
    Neutral,
    Content,
    Fidelity,
    FruitSalad,
    Monochrome,
    Rainbow,
};

struct ColorScheme {
    bool is_dark = true;
    uint32_t seed_argb = 0xFF6750A4;

    ColorRgba background;
    ColorRgba on_background;
    ColorRgba surface;
    ColorRgba surface_dim;
    ColorRgba surface_bright;
    ColorRgba surface_container_lowest;
    ColorRgba surface_container_low;
    ColorRgba surface_container;
    ColorRgba surface_container_high;
    ColorRgba surface_container_highest;
    ColorRgba on_surface;
    ColorRgba on_surface_variant;

    ColorRgba primary;
    ColorRgba on_primary;
    ColorRgba primary_container;
    ColorRgba on_primary_container;

    ColorRgba secondary;
    ColorRgba on_secondary;
    ColorRgba secondary_container;
    ColorRgba on_secondary_container;

    ColorRgba tertiary;
    ColorRgba on_tertiary;
    ColorRgba tertiary_container;
    ColorRgba on_tertiary_container;

    ColorRgba outline;
    ColorRgba outline_variant;
    ColorRgba error;
    ColorRgba on_error;
    ColorRgba error_container;
    ColorRgba on_error_container;
    ColorRgba inverse_surface;
    ColorRgba inverse_on_surface;
};

/// Generates a Material 3 Expressive tonal palette using Google's material-color-utilities.
ColorScheme GenerateColorScheme(
    uint32_t seed_argb,
    bool is_dark,
    SchemeVariant variant = SchemeVariant::Expressive,
    double contrast_level = 0.0);

} // namespace loom::m3e
