#include "loom/sys/image_decode.h"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>

namespace loom::sys {

using Microsoft::WRL::ComPtr;

std::shared_ptr<ImagePixels> DecodeImage(std::string_view bytes, int max_w, int max_h) {
    if (bytes.empty() || bytes.size() > 0x7FFFFFFF) return nullptr;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(wic->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data())),
                                            static_cast<DWORD>(bytes.size()))) ||
        FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame))) {
        return nullptr;
    }
    UINT sw = 0, sh = 0;
    frame->GetSize(&sw, &sh);
    if (!sw || !sh) return nullptr;

    const double scale = std::min({1.0, static_cast<double>(max_w) / sw, static_cast<double>(max_h) / sh});
    const UINT w = std::max(1u, static_cast<UINT>(std::lround(sw * scale)));
    const UINT h = std::max(1u, static_cast<UINT>(std::lround(sh * scale)));

    ComPtr<IWICBitmapSource> source = frame;
    ComPtr<IWICBitmapScaler> scaler;
    if (w != sw || h != sh) {
        if (FAILED(wic->CreateBitmapScaler(&scaler)) ||
            FAILED(scaler->Initialize(frame.Get(), w, h, WICBitmapInterpolationModeHighQualityCubic))) {
            return nullptr;
        }
        source = scaler;
    }
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(wic->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(source.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom))) {
        return nullptr;
    }
    auto out = std::make_shared<ImagePixels>();
    out->width = static_cast<int>(w);
    out->height = static_cast<int>(h);
    out->source_width = static_cast<int>(sw);
    out->source_height = static_cast<int>(sh);
    out->pbgra.resize(static_cast<size_t>(w) * h * 4);
    if (FAILED(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(out->pbgra.size()), out->pbgra.data()))) {
        return nullptr;
    }
    return out;
}

} // namespace loom::sys
