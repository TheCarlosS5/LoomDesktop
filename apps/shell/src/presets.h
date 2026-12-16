#pragma once
// Whole-desktop looks: one choice sets the bar, dock, surfaces and window effects together.
// Used by the welcome wizard and by Settings › Style.

#include "settings.h"

namespace loom::shell {

enum class LookPreset {
    M3E,           // Material 3 Expressive, like end-4's illogical-impulse: solid bar on top, dock below
    MacOs,         // macOS / iOS glass: translucent bar and dock, zoom, Apple springs
    WindowsGlass,  // Windows, improved: dock on top, the bar with the music at the bottom, glass
    Minimal,       // only a floating bar: no dock, no extra buttons
};

constexpr int kLookPresetCount = 4;

/// Sets every option the look is made of; everything else (colors, panels, data) is kept.
void ApplyLookPreset(LoomSettings& s, LookPreset preset);

/// The preset the settings currently match best (for highlighting the right choice).
[[nodiscard]] LookPreset DetectLookPreset(const LoomSettings& s);

} // namespace loom::shell
