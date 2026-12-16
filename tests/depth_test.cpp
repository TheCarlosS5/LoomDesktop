// Depth effect building blocks (no model needed: runs in CI).
#include "loom/sys/wallpaper_depth.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace dp = loom::sys::depth;

static int g_failures = 0;
static void Expect(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", what);
        ++g_failures;
    }
}

/// 320x180 landscape: a sky gradient, a cloud, and a mountain rising from the bottom.
static std::vector<uint8_t> Landscape(int w, int h) {
    std::vector<uint8_t> px(static_cast<size_t>(w) * h * 4, 255);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &px[(static_cast<size_t>(y) * w + x) * 4];
            // sky: deep blue at the top, lighter towards the horizon
            p[0] = static_cast<uint8_t>(230 - y * 40 / h), p[1] = static_cast<uint8_t>(150 + y * 60 / h), p[2] = static_cast<uint8_t>(90 + y * 80 / h);
            const int peak = h / 3 + std::abs(x - w / 2) * 2 / 3;  // a mountain, apex at h/3
            if (y > peak) p[0] = 40, p[1] = 70, p[2] = 110;        // brown rock
            const int cx = x - w / 6, cy = y - h / 6;
            if (cx * cx + 4 * cy * cy < 300) p[0] = p[1] = p[2] = 245;  // white cloud floating in the sky
        }
    }
    return px;
}

int main() {
    // Otsu splits a bimodal set between its two groups.
    std::vector<float> v;
    for (int i = 0; i < 500; ++i) v.push_back(0.1f + (i % 10) * 0.005f);
    for (int i = 0; i < 300; ++i) v.push_back(0.8f + (i % 10) * 0.005f);
    const float t = dp::Otsu(v);
    Expect(t > 0.15f && t < 0.8f, "Otsu threshold between the two groups");

    // Guided filter keeps a flat mask flat.
    std::vector<float> guide(64 * 64), flat(64 * 64, 0.5f);
    for (size_t i = 0; i < guide.size(); ++i) guide[i] = (i % 7) / 7.0f;
    dp::GuidedFilter(guide, flat, 64, 64, 3, 1e-3f);
    bool flat_ok = true;
    for (const float f : flat) flat_ok &= std::fabs(f - 0.5f) < 1e-3f;
    Expect(flat_ok, "guided filter keeps a constant mask");

    // Sky segmentation: sky and cloud far, the mountain near.
    const int w = 320, h = 180;
    const auto img = Landscape(w, h);
    const auto depth = dp::SkyDepth(img.data(), w, h, w, h);
    Expect(depth[static_cast<size_t>(5) * w + 10] < 0.5f, "top-left sky is far");
    Expect(depth[static_cast<size_t>(h / 6) * w + w / 6] < 0.5f, "the floating cloud stays behind");
    Expect(depth[static_cast<size_t>(h - 5) * w + w / 2] > 0.5f, "the mountain base is near");
    Expect(depth[static_cast<size_t>(h / 3 + 12) * w + w / 2] > 0.5f, "just under the peak is near");

    // A scene from it: the layer hides at most `cover` of a box over the peak, and none of the sky.
    dp::Scene scene;
    scene.width = w, scene.height = h, scene.bgra = img;
    scene.depth_w = w, scene.depth_h = h, scene.depth = depth;
    scene.sky_level = dp::Otsu(depth);
    const RECT over_peak{w / 2 - 60, h / 3 - 30, w / 2 + 60, h / 3 + 30};
    const dp::Layer layer = dp::ForegroundLayer(scene, over_peak, 0.3f);
    Expect(layer.pixels.size() == 120u * 60u * 4u, "layer covers the requested area");
    Expect(layer.covered > 0.05f && layer.covered < 0.45f, "about 30 % of the box is behind the mountain");
    const RECT in_sky{10, 2, 60, 30};
    Expect(dp::ForegroundLayer(scene, in_sky, 0.3f).covered < 0.02f, "nothing covers a clock in the open sky");
    Expect(dp::ForegroundLayer(scene, over_peak, 0.0f).covered == 0.0f, "cover 0 hides nothing");

    POINT at{};
    Expect(dp::SuggestPlace(scene, 140, 60, 0.3f, &at), "a place is found");
    Expect(at.y < h / 2, "the suggested place is up in the sky");

    if (g_failures == 0) std::printf("depth_test: all passed\n");
    return g_failures == 0 ? 0 : 1;
}
