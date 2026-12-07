#include "loom/m3e/motion/spring.h"

#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    using namespace loom::m3e;

    // 1. Spatial spring converges to target
    SpringValue spatial(0.0f, springs::kDefaultSpatial);
    spatial.SetTarget(100.0f);
    float max_val = 0.0f;
    for (int i = 0; i < 600; ++i) {
        spatial.Step(1.0f / 120.0f);
        if (spatial.value > max_val) max_val = spatial.value;
    }
    assert(spatial.IsSettled());
    assert(std::fabs(spatial.value - 100.0f) < 0.01f);
    // Expressive spatial spring (damping_ratio = 0.9 < 1.0) should slightly overshoot.
    assert(max_val > 100.0f);

    // 2. Critically damped effects spring does not overshoot
    SpringValue effects(0.0f, springs::kDefaultEffects);
    effects.SetTarget(1.0f);
    float max_eff = 0.0f;
    for (int i = 0; i < 600; ++i) {
        effects.Step(1.0f / 120.0f);
        if (effects.value > max_eff) max_eff = effects.value;
    }
    assert(effects.IsSettled());
    assert(max_eff <= 1.001f);

    // 3. Interruptibility preserves velocity
    SpringValue interrupt(0.0f, springs::kFastSpatial);
    interrupt.SetTarget(100.0f);
    for (int i = 0; i < 10; ++i) {
        interrupt.Step(1.0f / 120.0f);
    }
    const float v_before = interrupt.velocity;
    assert(v_before > 0.0f);
    interrupt.SetTarget(20.0f);
    assert(interrupt.velocity == v_before);

    std::cout << "loom_spring_test passed\n";
    return 0;
}
