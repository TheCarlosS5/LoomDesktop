#pragma once

#include <algorithm>

namespace loom::m3e::shapes {

inline constexpr float kNone = 0.0f;
inline constexpr float kExtraSmall = 4.0f;
inline constexpr float kSmall = 8.0f;
inline constexpr float kMedium = 12.0f;
inline constexpr float kLarge = 16.0f;
inline constexpr float kExtraLarge = 28.0f;
inline constexpr float kFull = 9999.0f;

[[nodiscard]] inline constexpr float ClampRadius(float radius, float width, float height) noexcept {
    const float max_r = 0.5f * std::min(width, height);
    return std::clamp(radius, 0.0f, std::max(0.0f, max_r));
}

} // namespace loom::m3e::shapes
