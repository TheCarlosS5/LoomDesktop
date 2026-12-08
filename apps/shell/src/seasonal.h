#pragma once
// Seasonal decorations drawn over Loom's own icons (Settings → Extras → Theme).

#include "loom/m3e/render/painter.h"

namespace loom::shell {

/// A Santa hat sitting on something: `cx` is the hat's middle, `base_y` the bottom of its fur
/// brim, `width` the brim's width (DIPs). Tilted a little to the right, with a floppy tip.
void DrawSantaHat(m3e::Painter& p, float cx, float base_y, float width, float tilt_deg = 14.0f);

} // namespace loom::shell
