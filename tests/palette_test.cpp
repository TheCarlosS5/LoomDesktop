#include "loom/m3e/tokens/palette.h"

#include <cassert>
#include <cmath>
#include <iostream>

namespace {

float Luminance(const loom::m3e::ColorRgba& c) {
    return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
}

} // namespace

int main() {
    using namespace loom::m3e;

    constexpr uint32_t kSeed = 0xFF6750A4; // Pixel Indigo

    const ColorScheme dark_exp = GenerateColorScheme(kSeed, true, SchemeVariant::Expressive);
    const ColorScheme light_exp = GenerateColorScheme(kSeed, false, SchemeVariant::Expressive);
    const ColorScheme dark_tonal = GenerateColorScheme(kSeed, true, SchemeVariant::TonalSpot);

    assert(dark_exp.is_dark);
    assert(!light_exp.is_dark);
    assert(Luminance(light_exp.surface) > Luminance(dark_exp.surface) + 0.4f);

    // Primary and surface must have clear contrast
    assert(std::fabs(Luminance(dark_exp.primary) - Luminance(dark_exp.surface)) > 0.15f);
    assert(std::fabs(Luminance(light_exp.primary) - Luminance(light_exp.surface)) > 0.15f);

    // Expressive and TonalSpot should produce distinct tertiary hues
    const float tertiary_diff =
        std::fabs(dark_exp.tertiary.r - dark_tonal.tertiary.r) +
        std::fabs(dark_exp.tertiary.g - dark_tonal.tertiary.g) +
        std::fabs(dark_exp.tertiary.b - dark_tonal.tertiary.b);
    assert(tertiary_diff > 0.01f);

    std::cout << "loom_palette_test passed\n";
    return 0;
}
