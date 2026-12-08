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

namespace {

UINT MetaUInt(IWICMetadataQueryReader* q, const wchar_t* name, UINT fallback) {
    if (!q) return fallback;
    PROPVARIANT v;
    PropVariantInit(&v);
    UINT out = fallback;
    if (SUCCEEDED(q->GetMetadataByName(name, &v))) {
        if (v.vt == VT_UI2) out = v.uiVal;
        else if (v.vt == VT_UI1) out = v.bVal;
        else if (v.vt == VT_UI4) out = v.ulVal;
    }
    PropVariantClear(&v);
    return out;
}

} // namespace

std::shared_ptr<Animation> DecodeAnimation(const std::wstring& path, int max_w, int max_h, int max_frames) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder))) {
        return nullptr;
    }
    UINT count = 0;
    decoder->GetFrameCount(&count);
    if (!count) return nullptr;
    count = std::min<UINT>(count, static_cast<UINT>(std::max(1, max_frames)));

    // The canvas: GIF's logical screen, else the first frame's size.
    ComPtr<IWICMetadataQueryReader> global;
    decoder->GetMetadataQueryReader(&global);
    UINT cw = MetaUInt(global.Get(), L"/logscrdesc/Width", 0), ch = MetaUInt(global.Get(), L"/logscrdesc/Height", 0);
    if (!cw || !ch) {
        ComPtr<IWICBitmapFrameDecode> first;
        if (FAILED(decoder->GetFrame(0, &first))) return nullptr;
        first->GetSize(&cw, &ch);
    }
    if (!cw || !ch || cw > 4096 || ch > 4096) return nullptr;

    const double scale = std::min({1.0, static_cast<double>(max_w) / cw, static_cast<double>(max_h) / ch});
    const UINT ow = std::max(1u, static_cast<UINT>(std::lround(cw * scale)));
    const UINT oh = std::max(1u, static_cast<UINT>(std::lround(ch * scale)));

    auto out = std::make_shared<Animation>();
    out->width = static_cast<int>(ow);
    out->height = static_cast<int>(oh);
    std::vector<uint8_t> canvas(static_cast<size_t>(cw) * ch * 4, 0), previous;
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> conv;
        if (FAILED(decoder->GetFrame(i, &frame)) || FAILED(wic->CreateFormatConverter(&conv)) ||
            FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                    WICBitmapPaletteTypeCustom))) {
            break;
        }
        UINT fw = 0, fh = 0;
        frame->GetSize(&fw, &fh);
        ComPtr<IWICMetadataQueryReader> meta;
        frame->GetMetadataQueryReader(&meta);
        const UINT left = MetaUInt(meta.Get(), L"/imgdesc/Left", 0), top = MetaUInt(meta.Get(), L"/imgdesc/Top", 0);
        UINT delay = MetaUInt(meta.Get(), L"/grctlext/Delay", 10) * 10;  // hundredths of a second
        if (delay < 20) delay = 100;                                     // browsers treat 0-10 ms as 100 ms
        const UINT disposal = MetaUInt(meta.Get(), L"/grctlext/Disposal", 0);
        std::vector<uint8_t> pixels(static_cast<size_t>(fw) * fh * 4);
        if (FAILED(conv->CopyPixels(nullptr, fw * 4, static_cast<UINT>(pixels.size()), pixels.data()))) break;

        if (disposal == 3) previous = canvas;
        // Source-over onto the canvas (premultiplied).
        for (UINT y = 0; y < fh && top + y < ch; ++y) {
            for (UINT x = 0; x < fw && left + x < cw; ++x) {
                const uint8_t* s = &pixels[(static_cast<size_t>(y) * fw + x) * 4];
                uint8_t* d = &canvas[(static_cast<size_t>(top + y) * cw + left + x) * 4];
                const unsigned inv = 255u - s[3];
                for (int c = 0; c < 4; ++c) d[c] = static_cast<uint8_t>(s[c] + (d[c] * inv + 127u) / 255u);
            }
        }
        // This frame as shown (scaled when the canvas is too big).
        std::vector<uint8_t> shown(static_cast<size_t>(ow) * oh * 4);
        if (ow == cw && oh == ch) {
            shown = canvas;
        } else {
            ComPtr<IWICBitmap> bmp;
            ComPtr<IWICBitmapScaler> scaler;
            if (FAILED(wic->CreateBitmapFromMemory(cw, ch, GUID_WICPixelFormat32bppPBGRA, cw * 4, static_cast<UINT>(canvas.size()),
                                                   canvas.data(), &bmp)) ||
                FAILED(wic->CreateBitmapScaler(&scaler)) ||
                FAILED(scaler->Initialize(bmp.Get(), ow, oh, WICBitmapInterpolationModeHighQualityCubic)) ||
                FAILED(scaler->CopyPixels(nullptr, ow * 4, static_cast<UINT>(shown.size()), shown.data()))) {
                break;
            }
        }
        out->frames.push_back(std::move(shown));
        out->delays_ms.push_back(static_cast<int>(delay));
        // Disposal for the next frame: 2 clears this frame's area, 3 restores what was under it.
        if (disposal == 2) {
            for (UINT y = 0; y < fh && top + y < ch; ++y) {
                std::fill_n(&canvas[(static_cast<size_t>(top + y) * cw + left) * 4], std::min(fw, cw - left) * 4, uint8_t{0});
            }
        } else if (disposal == 3 && !previous.empty()) {
            canvas = previous;
        }
    }
    if (out->frames.empty()) return nullptr;
    return out;
}

} // namespace loom::sys
