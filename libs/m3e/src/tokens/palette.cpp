#include "loom/m3e/tokens/palette.h"

#include "cpp/cam/hct.h"
#include "cpp/dynamiccolor/material_dynamic_colors.h"
#include "cpp/scheme/scheme_content.h"
#include "cpp/scheme/scheme_expressive.h"
#include "cpp/scheme/scheme_fidelity.h"
#include "cpp/scheme/scheme_fruit_salad.h"
#include "cpp/scheme/scheme_monochrome.h"
#include "cpp/scheme/scheme_rainbow.h"
#include "cpp/scheme/scheme_neutral.h"
#include "cpp/scheme/scheme_tonal_spot.h"
#include "cpp/scheme/scheme_vibrant.h"

#include <memory>

namespace loom::m3e {
namespace {

using namespace material_color_utilities;

ColorScheme ExtractFromDynamicScheme(const DynamicScheme& ds, uint32_t seed_argb, bool is_dark) {
    // DynamicColor::GetArgb() is non-const in material-color-utilities, so take a mutable copy.
    auto get = [&ds](DynamicColor dc) -> ColorRgba {
        return ColorRgba::FromArgb(static_cast<uint32_t>(dc.GetArgb(ds)));
    };

    ColorScheme out;
    out.is_dark = is_dark;
    out.seed_argb = seed_argb;

    out.background = get(MaterialDynamicColors::Background());
    out.on_background = get(MaterialDynamicColors::OnBackground());
    out.surface = get(MaterialDynamicColors::Surface());
    out.surface_dim = get(MaterialDynamicColors::SurfaceDim());
    out.surface_bright = get(MaterialDynamicColors::SurfaceBright());
    out.surface_container_lowest = get(MaterialDynamicColors::SurfaceContainerLowest());
    out.surface_container_low = get(MaterialDynamicColors::SurfaceContainerLow());
    out.surface_container = get(MaterialDynamicColors::SurfaceContainer());
    out.surface_container_high = get(MaterialDynamicColors::SurfaceContainerHigh());
    out.surface_container_highest = get(MaterialDynamicColors::SurfaceContainerHighest());
    out.on_surface = get(MaterialDynamicColors::OnSurface());
    out.on_surface_variant = get(MaterialDynamicColors::OnSurfaceVariant());

    out.primary = get(MaterialDynamicColors::Primary());
    out.on_primary = get(MaterialDynamicColors::OnPrimary());
    out.primary_container = get(MaterialDynamicColors::PrimaryContainer());
    out.on_primary_container = get(MaterialDynamicColors::OnPrimaryContainer());

    out.secondary = get(MaterialDynamicColors::Secondary());
    out.on_secondary = get(MaterialDynamicColors::OnSecondary());
    out.secondary_container = get(MaterialDynamicColors::SecondaryContainer());
    out.on_secondary_container = get(MaterialDynamicColors::OnSecondaryContainer());

    out.tertiary = get(MaterialDynamicColors::Tertiary());
    out.on_tertiary = get(MaterialDynamicColors::OnTertiary());
    out.tertiary_container = get(MaterialDynamicColors::TertiaryContainer());
    out.on_tertiary_container = get(MaterialDynamicColors::OnTertiaryContainer());

    out.outline = get(MaterialDynamicColors::Outline());
    out.outline_variant = get(MaterialDynamicColors::OutlineVariant());
    out.error = get(MaterialDynamicColors::Error());
    out.on_error = get(MaterialDynamicColors::OnError());
    out.error_container = get(MaterialDynamicColors::ErrorContainer());
    out.on_error_container = get(MaterialDynamicColors::OnErrorContainer());
    out.inverse_surface = get(MaterialDynamicColors::InverseSurface());
    out.inverse_on_surface = get(MaterialDynamicColors::InverseOnSurface());

    return out;
}

} // namespace

ColorScheme GenerateColorScheme(
    uint32_t seed_argb,
    bool is_dark,
    SchemeVariant variant,
    double contrast_level) {
    Hct source_hct(static_cast<Argb>(seed_argb));

    std::unique_ptr<DynamicScheme> ds;
    switch (variant) {
        case SchemeVariant::Expressive:
            ds = std::make_unique<SchemeExpressive>(source_hct, is_dark, contrast_level);
            break;
        case SchemeVariant::TonalSpot:
            ds = std::make_unique<SchemeTonalSpot>(source_hct, is_dark, contrast_level);
            break;
        case SchemeVariant::Vibrant:
            ds = std::make_unique<SchemeVibrant>(source_hct, is_dark, contrast_level);
            break;
        case SchemeVariant::Neutral:
            ds = std::make_unique<SchemeNeutral>(source_hct, is_dark, contrast_level);
            break;
        case SchemeVariant::Content:
            ds = std::make_unique<SchemeContent>(source_hct, is_dark, contrast_level);
            break;
        case SchemeVariant::Fidelity:
            ds = std::make_unique<SchemeFidelity>(source_hct, is_dark, contrast_level);
            break;
        case SchemeVariant::FruitSalad:
            ds = std::make_unique<SchemeFruitSalad>(source_hct, is_dark, contrast_level);
            break;
        case SchemeVariant::Monochrome:
            ds = std::make_unique<SchemeMonochrome>(source_hct, is_dark, contrast_level);
            break;
        case SchemeVariant::Rainbow:
            ds = std::make_unique<SchemeRainbow>(source_hct, is_dark, contrast_level);
            break;
    }
    if (!ds) ds = std::make_unique<SchemeTonalSpot>(source_hct, is_dark, contrast_level);

    return ExtractFromDynamicScheme(*ds, seed_argb, is_dark);
}

} // namespace loom::m3e
