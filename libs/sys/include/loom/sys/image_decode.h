#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace loom::sys {

/// Decoded image: 32-bit premultiplied BGRA (D2D's native format).
struct ImagePixels {
    int width = 0;
    int height = 0;
    int source_width = 0;   // before downscaling
    int source_height = 0;
    std::vector<uint8_t> pbgra;
};

/// Decodes PNG/JPEG/GIF (first frame)/WebP (with the system codec) from memory, downscaled
/// to fit max_w x max_h. Needs COM on the calling thread. Returns null on failure.
std::shared_ptr<ImagePixels> DecodeImage(std::string_view bytes, int max_w, int max_h);

/// An animated image (GIF; a still image is one frame), every frame composed onto the full
/// canvas (offsets, transparency and disposal applied) and scaled to fit max_w x max_h.
struct Animation {
    int width = 0;
    int height = 0;
    std::vector<std::vector<uint8_t>> frames;  // premultiplied BGRA, width*height*4 each
    std::vector<int> delays_ms;
};

/// Decodes a GIF/PNG/WebP file. Needs COM on the calling thread. Null on failure.
std::shared_ptr<Animation> DecodeAnimation(const std::wstring& path, int max_w, int max_h, int max_frames = 240);

} // namespace loom::sys
