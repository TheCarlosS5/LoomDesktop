#pragma once

#include "loom/m3e/render/painter.h"

#include <string>
#include <string_view>
#include <vector>

namespace loom::shell {

/// A look for the dock's start button: a Material Symbols glyph or a brand logo (SVG path).
struct StartIcon {
    const char* id;          // saved in settings.json ("dockIcon")
    const wchar_t* name_en;
    const wchar_t* name_es;
    const wchar_t* symbol;   // Material Symbols ligature, or null
    const char* svg;         // 24x24 path data, or null
};

/// Every choice, in the order the settings show them. The first is the default ("apps", ii's).
const std::vector<StartIcon>& StartIcons();
const StartIcon& FindStartIcon(std::string_view id);
/// Draws `id`'s icon centered on (cx, cy), about `size` DIPs tall (logos match the glyphs' size).
void DrawStartIcon(m3e::Painter& p, std::string_view id, float cx, float cy, float size, const m3e::ColorRgba& c);

} // namespace loom::shell
