#pragma once

#include <cstdint>
#include <string>

namespace loom::sys {

/// Reads the current desktop wallpaper file path via SystemParametersInfoW.
std::wstring GetCurrentWallpaperPath();

/// Decodes the wallpaper image via WIC (scaled down to <= 128x128), runs Google
/// material-color-utilities QuantizeCelebi + RankedSuggestions, and returns the
/// top ARGB seed color. Returns fallback_argb on error or solid/empty wallpaper.
uint32_t ExtractWallpaperSeedArgb(const std::wstring& path, uint32_t fallback_argb = 0xFF6750A4);

} // namespace loom::sys
