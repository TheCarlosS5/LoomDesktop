#include "loom/sys/window_tracker.h"
#include "loom/sys/window_utils.h"
#include "loom/core/log.h"

#include <shlobj_core.h>
#include <shobjidl_core.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <vector>
#include <filesystem>
#include <cwctype>
#include <set>

namespace loom::sys {

using Microsoft::WRL::ComPtr;

namespace {

std::wstring LowerStr(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return s;
}

bool IsSharedHostExe(const std::wstring& lower_exe) {
    return lower_exe.ends_with(L"\\applicationframehost.exe") || lower_exe.ends_with(L"\\wwahost.exe") ||
           lower_exe.ends_with(L"\\rundll32.exe") || lower_exe.ends_with(L"\\dllhost.exe");
}

bool IsExplorerIdOrExe(const std::wstring& id, const std::wstring& exe) {
    const std::wstring lid = LowerStr(id);
    if (lid == L"microsoft.windows.explorer" || lid.ends_with(L"\\explorer.exe") || lid == L"explorer.exe") return true;
    const std::wstring lexe = LowerStr(exe);
    return lexe.ends_with(L"\\explorer.exe") || lexe == L"explorer.exe";
}

bool LooksLikeAumid(const std::wstring& id) {
    return !id.empty() && id.find(L'\\') == std::wstring::npos && id.find(L':') == std::wstring::npos;
}

std::wstring ResolveExe(const std::wstring& target) {
    if (target.empty() || target.rfind(L"shell:", 0) == 0) return {};
    if (std::filesystem::path(target).is_absolute()) return target;
    wchar_t found[MAX_PATH]{};
    if (SearchPathW(nullptr, target.c_str(), nullptr, MAX_PATH, found, nullptr)) return found;
    return {};
}

ComPtr<IShellItem> ItemFor(const std::wstring& parsing_name) {
    ComPtr<IShellItem> item;
    if (!parsing_name.empty()) SHCreateItemFromParsingName(parsing_name.c_str(), nullptr, IID_PPV_ARGS(&item));
    return item;
}

/// One shell icon image: premultiplied BGRA.
struct RawIcon {
    UINT w = 0, h = 0;
    std::vector<uint8_t> px;
};

bool GrabShellImage(IShellItemImageFactory* factory, IWICImagingFactory* wic, int size, RawIcon& out) {
    HBITMAP hbmp = nullptr;
    if (FAILED(factory->GetImage(SIZE{size, size}, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &hbmp)) || !hbmp) return false;
    bool ok = false;
    // The shell's bitmap is premultiplied. Old icons without an alpha channel come back
    // fully transparent that way; retry those as opaque.
    for (const WICBitmapAlphaChannelOption mode : {WICBitmapUsePremultipliedAlpha, WICBitmapIgnoreAlpha}) {
        ComPtr<IWICBitmap> bitmap;
        ComPtr<IWICFormatConverter> converter;
        if (FAILED(wic->CreateBitmapFromHBITMAP(hbmp, nullptr, mode, &bitmap)) || FAILED(wic->CreateFormatConverter(&converter)) ||
            FAILED(converter->Initialize(bitmap.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                         WICBitmapPaletteTypeCustom))) {
            continue;
        }
        UINT w = 0, h = 0;
        converter->GetSize(&w, &h);
        if (w == 0 || h == 0) continue;
        out.w = w;
        out.h = h;
        out.px.assign(static_cast<size_t>(w) * h * 4, 0);
        if (FAILED(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(out.px.size()), out.px.data()))) continue;
        bool any_alpha = false;
        for (size_t i = 3; i < out.px.size() && !any_alpha; i += 4) any_alpha = out.px[i] != 0;
        if (!any_alpha && mode == WICBitmapUsePremultipliedAlpha) continue;
        ok = true;
        break;
    }
    DeleteObject(hbmp);
    return ok;
}

/// High-quality cubic resample of premultiplied pixels (no halos) to tw x th, optionally from a
/// sub-rectangle.
bool Resample(IWICImagingFactory* wic, const RawIcon& src, const WICRect* crop, UINT tw, UINT th, std::vector<uint8_t>& out) {
    ComPtr<IWICBitmap> pixels;
    if (FAILED(wic->CreateBitmapFromMemory(src.w, src.h, GUID_WICPixelFormat32bppPBGRA, src.w * 4, static_cast<UINT>(src.px.size()),
                                           const_cast<BYTE*>(src.px.data()), &pixels))) {
        return false;
    }
    ComPtr<IWICBitmapSource> source = pixels;
    UINT sw = src.w, sh = src.h;
    ComPtr<IWICBitmapClipper> clipper;
    if (crop) {
        if (FAILED(wic->CreateBitmapClipper(&clipper)) || FAILED(clipper->Initialize(pixels.Get(), crop))) return false;
        source = clipper;
        sw = static_cast<UINT>(crop->Width);
        sh = static_cast<UINT>(crop->Height);
    }
    ComPtr<IWICBitmapScaler> scaler;
    if (tw != sw || th != sh) {
        if (FAILED(wic->CreateBitmapScaler(&scaler)) ||
            FAILED(scaler->Initialize(source.Get(), tw, th, WICBitmapInterpolationModeHighQualityCubic))) {
            return false;
        }
        source = scaler;
    }
    out.assign(static_cast<size_t>(tw) * th * 4, 0);
    return SUCCEEDED(source->CopyPixels(nullptr, tw * 4, static_cast<UINT>(out.size()), out.data()));
}

/// How different two renditions of an icon are (mean alpha difference, 0..1) once the large
/// one is shrunk to the little one's size.
float AlphaDistance(IWICImagingFactory* wic, const RawIcon& big, const RawIcon& little) {
    std::vector<uint8_t> shrunk;
    if (!Resample(wic, big, nullptr, little.w, little.h, shrunk)) return 1.0f;
    double sum = 0.0;
    for (size_t i = 3; i < shrunk.size(); i += 4) sum += std::abs(static_cast<int>(shrunk[i]) - static_cast<int>(little.px[i]));
    return static_cast<float>(sum / (255.0 * little.w * little.h));
}

std::shared_ptr<IconPixels> DecodeIcon(IShellItem* item, int px) {
    ComPtr<IShellItemImageFactory> factory;
    if (!item || FAILED(item->QueryInterface(IID_PPV_ARGS(&factory)))) return nullptr;
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return nullptr;

    // Never ask the shell for the final size: for non-standard sizes (44, 66 px...) it
    // resamples with a cheap filter and the edges come out stair-stepped. Take its large
    // (256 px) rendition and shrink it here. Programs without a 256 px icon get their little
    // icon drawn inside a frame at that size instead; their 48 px rendition then looks
    // nothing like the 256 one, and that one is used.
    RawIcon big, little;
    const bool has_big = GrabShellImage(factory.Get(), wic.Get(), 256, big);
    const bool has_small = GrabShellImage(factory.Get(), wic.Get(), 48, little);
    const RawIcon* src = has_big ? &big : has_small ? &little : nullptr;
    if (!src) return nullptr;
    // Measured: modern icons differ by <= 0.08, framed legacy ones by 0.4 to 0.93.
    if (has_big && has_small && AlphaDistance(wic.Get(), big, little) > 0.2f) src = &little;

    // Content bounds: if it still fills under 60% of the canvas, crop to it.
    UINT min_x = src->w, min_y = src->h, max_x = 0, max_y = 0;
    for (UINT y = 0; y < src->h; ++y) {
        const uint8_t* row = src->px.data() + static_cast<size_t>(y) * src->w * 4;
        for (UINT x = 0; x < src->w; ++x) {
            if (row[x * 4 + 3] <= 8) continue;
            min_x = std::min(min_x, x);
            max_x = std::max(max_x, x);
            min_y = std::min(min_y, y);
            max_y = std::max(max_y, y);
        }
    }
    WICRect crop{0, 0, static_cast<INT>(src->w), static_cast<INT>(src->h)};
    if (min_x <= max_x) {
        const UINT content = std::max(max_x - min_x + 1, max_y - min_y + 1);
        if (content * 10 <= std::min(src->w, src->h) * 6) {
            const INT side = static_cast<INT>(content);
            const INT cx = static_cast<INT>((min_x + max_x + 1) / 2), cy = static_cast<INT>((min_y + max_y + 1) / 2);
            crop.X = std::clamp(cx - side / 2, 0, static_cast<INT>(src->w) - side);
            crop.Y = std::clamp(cy - side / 2, 0, static_cast<INT>(src->h) - side);
            crop.Width = crop.Height = side;
        }
    }
    const UINT tw = px > 0 ? static_cast<UINT>(px) : static_cast<UINT>(crop.Width);
    const UINT th = std::max<UINT>(1, static_cast<UINT>(std::lround(static_cast<double>(crop.Height) * tw / crop.Width)));
    auto icon = std::make_shared<IconPixels>();
    if (!Resample(wic.Get(), *src, &crop, tw, th, icon->color)) return nullptr;
    icon->width = static_cast<int>(tw);
    icon->height = static_cast<int>(th);
    // ii's dock: Desaturate { desaturation: 0.8 } (premultiplied values stay valid).
    icon->mono = icon->color;
    for (size_t i = 0; i + 3 < icon->mono.size(); i += 4) {
        const float b = icon->mono[i], g = icon->mono[i + 1], r = icon->mono[i + 2];
        const float lum = 0.299f * r + 0.587f * g + 0.114f * b;
        icon->mono[i] = static_cast<uint8_t>(b * 0.2f + lum * 0.8f);
        icon->mono[i + 1] = static_cast<uint8_t>(g * 0.2f + lum * 0.8f);
        icon->mono[i + 2] = static_cast<uint8_t>(r * 0.2f + lum * 0.8f);
    }
    return icon;
}

} // namespace

std::shared_ptr<IconPixels> ShellItemIcon(const std::wstring& parsing_name, int px) {
    return DecodeIcon(ItemFor(parsing_name).Get(), px);
}

WindowTracker::~WindowTracker() {
    if (debounce_) CloseHandle(debounce_);
}

UINT WindowTracker::ShellHookMessage() {
    static const UINT message = RegisterWindowMessageW(L"SHELLHOOK");
    return message;
}

void WindowTracker::Start(ServiceThread& thread, HWND notify, std::vector<PinnedApp> pins, int icon_px) {
    thread_ = &thread;
    notify_ = notify;
    icon_px_ = icon_px;
    thread.Post([this, pins = std::move(pins)]() mutable {
        pins_ = std::move(pins);
        debounce_ = CreateWaitableTimerW(nullptr, FALSE, nullptr);
        thread_->Watch(debounce_, [this] { Refresh(); });
        Refresh();
    });
}

void WindowTracker::RequestRefresh() {
    if (!thread_) return;
    thread_->Post([this] {
        if (!debounce_) return;
        // Bursts of shell notifications (a window opening sends several) collapse into one pass.
        LARGE_INTEGER due{};
        due.QuadPart = -10000LL * 80;
        SetWaitableTimer(debounce_, &due, 0, nullptr, nullptr, FALSE);
    });
}

void WindowTracker::SetPins(std::vector<PinnedApp> pins) {
    if (!thread_) return;
    thread_->Post([this, pins = std::move(pins)]() mutable {
        pins_ = std::move(pins);
        Refresh();
    });
}

void WindowTracker::SetOrder(std::vector<PinnedApp> pins, std::vector<std::wstring> running_order) {
    if (!thread_) return;
    thread_->Post([this, pins = std::move(pins), running_order = std::move(running_order)]() mutable {
        pins_ = std::move(pins);
        order_ = std::move(running_order);
        Refresh();
    });
}

std::wstring WindowTracker::NameFor(const std::wstring& id, const std::wstring& exe) {
    if (auto it = names_.find(id); it != names_.end()) return it->second;
    std::wstring name;
    if (LooksLikeAumid(id)) {
        if (auto item = ItemFor(L"shell:AppsFolder\\" + id)) {
            PWSTR display = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &display)) && display) {
                name = display;
                CoTaskMemFree(display);
            }
        }
    }
    if (name.empty() && !exe.empty()) name = FileDescriptionOf(exe);
    if (name.empty() && !exe.empty()) name = std::filesystem::path(exe).stem().wstring();
    names_[id] = name;
    return name;
}

std::shared_ptr<const IconPixels> WindowTracker::IconFor(const std::wstring& id, const std::wstring& launch,
                                                         const std::wstring& exe) {
    if (auto it = icons_.find(id); it != icons_.end()) return it->second;
    std::shared_ptr<IconPixels> icon;
    if (LooksLikeAumid(id)) icon = DecodeIcon(ItemFor(L"shell:AppsFolder\\" + id).Get(), icon_px_);
    if (!icon && launch.rfind(L"shell:AppsFolder\\", 0) == 0) icon = DecodeIcon(ItemFor(launch).Get(), icon_px_);
    if (!icon) {
        const std::wstring path = !exe.empty() ? exe : ResolveExe(launch);
        if (!path.empty()) icon = DecodeIcon(ItemFor(path).Get(), icon_px_);
    }
    if (!icon) loom::core::LogWarn(L"No icon for " + id);
    icons_[id] = icon;  // cache misses too: retried only if the id changes
    return icon;
}

void WindowTracker::Refresh() {
    std::vector<HWND> windows;
    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        if (IsAppWindow(hwnd)) reinterpret_cast<std::vector<HWND>*>(lp)->push_back(hwnd);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&windows));
    // EnumWindows walks the z-order; the dock lists windows oldest-first like a taskbar.
    std::reverse(windows.begin(), windows.end());

    std::set<HWND> alive(windows.begin(), windows.end());
    for (auto it = window_cache_.begin(); it != window_cache_.end();) {
        it = alive.count(it->first) ? std::next(it) : window_cache_.erase(it);
    }

    std::map<std::wstring, AppEntry> running;
    for (HWND hwnd : windows) {
        auto cached = window_cache_.find(hwnd);
        if (cached == window_cache_.end()) {
            const AppIdentity identity = IdentityOf(hwnd);
            if (identity.id.empty()) continue;
            cached = window_cache_.emplace(hwnd, WindowInfo{identity.id, identity.launch, identity.exe_path}).first;
        }
        const WindowInfo& info = cached->second;
        // File Explorer sets ExplicitAumid "Microsoft.Windows.Explorer" on folder windows while
        // auxiliary explorer.exe windows (copy dialogs, properties) fall back to the exe path:
        // group them under one canonical key so Explorer never splits into two Dock icons.
        const std::wstring key = IsExplorerIdOrExe(info.id, info.exe) ? std::wstring(L"Microsoft.Windows.Explorer") : info.id;
        AppEntry& entry = running[key];
        if (entry.id.empty()) {
            entry.id = key;
            entry.launch = info.launch;
            entry.exe_path = info.exe;
            entry.name = NameFor(key, info.exe);
            entry.icon = IconFor(key, info.launch, info.exe);
        }
        entry.windows.push_back(TrackedWindow{hwnd, TitleOf(hwnd)});
        if (std::find(order_.begin(), order_.end(), key) == order_.end()) order_.push_back(key);
    }

    TaskState s;
    for (const PinnedApp& pin : pins_) {
        AppEntry entry;
        auto it = running.find(pin.id);
        const std::wstring pin_id_lower = LowerStr(pin.id);
        if (it == running.end()) {
            // Case-insensitive id match (and explicit Explorer alias: c:\windows\explorer.exe <-> Microsoft.Windows.Explorer).
            const bool pin_is_explorer = IsExplorerIdOrExe(pin.id, !pin.exe.empty() ? pin.exe : pin.launch);
            for (auto cand = running.begin(); cand != running.end(); ++cand) {
                if (LowerStr(cand->first) == pin_id_lower || (pin_is_explorer && IsExplorerIdOrExe(cand->first, cand->second.exe_path))) {
                    it = cand;
                    break;
                }
            }
        }
        if (it == running.end()) {
            const std::wstring pin_exe = LowerStr(!pin.exe.empty() ? pin.exe : ResolveExe(pin.launch));
            if (!pin_exe.empty() && !IsSharedHostExe(pin_exe)) {
                it = running.find(pin_exe);
                if (it == running.end()) {
                    // Apps that set an explicit AUMID at runtime (Electron, browsers, Explorer) still
                    // carry their real exe_path on the running entry: match by normalized exe_path.
                    for (auto cand = running.begin(); cand != running.end(); ++cand) {
                        if (!cand->second.exe_path.empty() && LowerStr(cand->second.exe_path) == pin_exe) {
                            it = cand;
                            break;
                        }
                    }
                }
            }
        }
        if (it != running.end()) {
            entry = std::move(it->second);
            running.erase(it);
        } else {
            entry.id = pin.id;
            entry.launch = pin.launch;
            entry.name = pin.name;
            entry.exe_path = pin.exe;
            entry.icon = IconFor(pin.id, pin.launch, pin.exe.empty() ? ResolveExe(pin.launch) : pin.exe);
        }
        if (entry.name.empty()) entry.name = pin.name;
        if (entry.id != pin.id) {
            // Matched by exe: keep the pin's identity and launch target so pin toggles find it.
            order_.erase(std::remove(order_.begin(), order_.end(), entry.id), order_.end());
            entry.id = pin.id;
            entry.launch = pin.launch;
        }
        entry.pinned = true;
        s.apps.push_back(std::move(entry));
    }
    s.pinned_count = static_cast<int>(s.apps.size());

    // Running apps that are not pinned, in first-seen order; forget ids that are gone.
    std::vector<std::wstring> still_running;
    for (const std::wstring& id : order_) {
        if (auto it = running.find(id); it != running.end()) {
            s.apps.push_back(std::move(it->second));
            still_running.push_back(id);
        } else if (std::any_of(pins_.begin(), pins_.end(), [&](const PinnedApp& p) { return p.id == id; })) {
            still_running.push_back(id);
        }
    }
    order_ = std::move(still_running);

    state.Publish(std::move(s), notify_);
}

} // namespace loom::sys
