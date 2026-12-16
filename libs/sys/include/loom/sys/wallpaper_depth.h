#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

/// Depth effect for the desktop clock (HyperOS-style): the clock sits in the wallpaper's scene, in
/// front of the sky and behind the mountains, trees or people. Everything runs on this PC: a small
/// depth model (Depth Anything V2 Small, Apache-2.0) through Windows ML, or, without it, a sky
/// segmentation that needs no model.
namespace loom::sys::depth {

/// How Windows lays the wallpaper on the monitor (Control Panel\Desktop WallpaperStyle/TileWallpaper).
enum class Fit { Fill, Fit, Stretch, Center, Tile, Span };

/// The wallpaper as Windows shows it on the primary monitor, and how far each part of it is.
struct Scene {
    int width = 0, height = 0;   // primary monitor, physical pixels
    std::vector<uint8_t> bgra;   // opaque BGRA, width * height * 4
    int depth_w = 0, depth_h = 0;
    std::vector<float> depth;    // 0 = farthest (sky) .. 1 = nearest, depth_w * depth_h
    float sky_level = 0.5f;      // depth separating background from scene (Otsu)
    bool ai = false;             // from the depth model (else sky segmentation)
    std::wstring wallpaper;      // source file
    uint64_t stamp = 0;          // changes with the file, its position or the monitor size

    [[nodiscard]] float DepthAt(float x, float y) const;  // bilinear, screen pixels
};

/// Model file: %LOCALAPPDATA%\LoomDesktop\models\depth-anything-v2-small-int8.onnx
std::wstring ModelPath();
/// The model is on disk with the expected SHA-256 (hashed once per run).
bool ModelReady();
/// Downloads the model (~27 MB, pinned revision) and checks its SHA-256. Blocking.
bool DownloadModel(const std::function<void(uint64_t done, uint64_t total)>& progress, std::atomic<bool>* cancel,
                   std::wstring* error);

/// Stamp of the current wallpaper (file, size, date, position, monitor): cheap, to notice changes.
uint64_t CurrentStamp();

/// Scene of the current desktop wallpaper. Depth is cached on disk per stamp. Blocking (a few seconds
/// the first time with the model); call it on a worker thread with COM initialized (MTA).
std::shared_ptr<const Scene> BuildScene(std::atomic<bool>* cancel = nullptr);
/// Same for any image laid out like a wallpaper (tests and previews). `use_model` = false forces the
/// sky segmentation.
std::shared_ptr<const Scene> BuildSceneFor(const std::wstring& image, Fit fit, int width, int height, bool use_model,
                                           std::atomic<bool>* cancel = nullptr);

/// What goes over the clock: premultiplied BGRA of `area` (monitor pixels) holding only the parts of
/// the wallpaper in front of it. `cover` (0..1) is how much of the area the scene may hide at most;
/// the sky never hides anything.
struct Layer {
    RECT area{};
    std::vector<uint8_t> pixels;
    float plane = 1.0f;    // depth of the clock
    float covered = 0.0f;  // share of the area hidden
};
Layer ForegroundLayer(const Scene& scene, RECT area, float cover);

/// Top-left for a clock of `w` x `h` pixels: in the sky, with about `cover` of it behind the scene.
/// Returns false when the wallpaper has no room for that (no sky, or all of it busy).
bool SuggestPlace(const Scene& scene, int w, int h, float cover, POINT* out);

// Building blocks, exposed for tests.
std::vector<float> SkyDepth(const uint8_t* bgra, int w, int h, int out_w, int out_h);
float Otsu(const std::vector<float>& values);
void GuidedFilter(const std::vector<float>& guide, std::vector<float>& p, int w, int h, int radius, float eps);

}  // namespace loom::sys::depth
