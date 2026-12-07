#pragma once

#include <d2d1_3.h>
#include <wrl/client.h>

#include <string_view>

namespace loom::m3e {

/// Builds a Direct2D geometry from SVG path data (the `d` attribute: M L H V C S Q T A Z, absolute
/// and relative), filled with SVG's default non-zero rule. Returns null on malformed data.
Microsoft::WRL::ComPtr<ID2D1PathGeometry> BuildSvgPath(ID2D1Factory* factory, std::string_view data);

} // namespace loom::m3e
