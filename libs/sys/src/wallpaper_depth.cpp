#include "loom/sys/wallpaper_depth.h"

#include "loom/core/log.h"
#include "loom/sys/http.h"
#include "loom/sys/secrets.h"
#include "loom/sys/updater.h"
#include "loom/sys/wallpaper.h"

#include <wincodec.h>
#include <wrl/client.h>

#include <winrt/Windows.AI.MachineLearning.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace loom::sys::depth {
namespace {

using Microsoft::WRL::ComPtr;

// Depth Anything V2 Small (Apache-2.0), int8 ONNX export by onnx-community, pinned to one revision so
// the bytes (and the hash below) never change.
constexpr wchar_t kModelUrl[] =
    L"https://huggingface.co/onnx-community/depth-anything-v2-small/resolve/4472b7362082ad9968fee890ca0f1e5aca36b93d/onnx/model_int8.onnx";
constexpr char kModelSha256[] = "01aa7a23de3f4a0ee1a2bb9997e6918104c85a9f95dea46d27b9b3fb0c6b9001";
constexpr uint64_t kModelSize = 27258801;
constexpr int kModelWidth = 518;  // multiple of the model's 14 px patches
constexpr uint32_t kCacheMagic = 0x4C4D4450;  // "LMDP"
constexpr uint32_t kCacheVersion = 1;

// ---------------------------------------------------------------------------------------------
// Small image helpers

float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
float SmoothStep(float a, float b, float x) {
    const float t = Clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

/// Bilinear resize of opaque BGRA into float RGB planes (0..1).
void ResizeToPlanes(const uint8_t* bgra, int w, int h, int ow, int oh, std::vector<float>& rgb) {
    rgb.assign(static_cast<size_t>(ow) * oh * 3, 0.0f);
    const float sx = static_cast<float>(w) / ow, sy = static_cast<float>(h) / oh;
    for (int y = 0; y < oh; ++y) {
        const float fy = std::max(0.0f, (y + 0.5f) * sy - 0.5f);
        const int y0 = std::min(h - 1, static_cast<int>(fy)), y1 = std::min(h - 1, y0 + 1);
        const float ty = fy - y0;
        for (int x = 0; x < ow; ++x) {
            const float fx = std::max(0.0f, (x + 0.5f) * sx - 0.5f);
            const int x0 = std::min(w - 1, static_cast<int>(fx)), x1 = std::min(w - 1, x0 + 1);
            const float tx = fx - x0;
            for (int c = 0; c < 3; ++c) {
                const int ch = 2 - c;  // BGRA -> RGB
                const float a = bgra[(static_cast<size_t>(y0) * w + x0) * 4 + ch], b = bgra[(static_cast<size_t>(y0) * w + x1) * 4 + ch];
                const float d = bgra[(static_cast<size_t>(y1) * w + x0) * 4 + ch], e = bgra[(static_cast<size_t>(y1) * w + x1) * 4 + ch];
                const float top = a + (b - a) * tx, bottom = d + (e - d) * tx;
                rgb[(static_cast<size_t>(c) * oh + y) * ow + x] = (top + (bottom - top) * ty) / 255.0f;
            }
        }
    }
}

/// Mean over a (2r+1)^2 window with clamped edges, through a summed-area table.
void BoxMean(const std::vector<float>& in, std::vector<float>& out, int w, int h, int r) {
    std::vector<double> sat(static_cast<size_t>(w + 1) * (h + 1), 0.0);
    for (int y = 0; y < h; ++y) {
        double row = 0.0;
        for (int x = 0; x < w; ++x) {
            row += in[static_cast<size_t>(y) * w + x];
            sat[static_cast<size_t>(y + 1) * (w + 1) + x + 1] = sat[static_cast<size_t>(y) * (w + 1) + x + 1] + row;
        }
    }
    out.resize(in.size());
    for (int y = 0; y < h; ++y) {
        const int y0 = std::max(0, y - r), y1 = std::min(h, y + r + 1);
        for (int x = 0; x < w; ++x) {
            const int x0 = std::max(0, x - r), x1 = std::min(w, x + r + 1);
            const double s = sat[static_cast<size_t>(y1) * (w + 1) + x1] - sat[static_cast<size_t>(y0) * (w + 1) + x1] -
                             sat[static_cast<size_t>(y1) * (w + 1) + x0] + sat[static_cast<size_t>(y0) * (w + 1) + x0];
            out[static_cast<size_t>(y) * w + x] = static_cast<float>(s / ((x1 - x0) * (y1 - y0)));
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Wallpaper as displayed

Fit ReadFit() {
    wchar_t style[16]{}, tile[16]{};
    DWORD size = sizeof(style);
    RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"WallpaperStyle", RRF_RT_REG_SZ, nullptr, style, &size);
    size = sizeof(tile);
    RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"TileWallpaper", RRF_RT_REG_SZ, nullptr, tile, &size);
    const int s = _wtoi(style);
    if (s == 0) return _wtoi(tile) == 1 ? Fit::Tile : Fit::Center;
    if (s == 2) return Fit::Stretch;
    if (s == 6) return Fit::Fit;
    if (s == 22) return Fit::Span;
    return Fit::Fill;
}

uint32_t ReadBackground() {
    wchar_t text[32]{};
    DWORD size = sizeof(text);
    int r = 0, g = 0, b = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Colors", L"Background", RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS) {
        swscanf_s(text, L"%d %d %d", &r, &g, &b);
    }
    return 0xFF000000u | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
}

SIZE PrimarySize() {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    return SIZE{mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top};
}

/// Decodes `path` and lays it on a w x h canvas the way Windows does for `fit`.
bool RenderWallpaper(const std::wstring& path, Fit fit, int w, int h, std::vector<uint8_t>& out) {
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder))) return false;
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame))) return false;
    ComPtr<IWICFormatConverter> conv;
    if (FAILED(wic->CreateFormatConverter(&conv)) ||
        FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        return false;
    }
    UINT iw = 0, ih = 0;
    conv->GetSize(&iw, &ih);
    if (iw == 0 || ih == 0) return false;

    out.assign(static_cast<size_t>(w) * h * 4, 0);
    const uint32_t bg = ReadBackground();
    for (size_t i = 0; i < out.size(); i += 4) std::memcpy(&out[i], &bg, 4);

    // Size of the image on screen and its top-left (may be negative: cropped).
    double sw = iw, sh = ih;
    if (fit == Fit::Fill || fit == Fit::Span) {
        const double s = std::max(static_cast<double>(w) / iw, static_cast<double>(h) / ih);
        sw = iw * s, sh = ih * s;
    } else if (fit == Fit::Fit) {
        const double s = std::min(static_cast<double>(w) / iw, static_cast<double>(h) / ih);
        sw = iw * s, sh = ih * s;
    } else if (fit == Fit::Stretch) {
        sw = w, sh = h;
    }
    const UINT dw = std::max<UINT>(1, static_cast<UINT>(std::lround(sw))), dh = std::max<UINT>(1, static_cast<UINT>(std::lround(sh)));
    ComPtr<IWICBitmapSource> src = conv;
    if (dw != iw || dh != ih) {
        ComPtr<IWICBitmapScaler> scaler;
        if (FAILED(wic->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(conv.Get(), dw, dh, WICBitmapInterpolationModeHighQualityCubic))) {
            return false;
        }
        src = scaler;
    }
    std::vector<uint8_t> img(static_cast<size_t>(dw) * dh * 4);
    if (FAILED(src->CopyPixels(nullptr, dw * 4, static_cast<UINT>(img.size()), img.data()))) return false;

    const auto blit = [&](int ox, int oy) {
        for (int y = std::max(0, oy); y < std::min<int>(h, oy + static_cast<int>(dh)); ++y) {
            const int x0 = std::max(0, ox), x1 = std::min<int>(w, ox + static_cast<int>(dw));
            if (x1 <= x0) continue;
            uint8_t* dst = &out[(static_cast<size_t>(y) * w + x0) * 4];
            const uint8_t* s = &img[(static_cast<size_t>(y - oy) * dw + (x0 - ox)) * 4];
            for (int x = x0; x < x1; ++x, dst += 4, s += 4) {
                const int a = s[3];  // transparent PNGs sit on the background color
                for (int c = 0; c < 3; ++c) dst[c] = static_cast<uint8_t>((s[c] * a + dst[c] * (255 - a)) / 255);
                dst[3] = 255;
            }
        }
    };
    if (fit == Fit::Tile) {
        for (int y = 0; y < h; y += static_cast<int>(dh)) {
            for (int x = 0; x < w; x += static_cast<int>(dw)) blit(x, y);
        }
    } else {
        blit((w - static_cast<int>(dw)) / 2, (h - static_cast<int>(dh)) / 2);
    }
    return true;
}

uint64_t Fnv(uint64_t h, const void* data, size_t n) {
    const auto* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
    return h;
}

uint64_t StampFor(const std::wstring& path, Fit fit, int w, int h) {
    uint64_t s = 1469598103934665603ull;
    s = Fnv(s, path.data(), path.size() * sizeof(wchar_t));
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) {
        s = Fnv(s, &fa.ftLastWriteTime, sizeof(fa.ftLastWriteTime));
        s = Fnv(s, &fa.nFileSizeLow, sizeof(fa.nFileSizeLow));
    }
    const int extra[3] = {static_cast<int>(fit), w, h};
    return Fnv(s, extra, sizeof(extra));
}

// ---------------------------------------------------------------------------------------------
// Depth

/// Runs the model on the displayed wallpaper. Output: relative inverse depth, normalized 0..1.
bool RunModel(const Scene& scene, std::vector<float>& out, int& ow, int& oh, std::atomic<bool>* cancel) {
    using namespace winrt::Windows::AI::MachineLearning;
    const int mw = kModelWidth;
    const int mh = std::max(14 * 8, static_cast<int>(std::lround(static_cast<double>(mw) * scene.height / scene.width / 14.0)) * 14);
    std::vector<float> input;
    ResizeToPlanes(scene.bgra.data(), scene.width, scene.height, mw, mh, input);
    static const float kMean[3] = {0.485f, 0.456f, 0.406f}, kStd[3] = {0.229f, 0.224f, 0.225f};
    const size_t plane = static_cast<size_t>(mw) * mh;
    for (int c = 0; c < 3; ++c) {
        for (size_t i = 0; i < plane; ++i) input[c * plane + i] = (input[c * plane + i] - kMean[c]) / kStd[c];
    }
    if (cancel && cancel->load()) return false;

    const auto attempt = [&](LearningModelDeviceKind kind) -> bool {
        const auto t0 = std::chrono::steady_clock::now();
        LearningModel model = LearningModel::LoadFromFilePath(ModelPath());
        LearningModelSession session(model, LearningModelDevice(kind));
        LearningModelBinding binding(session);
        const winrt::hstring in_name = model.InputFeatures().GetAt(0).Name();
        const winrt::hstring out_name = model.OutputFeatures().GetAt(0).Name();
        const std::vector<int64_t> shape{1, 3, mh, mw};
        binding.Bind(in_name, TensorFloat::CreateFromArray(shape, input));
        const LearningModelEvaluationResult result = session.Evaluate(binding, L"loom-depth");
        const TensorFloat tensor = result.Outputs().Lookup(out_name).as<TensorFloat>();
        const auto dims = tensor.Shape();
        if (dims.Size() < 2) return false;
        oh = static_cast<int>(dims.GetAt(dims.Size() - 2));
        ow = static_cast<int>(dims.GetAt(dims.Size() - 1));
        const auto view = tensor.GetAsVectorView();
        if (ow <= 0 || oh <= 0 || view.Size() != static_cast<uint32_t>(ow * oh)) return false;
        out.resize(view.Size());
        view.GetMany(0, out);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        loom::core::LogInfo(L"Depth model ran in " + std::to_wstring(ms) + L" ms (" +
                            (kind == LearningModelDeviceKind::Cpu ? L"CPU" : L"GPU") + L", " + std::to_wstring(ow) + L"x" +
                            std::to_wstring(oh) + L")");
        return true;
    };
    for (const LearningModelDeviceKind kind : {LearningModelDeviceKind::DirectXHighPerformance, LearningModelDeviceKind::Cpu}) {
        if (cancel && cancel->load()) return false;
        try {
            if (attempt(kind)) break;
        } catch (const winrt::hresult_error& e) {
            loom::core::LogWarn(L"Depth model failed on " + std::wstring(kind == LearningModelDeviceKind::Cpu ? L"CPU" : L"GPU") + L": " +
                                std::wstring(e.message()));
            out.clear();
        } catch (...) {
            out.clear();
        }
    }
    if (out.empty()) return false;
    // Normalize with 1 % / 99 % percentiles: a few outliers must not flatten the scene.
    std::vector<float> sorted = out;
    std::sort(sorted.begin(), sorted.end());
    const float lo = sorted[sorted.size() / 100], hi = sorted[sorted.size() - 1 - sorted.size() / 100];
    const float span = std::max(1e-6f, hi - lo);
    for (float& v : out) v = Clamp01((v - lo) / span);
    return true;
}

std::wstring CachePath(uint64_t stamp, bool ai) {
    wchar_t name[64]{};
    swprintf_s(name, L"cache\\depth-%016llx-%d.bin", static_cast<unsigned long long>(stamp), ai ? 1 : 0);
    return LoomDataPath(name);
}

bool LoadCache(const std::wstring& path, int& w, int& h, std::vector<float>& depth) {
    std::ifstream f(path, std::ios::binary);
    uint32_t head[4]{};
    if (!f.read(reinterpret_cast<char*>(head), sizeof(head)) || head[0] != kCacheMagic || head[1] != kCacheVersion) return false;
    w = static_cast<int>(head[2]), h = static_cast<int>(head[3]);
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return false;
    std::vector<uint16_t> q(static_cast<size_t>(w) * h);
    if (!f.read(reinterpret_cast<char*>(q.data()), static_cast<std::streamsize>(q.size() * 2))) return false;
    depth.resize(q.size());
    for (size_t i = 0; i < q.size(); ++i) depth[i] = q[i] / 65535.0f;
    return true;
}

void SaveCache(const std::wstring& path, int w, int h, const std::vector<float>& depth) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    const uint32_t head[4] = {kCacheMagic, kCacheVersion, static_cast<uint32_t>(w), static_cast<uint32_t>(h)};
    f.write(reinterpret_cast<const char*>(head), sizeof(head));
    std::vector<uint16_t> q(depth.size());
    for (size_t i = 0; i < q.size(); ++i) q[i] = static_cast<uint16_t>(std::lround(Clamp01(depth[i]) * 65535.0f));
    f.write(reinterpret_cast<const char*>(q.data()), static_cast<std::streamsize>(q.size() * 2));
}

void Finish(Scene& s) {
    s.sky_level = Otsu(s.depth);
}

std::mutex g_model_mu;
int g_model_state = -1;  // -1 unknown, 0 missing/bad, 1 ready

}  // namespace

// ---------------------------------------------------------------------------------------------

float Scene::DepthAt(float x, float y) const {
    if (depth.empty() || width <= 0 || height <= 0) return 0.0f;
    const float fx = std::clamp(x * depth_w / width - 0.5f, 0.0f, depth_w - 1.0f);
    const float fy = std::clamp(y * depth_h / height - 0.5f, 0.0f, depth_h - 1.0f);
    const int x0 = static_cast<int>(fx), y0 = static_cast<int>(fy);
    const int x1 = std::min(depth_w - 1, x0 + 1), y1 = std::min(depth_h - 1, y0 + 1);
    const float tx = fx - x0, ty = fy - y0;
    const float a = depth[static_cast<size_t>(y0) * depth_w + x0], b = depth[static_cast<size_t>(y0) * depth_w + x1];
    const float c = depth[static_cast<size_t>(y1) * depth_w + x0], d = depth[static_cast<size_t>(y1) * depth_w + x1];
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}

std::wstring ModelPath() { return LoomDataPath(L"models\\depth-anything-v2-small-int8.onnx"); }

bool ModelReady() {
    std::lock_guard lock(g_model_mu);
    if (g_model_state < 0) {
        g_model_state = 0;
        WIN32_FILE_ATTRIBUTE_DATA fa{};
        if (GetFileAttributesExW(ModelPath().c_str(), GetFileExInfoStandard, &fa) && fa.nFileSizeLow == kModelSize &&
            loom::sys::update::VerifySha256(ModelPath(), kModelSha256)) {
            g_model_state = 1;
        }
    }
    return g_model_state == 1;
}

bool DownloadModel(const std::function<void(uint64_t, uint64_t)>& progress, std::atomic<bool>* cancel, std::wstring* error) {
    const std::wstring final_path = ModelPath();
    const std::wstring part = final_path + L".part";
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(final_path).parent_path(), ec);
    FILE* file = nullptr;
    if (_wfopen_s(&file, part.c_str(), L"wb") != 0 || !file) {
        if (error) *error = L"cannot write " + part;
        return false;
    }
    std::mutex mu;
    std::condition_variable cv;
    bool done = false;
    HttpResult result;
    uint64_t received = 0;
    HttpRequest req;
    req.url = kModelUrl;
    auto call = HttpStart(
        req,
        [&](std::string_view chunk) {
            fwrite(chunk.data(), 1, chunk.size(), file);
            received += chunk.size();
            if (progress) progress(received, kModelSize);
        },
        [&](HttpResult r) {
            std::lock_guard lock(mu);
            result = std::move(r);
            done = true;
            cv.notify_all();
        });
    {
        std::unique_lock lock(mu);
        while (!done) {
            if (cv.wait_for(lock, std::chrono::milliseconds(200), [&] { return done; })) break;
            if (cancel && cancel->load() && call) call->Cancel();
        }
    }
    fclose(file);
    if (result.status != 200 || received != kModelSize || !loom::sys::update::VerifySha256(part, kModelSha256)) {
        DeleteFileW(part.c_str());
        if (error) {
            *error = result.cancelled ? L"cancelled"
                                      : (!result.error.empty() ? result.error : L"HTTP " + std::to_wstring(result.status) + L", " +
                                                                                    std::to_wstring(received) + L" bytes or bad SHA-256");
        }
        return false;
    }
    if (!MoveFileExW(part.c_str(), final_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        if (error) *error = L"cannot move the model into place";
        return false;
    }
    std::lock_guard lock(g_model_mu);
    g_model_state = 1;
    loom::core::LogInfo(L"Depth model downloaded and verified");
    return true;
}

uint64_t CurrentStamp() {
    const SIZE size = PrimarySize();
    return StampFor(GetCurrentWallpaperPath(), ReadFit(), size.cx, size.cy);
}

std::shared_ptr<const Scene> BuildScene(std::atomic<bool>* cancel) {
    const SIZE size = PrimarySize();
    return BuildSceneFor(GetCurrentWallpaperPath(), ReadFit(), size.cx, size.cy, true, cancel);
}

std::shared_ptr<const Scene> BuildSceneFor(const std::wstring& image, Fit fit, int width, int height, bool use_model,
                                           std::atomic<bool>* cancel) {
    if (image.empty() || width <= 0 || height <= 0) return nullptr;
    auto scene = std::make_shared<Scene>();
    scene->width = width, scene->height = height, scene->wallpaper = image;
    scene->stamp = StampFor(image, fit, width, height);
    if (!RenderWallpaper(image, fit, width, height, scene->bgra)) {
        loom::core::LogWarn(L"Depth: cannot read the wallpaper " + image);
        return nullptr;
    }
    if (cancel && cancel->load()) return nullptr;
    const bool model = use_model && ModelReady();
    const std::wstring cache = CachePath(scene->stamp, model);
    if (LoadCache(cache, scene->depth_w, scene->depth_h, scene->depth)) {
        scene->ai = model;
        Finish(*scene);
        return scene;
    }
    if (model && RunModel(*scene, scene->depth, scene->depth_w, scene->depth_h, cancel)) {
        scene->ai = true;
    } else {
        if (cancel && cancel->load()) return nullptr;
        scene->depth_w = 320;
        scene->depth_h = std::max(90, static_cast<int>(std::lround(320.0 * height / width)));
        scene->depth = SkyDepth(scene->bgra.data(), width, height, scene->depth_w, scene->depth_h);
        scene->ai = false;
    }
    SaveCache(CachePath(scene->stamp, scene->ai), scene->depth_w, scene->depth_h, scene->depth);
    Finish(*scene);
    return scene;
}

// ---------------------------------------------------------------------------------------------

std::vector<float> SkyDepth(const uint8_t* bgra, int w, int h, int ow, int oh) {
    std::vector<float> rgb;
    ResizeToPlanes(bgra, w, h, ow, oh, rgb);
    const size_t n = static_cast<size_t>(ow) * oh;
    // CIE Lab: color distances that follow how different two colors look.
    std::vector<float> lab(n * 3);
    for (size_t i = 0; i < n; ++i) {
        float c[3];
        for (int k = 0; k < 3; ++k) {
            const float v = rgb[k * n + i];
            c[k] = v > 0.04045f ? std::pow((v + 0.055f) / 1.055f, 2.4f) : v / 12.92f;
        }
        const float X = (0.4124f * c[0] + 0.3576f * c[1] + 0.1805f * c[2]) / 0.9505f;
        const float Y = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
        const float Z = (0.0193f * c[0] + 0.1192f * c[1] + 0.9505f * c[2]) / 1.089f;
        const auto f = [](float t) { return t > 0.008856f ? std::cbrt(t) : 7.787f * t + 16.0f / 116.0f; };
        lab[i * 3] = 116.0f * f(Y) - 16.0f;
        lab[i * 3 + 1] = 500.0f * (f(X) - f(Y));
        lab[i * 3 + 2] = 200.0f * (f(Y) - f(Z));
    }
    const auto dist = [&](size_t a, size_t b) {
        const float d0 = lab[a * 3] - lab[b * 3], d1 = lab[a * 3 + 1] - lab[b * 3 + 1], d2 = lab[a * 3 + 2] - lab[b * 3 + 2];
        return std::sqrt(d0 * d0 + d1 * d1 + d2 * d2);
    };
    std::vector<float> grad(n, 0.0f);
    for (int y = 1; y < oh - 1; ++y) {
        for (int x = 1; x < ow - 1; ++x) {
            const size_t i = static_cast<size_t>(y) * ow + x;
            const float gx = dist(i - 1, i + 1) * 0.5f, gy = dist(i - ow, i + ow) * 0.5f;
            grad[i] = std::sqrt(gx * gx + gy * gy);
        }
    }
    // Sky: flood from the top edge through smooth, gradual color.
    std::vector<uint8_t> sky(n, 0);
    std::deque<size_t> queue;
    for (int x = 0; x < ow; ++x) {
        if (grad[static_cast<size_t>(ow) + x] < 6.0f) {
            sky[x] = 1;
            queue.push_back(x);
        }
    }
    while (!queue.empty()) {
        const size_t i = queue.front();
        queue.pop_front();
        const int x = static_cast<int>(i % ow), y = static_cast<int>(i / ow);
        const int nx[4] = {x + 1, x - 1, x, x}, ny[4] = {y, y, y + 1, y - 1};
        for (int k = 0; k < 4; ++k) {
            if (nx[k] < 0 || ny[k] < 0 || nx[k] >= ow || ny[k] >= oh) continue;
            const size_t j = static_cast<size_t>(ny[k]) * ow + nx[k];
            if (sky[j] || grad[j] >= 7.5f || dist(i, j) >= 5.0f) continue;
            sky[j] = 1;
            queue.push_back(j);
        }
    }
    // Ground: what is not sky and touches the bottom edge (clouds and moons float, they stay behind).
    std::vector<float> depth(n, 0.0f);
    for (int x = 0; x < ow; ++x) {
        const size_t i = static_cast<size_t>(oh - 1) * ow + x;
        if (!sky[i]) {
            depth[i] = 1.0f;
            queue.push_back(i);
        }
    }
    while (!queue.empty()) {
        const size_t i = queue.front();
        queue.pop_front();
        const int x = static_cast<int>(i % ow), y = static_cast<int>(i / ow);
        const int nx[4] = {x + 1, x - 1, x, x}, ny[4] = {y, y, y + 1, y - 1};
        for (int k = 0; k < 4; ++k) {
            if (nx[k] < 0 || ny[k] < 0 || nx[k] >= ow || ny[k] >= oh) continue;
            const size_t j = static_cast<size_t>(ny[k]) * ow + nx[k];
            if (sky[j] || depth[j] > 0.0f) continue;
            depth[j] = 1.0f;
            queue.push_back(j);
        }
    }
    return depth;
}

float Otsu(const std::vector<float>& values) {
    constexpr int kBins = 64;
    double hist[kBins]{};
    for (const float v : values) hist[std::clamp(static_cast<int>(v * kBins), 0, kBins - 1)] += 1.0;
    const double total = static_cast<double>(values.size());
    if (total <= 0) return 0.5f;
    double best = -1.0;
    int best_i = kBins / 2;
    for (int i = 1; i < kBins; ++i) {
        double w0 = 0, w1 = 0, m0 = 0, m1 = 0;
        for (int k = 0; k < i; ++k) w0 += hist[k], m0 += hist[k] * k;
        for (int k = i; k < kBins; ++k) w1 += hist[k], m1 += hist[k] * k;
        if (w0 < 1 || w1 < 1) continue;
        m0 /= w0, m1 /= w1;
        const double s = (w0 / total) * (w1 / total) * (m0 - m1) * (m0 - m1);
        if (s > best) best = s, best_i = i;
    }
    return static_cast<float>(best_i) / kBins;
}

void GuidedFilter(const std::vector<float>& I, std::vector<float>& p, int w, int h, int r, float eps) {
    const size_t n = static_cast<size_t>(w) * h;
    std::vector<float> mI, mp, mIp, mII, tmp(n);
    BoxMean(I, mI, w, h, r);
    BoxMean(p, mp, w, h, r);
    for (size_t i = 0; i < n; ++i) tmp[i] = I[i] * p[i];
    BoxMean(tmp, mIp, w, h, r);
    for (size_t i = 0; i < n; ++i) tmp[i] = I[i] * I[i];
    BoxMean(tmp, mII, w, h, r);
    std::vector<float> a(n), b(n);
    for (size_t i = 0; i < n; ++i) {
        const float var = mII[i] - mI[i] * mI[i];
        a[i] = (mIp[i] - mI[i] * mp[i]) / (var + eps);
        b[i] = mp[i] - a[i] * mI[i];
    }
    std::vector<float> ma, mb;
    BoxMean(a, ma, w, h, r);
    BoxMean(b, mb, w, h, r);
    for (size_t i = 0; i < n; ++i) p[i] = ma[i] * I[i] + mb[i];
}

Layer ForegroundLayer(const Scene& scene, RECT area, float cover) {
    Layer layer;
    area.left = std::clamp<LONG>(area.left, 0, scene.width);
    area.right = std::clamp<LONG>(area.right, 0, scene.width);
    area.top = std::clamp<LONG>(area.top, 0, scene.height);
    area.bottom = std::clamp<LONG>(area.bottom, 0, scene.height);
    layer.area = area;
    const int w = area.right - area.left, h = area.bottom - area.top;
    if (w <= 0 || h <= 0 || scene.depth.empty()) return layer;
    layer.pixels.assign(static_cast<size_t>(w) * h * 4, 0);
    if (cover <= 0.0f) return layer;

    // The clock's depth: in front of the sky, behind the nearest `cover` of the area.
    std::vector<float> samples;
    const int step = std::max(1, std::min(w, h) / 96);
    for (int y = area.top; y < area.bottom; y += step) {
        for (int x = area.left; x < area.right; x += step) samples.push_back(scene.DepthAt(x + 0.5f, y + 0.5f));
    }
    std::sort(samples.begin(), samples.end());
    const size_t q = std::min(samples.size() - 1, static_cast<size_t>((1.0f - std::clamp(cover, 0.0f, 1.0f)) * samples.size()));
    layer.plane = std::max(samples[q], scene.sky_level + 0.04f);

    // Soft mask at screen resolution, then snapped to the image's real edges (guided filter), on a
    // margin so the filter sees past the area's border.
    const int r = std::max(2, scene.height / 180);
    const int m = r * 2;
    const int ex0 = std::max<int>(0, area.left - m), ey0 = std::max<int>(0, area.top - m);
    const int ex1 = std::min<int>(scene.width, area.right + m), ey1 = std::min<int>(scene.height, area.bottom + m);
    const int ew = ex1 - ex0, eh = ey1 - ey0;
    std::vector<float> guide(static_cast<size_t>(ew) * eh), alpha(guide.size());
    const float soft = 0.025f;
    for (int y = 0; y < eh; ++y) {
        for (int x = 0; x < ew; ++x) {
            const uint8_t* px = &scene.bgra[(static_cast<size_t>(ey0 + y) * scene.width + ex0 + x) * 4];
            guide[static_cast<size_t>(y) * ew + x] = (0.114f * px[0] + 0.587f * px[1] + 0.299f * px[2]) / 255.0f;
            alpha[static_cast<size_t>(y) * ew + x] =
                SmoothStep(layer.plane - soft, layer.plane + soft, scene.DepthAt(ex0 + x + 0.5f, ey0 + y + 0.5f));
        }
    }
    GuidedFilter(guide, alpha, ew, eh, r, 1e-3f);
    double sum = 0.0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const float a = SmoothStep(0.25f, 0.75f, alpha[static_cast<size_t>(y + area.top - ey0) * ew + (x + area.left - ex0)]);
            sum += a;
            const uint8_t* src = &scene.bgra[(static_cast<size_t>(area.top + y) * scene.width + area.left + x) * 4];
            uint8_t* dst = &layer.pixels[(static_cast<size_t>(y) * w + x) * 4];
            for (int c = 0; c < 3; ++c) dst[c] = static_cast<uint8_t>(std::lround(src[c] * a));
            dst[3] = static_cast<uint8_t>(std::lround(a * 255.0f));
        }
    }
    layer.covered = static_cast<float>(sum / (static_cast<double>(w) * h));
    return layer;
}

bool SuggestPlace(const Scene& scene, int w, int h, float cover, POINT* out) {
    if (scene.depth.empty() || w <= 0 || h <= 0 || w > scene.width || h > scene.height) return false;
    const float fx = static_cast<float>(scene.depth_w) / scene.width, fy = static_cast<float>(scene.depth_h) / scene.height;
    const int bw = std::max(1, static_cast<int>(w * fx)), bh = std::max(2, static_cast<int>(h * fy));
    const float level = scene.sky_level + 0.04f;
    double best = 1e9;
    int best_x = -1, best_y = 0;
    const int xs[3] = {(scene.depth_w - bw) / 2, scene.depth_w / 6 - bw / 4, scene.depth_w * 5 / 6 - bw * 3 / 4};
    for (int k = 0; k < 3; ++k) {
        const int x0 = std::clamp(xs[k], 0, scene.depth_w - bw);
        for (int y0 = 0; y0 + bh <= scene.depth_h; ++y0) {
            int all = 0, front = 0, top_front = 0;
            for (int y = y0; y < y0 + bh; ++y) {
                for (int x = x0; x < x0 + bw; ++x) {
                    const bool n = scene.depth[static_cast<size_t>(y) * scene.depth_w + x] > level;
                    ++all, front += n;
                    if (y < y0 + bh / 2) top_front += n;
                }
            }
            const double cov = static_cast<double>(front) / all, top = 2.0 * top_front / all;
            // ~cover hidden, the top half clear, centered preferred, higher slightly preferred.
            const double score = std::fabs(cov - cover) + std::max(0.0, top - 0.12) * 2.0 + (k ? 0.08 : 0.0) + 0.02 * y0 / scene.depth_h;
            if (score < best) best = score, best_x = x0, best_y = y0;
        }
    }
    if (best_x < 0 || best > 0.45) return false;
    if (out) *out = POINT{static_cast<LONG>(best_x / fx), static_cast<LONG>(best_y / fy)};
    return true;
}

}  // namespace loom::sys::depth
