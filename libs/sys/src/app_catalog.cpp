#include "loom/sys/app_catalog.h"
#include "loom/core/log.h"

#include <shlobj_core.h>
#include <shobjidl_core.h>
#include <knownfolders.h>
#include <wrl/client.h>

#include <algorithm>
#include <set>

namespace loom::sys {

using Microsoft::WRL::ComPtr;

std::wstring FoldForSearch(std::wstring_view text) {
    if (text.empty()) return {};
    const int src = static_cast<int>(text.size());
    int len = NormalizeString(NormalizationD, text.data(), src, nullptr, 0);
    std::wstring decomposed;
    if (len > 0) {
        decomposed.resize(static_cast<size_t>(len));
        len = NormalizeString(NormalizationD, text.data(), src, decomposed.data(), len);
        decomposed.resize(len > 0 ? static_cast<size_t>(len) : 0);
    }
    if (decomposed.empty()) decomposed.assign(text);
    std::wstring out;
    out.reserve(decomposed.size());
    for (wchar_t c : decomposed) {
        if (c >= 0x0300 && c <= 0x036F) continue;  // combining marks
        out.push_back(c);
    }
    CharLowerBuffW(out.data(), static_cast<DWORD>(out.size()));
    return out;
}

AppCatalog::~AppCatalog() {
    Stop();
}

void AppCatalog::Start(Deliver deliver) {
    deliver_ = std::move(deliver);
    thread_ = std::thread([this] { Run(); });
}

void AppCatalog::Stop() {
    if (!thread_.joinable()) return;
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
        tasks_.clear();
    }
    wake_.notify_all();
    // A shell extension stuck while decoding an icon must not hang shutdown.
    if (WaitForSingleObject(thread_.native_handle(), 3000) == WAIT_OBJECT_0) thread_.join();
    else thread_.detach();
}

void AppCatalog::Post(std::function<void()> task) {
    {
        std::lock_guard lock(mutex_);
        if (stop_) return;
        tasks_.push_back(std::move(task));
    }
    wake_.notify_one();
}

void AppCatalog::Run() {
    SetThreadDescription(GetCurrentThread(), L"loom-apps");
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);  // shell items like STA
    for (;;) {
        std::function<void()> task;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [&] { return stop_ || !tasks_.empty(); });
            if (stop_) break;
            task = std::move(tasks_.front());
            tasks_.pop_front();
        }
        task();
    }
    icons_.clear();
    CoUninitialize();
}

void AppCatalog::Refresh(std::function<void(std::vector<CatalogApp>)> done) {
    Post([this, done = std::move(done)] {
        std::vector<CatalogApp> apps;
        ComPtr<IShellItem> folder;
        ComPtr<IEnumShellItems> items;
        if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder))) &&
            SUCCEEDED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&items)))) {
            std::set<std::wstring> seen;
            ComPtr<IShellItem> item;
            while (items->Next(1, &item, nullptr) == S_OK) {
                PWSTR name = nullptr, id = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &name)) &&
                    SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &id)) && name && id) {
                    CatalogApp app{name, id, FoldForSearch(name)};
                    // Uninstallers and help links clutter results; Start hides most of them too.
                    const bool noise = app.folded.rfind(L"uninstall", 0) == 0 || app.folded.rfind(L"desinstalar", 0) == 0;
                    if (!noise && !app.name.empty() && seen.insert(app.id).second) apps.push_back(std::move(app));
                }
                if (name) CoTaskMemFree(name);
                if (id) CoTaskMemFree(id);
                item.Reset();
            }
        }
        std::sort(apps.begin(), apps.end(), [](const CatalogApp& a, const CatalogApp& b) { return a.folded < b.folded; });
        loom::core::LogInfo(L"App catalog: " + std::to_wstring(apps.size()) + L" apps");
        deliver_([done, apps = std::move(apps)]() mutable { done(std::move(apps)); });
    });
}

void AppCatalog::LoadIcon(const std::wstring& id, int px, std::function<void(std::shared_ptr<const IconPixels>)> done) {
    Post([this, id, px, done = std::move(done)] {
        std::shared_ptr<const IconPixels> icon;
        if (auto it = icons_.find(id); it != icons_.end()) {
            icon = it->second;
        } else {
            if (icons_.size() > 160) icons_.clear();  // bound memory: ~13 KB per icon
            icon = ShellItemIcon(L"shell:AppsFolder\\" + id, px);
            icons_[id] = icon;  // also caches misses
        }
        deliver_([done, icon] { done(icon); });
    });
}

} // namespace loom::sys
