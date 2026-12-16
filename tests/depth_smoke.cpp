// Manual check of the depth effect with the real model (needs a GPU/CPU and, for --download, internet).
//   loom_depth_smoke --download
//   loom_depth_smoke <image> <out-dir> [--sky]
// Writes <out-dir>\depth.pgm (depth map) and <out-dir>\layer.ppm (wallpaper with a band where the
// foreground layer of a clock-sized box is shown over a flat color).
#include "loom/sys/wallpaper_depth.h"

#include <windows.h>
#include <objbase.h>

#include <chrono>
#include <cstdio>
#include <string>

namespace dp = loom::sys::depth;

int wmain(int argc, wchar_t** argv) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (argc >= 2 && std::wstring(argv[1]) == L"--download") {
        std::wstring error;
        const bool ok = dp::DownloadModel([](uint64_t d, uint64_t t) {
            static uint64_t last = 0;
            if (d - last > 4 * 1024 * 1024 || d == t) {
                last = d;
                std::printf("  %llu / %llu\n", static_cast<unsigned long long>(d), static_cast<unsigned long long>(t));
            }
        }, nullptr, &error);
        std::printf("download: %s %ls\nready: %d\n", ok ? "ok" : "FAILED", error.c_str(), dp::ModelReady() ? 1 : 0);
        return ok ? 0 : 1;
    }
    if (argc < 3) {
        std::printf("usage: loom_depth_smoke --download | <image> <out-dir> [--sky]\n");
        return 2;
    }
    const bool sky = argc >= 4 && std::wstring(argv[3]) == L"--sky";
    const auto t0 = std::chrono::steady_clock::now();
    const auto scene = dp::BuildSceneFor(argv[1], dp::Fit::Fill, 1920, 1080, !sky);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    if (!scene) {
        std::printf("no scene\n");
        return 1;
    }
    std::printf("scene: ai=%d depth=%dx%d sky_level=%.2f in %lld ms\n", scene->ai ? 1 : 0, scene->depth_w, scene->depth_h,
                scene->sky_level, static_cast<long long>(ms));
    const std::wstring dir = argv[2];
    FILE* f = nullptr;
    if (_wfopen_s(&f, (dir + L"\\depth.pgm").c_str(), L"wb") == 0 && f) {
        std::fprintf(f, "P5\n%d %d\n255\n", scene->depth_w, scene->depth_h);
        for (const float d : scene->depth) std::fputc(static_cast<int>(d * 255.0f), f);
        std::fclose(f);
    }
    POINT at{};
    const int cw = 820, ch = 420;
    const bool placed = dp::SuggestPlace(*scene, cw, ch, 0.3f, &at);
    if (!placed) at = POINT{(1920 - cw) / 2, 120};
    const auto t1 = std::chrono::steady_clock::now();
    const RECT box{at.x, at.y, at.x + cw, at.y + ch};
    const dp::Layer layer = dp::ForegroundLayer(*scene, box, 0.3f);
    const auto ms1 = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t1).count();
    std::printf("place: %s %ld,%ld  layer: plane=%.2f covered=%.2f in %lld ms\n", placed ? "suggested" : "default", at.x, at.y, layer.plane,
                layer.covered, static_cast<long long>(ms1));
    if (_wfopen_s(&f, (dir + L"\\layer.ppm").c_str(), L"wb") == 0 && f) {
        std::fprintf(f, "P6\n%d %d\n255\n", scene->width, scene->height);
        for (int y = 0; y < scene->height; ++y) {
            for (int x = 0; x < scene->width; ++x) {
                const uint8_t* p = &scene->bgra[(static_cast<size_t>(y) * scene->width + x) * 4];
                int r = p[2], g = p[1], b = p[0];
                if (x >= box.left && x < box.right && y >= box.top && y < box.bottom) {
                    // a "clock" slab, then the foreground on top of it
                    r = 255, g = 236, b = 220;
                    const uint8_t* l = &layer.pixels[(static_cast<size_t>(y - box.top) * (box.right - box.left) + (x - box.left)) * 4];
                    const int a = l[3];
                    r = l[2] + r * (255 - a) / 255, g = l[1] + g * (255 - a) / 255, b = l[0] + b * (255 - a) / 255;
                }
                std::fputc(r, f), std::fputc(g, f), std::fputc(b, f);
            }
        }
        std::fclose(f);
    }
    CoUninitialize();
    return 0;
}
