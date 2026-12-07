#include "loom/sys/window_tracker.h"
#include "loom/sys/window_utils.h"
#include "loom/core/log.h"

#include <shlobj_core.h>
#include <shobjidl_core.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <cwctype>
#include <set>

namespace loom::sys {

using Microsoft::WRL::ComPtr;

namespace {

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

std::shared_ptr<IconPixels> DecodeIcon(IShellItem* item, int px) {
    ComPtr<IShellItemImageFactory> factory;
    if (!item || FAILED(item->QueryInterface(IID_PPV_ARGS(&factory)))) return nullptr;
    HBITMAP hbmp = nullptr;
    // Ask for the large icon and downscale it ourselves: for non-standard sizes (44, 66 px...)
    // the shell resamples with a cheap filter, which leaves stair-stepped, jagged edges.
    constexpr int kSource = 256;
    if (FAILED(factory->GetImage(SIZE{kSource, kSource}, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &hbmp)) || !hbmp) return nullptr;

    std::shared_ptr<IconPixels> out;
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) {
        DeleteObject(hbmp);
        return nullptr;
    }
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
        UINT sw = 0, sh = 0;
        converter->GetSize(&sw, &sh);
        // High-quality downscale of premultiplied pixels (no dark or light halos).
        ComPtr<IWICBitmapSource> source = converter;
        UINT w = sw, h = sh;
        if (sw > static_cast<UINT>(px) && sw > 0 && sh > 0) {
            w = static_cast<UINT>(px);
            h = std::max<UINT>(1, static_cast<UINT>(std::lround(static_cast<double>(sh) * px / sw)));
            ComPtr<IWICBitmapScaler> scaler;
            if (SUCCEEDED(wic->CreateBitmapScaler(&scaler)) &&
                SUCCEEDED(scaler->Initialize(converter.Get(), w, h, WICBitmapInterpolationModeHighQualityCubic))) {
                source = scaler;
            } else {
                w = sw;
                h = sh;
            }
        }
        auto icon = std::make_shared<IconPixels>();
        icon->width = static_cast<int>(w);
        icon->height = static_cast<int>(h);
        icon->color.resize(static_cast<size_t>(w) * h * 4);
        if (FAILED(source->CopyPixels(nullptr, w * 4, static_cast<UINT>(icon->color.size()), icon->color.data()))) continue;
        bool any_alpha = false;
        for (size_t i = 3; i < icon->color.size() && !any_alpha; i += 4) any_alpha = icon->color[i] != 0;
        if (!any_alpha && mode == WICBitmapUseAlpha) continue;
        // ii's dock: Desaturate { desaturation: 0.8 } (premultiplied values stay valid).
        icon->mono = icon->color;
        for (size_t i = 0; i + 3 < icon->mono.size(); i += 4) {
            const float b = icon->mono[i], g = icon->mono[i + 1], r = icon->mono[i + 2];
            const float lum = 0.299f * r + 0.587f * g + 0.114f * b;
            icon->mono[i] = static_cast<uint8_t>(b * 0.2f + lum * 0.8f);
            icon->mono[i + 1] = static_cast<uint8_t>(g * 0.2f + lum * 0.8f);
            icon->mono[i + 2] = static_cast<uint8_t>(r * 0.2f + lum * 0.8f);
        }
        out = std::move(icon);
        break;
    }
    DeleteObject(hbmp);
    return out;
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
        AppEntry& entry = running[info.id];
        if (entry.id.empty()) {
            entry.id = info.id;
            entry.launch = info.launch;
            entry.exe_path = info.exe;
            entry.name = NameFor(info.id, info.exe);
            entry.icon = IconFor(info.id, info.launch, info.exe);
        }
        entry.windows.push_back(TrackedWindow{hwnd, TitleOf(hwnd)});
        if (std::find(order_.begin(), order_.end(), info.id) == order_.end()) order_.push_back(info.id);
    }

    TaskState s;
    for (const PinnedApp& pin : pins_) {
        AppEntry entry;
        auto it = running.find(pin.id);
        if (it == running.end() && !pin.exe.empty()) {
            // Apps that set an AUMID only on their process (Electron) group by exe path.
            std::wstring key = pin.exe;
            std::transform(key.begin(), key.end(), key.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
            it = running.find(key);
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
