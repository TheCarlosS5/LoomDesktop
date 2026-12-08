#pragma once

#include <d2d1_3.h>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace loom::m3e {

/// Material 3 Expressive spring physics specification.
struct SpringSpec {
    float stiffness = 700.0f;
    float damping_ratio = 0.9f;
};

namespace springs {
inline constexpr SpringSpec kFastSpatial{1400.0f, 0.9f};
inline constexpr SpringSpec kDefaultSpatial{700.0f, 0.9f};
inline constexpr SpringSpec kSlowSpatial{300.0f, 0.9f};

inline constexpr SpringSpec kFastEffects{3800.0f, 1.0f};
inline constexpr SpringSpec kDefaultEffects{1600.0f, 1.0f};
inline constexpr SpringSpec kSlowEffects{800.0f, 1.0f};
} // namespace springs

/// Game mode / reduced motion: springs settle immediately to minimize GPU/CPU overhead.
inline bool& ReducedMotionFlag() noexcept {
    static bool enabled = false;
    return enabled;
}
inline void SetReducedMotion(bool on) noexcept { ReducedMotionFlag() = on; }
inline bool IsReducedMotion() noexcept { return ReducedMotionFlag(); }

/// Interruptible damped harmonic spring solver using 2 ms sub-stepping.
struct SpringValue {
    float value = 0.0f;
    float velocity = 0.0f;
    float target = 0.0f;
    SpringSpec spec = springs::kDefaultSpatial;
    float epsilon = 0.001f;

    constexpr SpringValue() = default;
    constexpr explicit SpringValue(float initial, SpringSpec s = springs::kDefaultSpatial, float eps = 0.001f)
        : value(initial), velocity(0.0f), target(initial), spec(s), epsilon(eps) {}

    /// Sets a new target while preserving current velocity for interruptible M3E motion.
    void SetTarget(float new_target) noexcept {
        target = new_target;
    }

    void Snap(float v) noexcept {
        value = v;
        target = v;
        velocity = 0.0f;
    }

    [[nodiscard]] bool IsSettled() const noexcept {
        return std::fabs(target - value) <= epsilon && std::fabs(velocity) <= epsilon;
    }

    /// Advances the spring by dt seconds. Returns true if still animating.
    bool Step(float dt) noexcept {
        if (IsReducedMotion()) {
            value = target;
            velocity = 0.0f;
            return false;
        }
        if (IsSettled()) {
            value = target;
            velocity = 0.0f;
            return false;
        }

        // Clamp large frame hitches and integrate with fixed 2ms sub-steps for stability.
        float remaining = std::clamp(dt, 0.0f, 0.05f);
        constexpr float kMaxSubStep = 0.002f;
        const float omega = std::sqrt(std::max(1.0f, spec.stiffness));
        const float c = 2.0f * spec.damping_ratio * omega;

        while (remaining > 0.0f) {
            const float h = std::min(remaining, kMaxSubStep);
            const float disp = value - target;
            const float accel = -spec.stiffness * disp - c * velocity;
            velocity += accel * h;
            value += velocity * h;
            remaining -= h;
        }

        if (IsSettled()) {
            value = target;
            velocity = 0.0f;
            return false;
        }
        return true;
    }
};

struct ColorRgba {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;

    constexpr ColorRgba() = default;
    constexpr ColorRgba(float r_, float g_, float b_, float a_ = 1.0f)
        : r(r_), g(g_), b(b_), a(a_) {}

    static constexpr ColorRgba FromArgb(uint32_t argb) noexcept {
        return ColorRgba{
            static_cast<float>((argb >> 16) & 0xFF) / 255.0f,
            static_cast<float>((argb >> 8) & 0xFF) / 255.0f,
            static_cast<float>(argb & 0xFF) / 255.0f,
            static_cast<float>((argb >> 24) & 0xFF) / 255.0f,
        };
    }

    [[nodiscard]] constexpr ColorRgba WithAlpha(float new_alpha) const noexcept {
        return ColorRgba{r, g, b, new_alpha};
    }

    [[nodiscard]] D2D1_COLOR_F ToD2D() const noexcept {
        return D2D1::ColorF(r, g, b, a);
    }

    /// ii's ColorUtils.mix: `amount` of *this plus (1 - amount) of `other`.
    [[nodiscard]] constexpr ColorRgba Mix(const ColorRgba& other, float amount) const noexcept {
        return Lerp(other, *this, amount);
    }

    /// ii's ColorUtils.transparentize: removes `amount` (0..1) of the alpha.
    [[nodiscard]] constexpr ColorRgba Transparentize(float amount) const noexcept {
        return ColorRgba{r, g, b, a * (1.0f - std::clamp(amount, 0.0f, 1.0f))};
    }

    static constexpr ColorRgba Lerp(const ColorRgba& x, const ColorRgba& y, float t) noexcept {
        const float u = std::clamp(t, 0.0f, 1.0f);
        return ColorRgba{
            x.r + (y.r - x.r) * u,
            x.g + (y.g - x.g) * u,
            x.b + (y.b - x.b) * u,
            x.a + (y.a - x.a) * u,
        };
    }
};

} // namespace loom::m3e
