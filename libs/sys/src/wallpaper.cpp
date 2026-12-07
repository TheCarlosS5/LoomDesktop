#include "loom/sys/wallpaper.h"
#include "loom/core/log.h"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <vector>

#include "cpp/quantize/celebi.h"
#include "cpp/score/score.h"

using Microsoft::WRL::ComPtr;

namespace loom::sys {

std::wstring GetCurrentWallpaperPath() {
    wchar_t path[MAX_PATH]{};
    if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0)) {
        return std::wstring(path);
    }
    return {};
}

uint32_t ExtractWallpaperSeedArgb(const std::wstring& path, uint32_t fallback_argb) {
    if (path.empty()) {
        return fallback_argb;
    }

    ComPtr<IWICImagingFactory> factory;
    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (FAILED(hr) || !factory) {
        loom::core::LogWarn(L"WIC factory creation failed; using fallback seed color");
        return fallback_argb;
    }

    ComPtr<IWICBitmapDecoder> decoder;
    hr = factory->CreateDecoderFromFilename(
        path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder);
    if (FAILED(hr) || !decoder) {
        return fallback_argb;
    }

    ComPtr<IWICBitmapFrameDecode> frame;
    hr = decoder->GetFrame(0, &frame);
    if (FAILED(hr) || !frame) {
        return fallback_argb;
    }

    UINT src_w = 0, src_h = 0;
    if (FAILED(frame->GetSize(&src_w, &src_h)) || src_w == 0 || src_h == 0) {
        return fallback_argb;
    }

    // Scale down to <= 128x128 for sub-millisecond quantization.
    constexpr UINT kMaxDim = 128;
    UINT dst_w = src_w;
    UINT dst_h = src_h;
    if (src_w > kMaxDim || src_h > kMaxDim) {
        if (src_w >= src_h) {
            dst_w = kMaxDim;
            dst_h = std::max<UINT>(1, (src_h * kMaxDim) / src_w);
        } else {
            dst_h = kMaxDim;
            dst_w = std::max<UINT>(1, (src_w * kMaxDim) / src_h);
        }
    }

    ComPtr<IWICBitmapScaler> scaler;
    hr = factory->CreateBitmapScaler(&scaler);
    if (FAILED(hr) || !scaler) {
        return fallback_argb;
    }
    hr = scaler->Initialize(frame.Get(), dst_w, dst_h, WICBitmapInterpolationModeFant);
    if (FAILED(hr)) {
        return fallback_argb;
    }

    ComPtr<IWICFormatConverter> converter;
    hr = factory->CreateFormatConverter(&converter);
    if (FAILED(hr) || !converter) {
        return fallback_argb;
    }
    hr = converter->Initialize(
        scaler.Get(),
        GUID_WICPixelFormat32bppBGRA,
        WICBitmapDitherTypeNone,
        nullptr,
        0.0,
        WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) {
        return fallback_argb;
    }

    const UINT stride = dst_w * 4;
    std::vector<uint8_t> buffer(static_cast<size_t>(stride) * dst_h);
    hr = converter->CopyPixels(nullptr, stride, static_cast<UINT>(buffer.size()), buffer.data());
    if (FAILED(hr)) {
        return fallback_argb;
    }

    std::vector<material_color_utilities::Argb> pixels;
    pixels.reserve(static_cast<size_t>(dst_w) * dst_h);
    for (size_t i = 0; i + 3 < buffer.size(); i += 4) {
        const uint8_t b = buffer[i + 0];
        const uint8_t g = buffer[i + 1];
        const uint8_t r = buffer[i + 2];
        const uint8_t a = buffer[i + 3];
        if (a < 200) {
            continue;
        }
        const uint32_t argb = (0xFFu << 24) | (static_cast<uint32_t>(r) << 16) |
                              (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
        pixels.push_back(argb);
    }

    if (pixels.empty()) {
        return fallback_argb;
    }

    auto quant = material_color_utilities::QuantizeCelebi(pixels, 128);
    if (quant.color_to_count.empty()) {
        return fallback_argb;
    }

    material_color_utilities::ScoreOptions opts;
    opts.desired = 4;
    opts.fallback_color_argb = static_cast<int>(fallback_argb);
    opts.filter = true;

    auto ranked = material_color_utilities::RankedSuggestions(quant.color_to_count, opts);
    return ranked.empty() ? fallback_argb : static_cast<uint32_t>(ranked.front());
}

} // namespace loom::sys
