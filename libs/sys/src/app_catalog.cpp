#include "loom/sys/app_catalog.h"
#include "loom/core/log.h"

#include <shlobj_core.h>
#include <shobjidl_core.h>
#include <knownfolders.h>
#include <wrl/client.h>

#include <algorithm>
#include <set>
#include <filesystem>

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

// A shell extension can outlive the bounded shutdown wait. The thread owns this
// state until Run exits, even when the launcher has already been destroyed.
struct AppCatalog::Worker {
    void Run();
    void Post(std::function<void()> task);
    void DeliverIfRunning(std::function<void()> task) {
        std::lock_guard lock(mutex_);
        if (!stop_) deliver_(std::move(task));
    }
    Deliver deliver_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::function<void()>> tasks_;
    bool stop_ = false;
    std::map<std::wstring, std::shared_ptr<const IconPixels>> icons_;  // worker thread only
};

AppCatalog::~AppCatalog() {
    Stop();
}

void AppCatalog::Start(Deliver deliver) {
    if (thread_.joinable()) return;
    worker_ = std::make_shared<Worker>();
    worker_->deliver_ = std::move(deliver);
    thread_ = std::thread([worker = worker_] { worker->Run(); });
}

void AppCatalog::Stop() {
    if (!thread_.joinable()) return;
    {
        std::lock_guard lock(worker_->mutex_);
        worker_->stop_ = true;
        worker_->tasks_.clear();
    }
    worker_->wake_.notify_all();
    // A shell extension stuck while decoding an icon must not hang shutdown.
    if (WaitForSingleObject(thread_.native_handle(), 3000) == WAIT_OBJECT_0) thread_.join();
    else thread_.detach();
}

void AppCatalog::Worker::Post(std::function<void()> task) {
    {
        std::lock_guard lock(mutex_);
        if (stop_) return;
        tasks_.push_back(std::move(task));
    }
    wake_.notify_one();
}

void AppCatalog::Worker::Run() {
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
        try {
            task();
        } catch (...) {
            loom::core::LogWarn(L"App catalog task failed");
        }
    }
    icons_.clear();
    CoUninitialize();
}

void AppCatalog::Refresh(std::function<void(std::vector<CatalogApp>)> done) {
    if (!worker_) return;
    worker_->Post([worker = worker_.get(), done = std::move(done)] {
        std::vector<CatalogApp> apps;
        ComPtr<IShellItem> folder;
        ComPtr<IEnumShellItems> items;
        if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder))) && folder &&
            SUCCEEDED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&items))) && items) {
            std::set<std::wstring> seen;
            ComPtr<IShellItem> item;
            while (items->Next(1, &item, nullptr) == S_OK && item) {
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
        worker->DeliverIfRunning([done, apps = std::move(apps)]() mutable { done(std::move(apps)); });
    });
}

namespace {
bool HistoryEnabled() {
    const auto flag = [](HKEY root, const wchar_t* key, const wchar_t* name, DWORD fallback) {
        DWORD value{}, bytes = sizeof(value);
        return RegGetValueW(root, key, name, RRF_RT_REG_DWORD, nullptr, &value, &bytes) == ERROR_SUCCESS ? value : fallback;
    };
    constexpr auto policies = L"Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\Explorer";
    return flag(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", L"Start_TrackDocs", 1)
        && !flag(HKEY_CURRENT_USER, policies, L"NoRecentDocsHistory", 0)
        && !flag(HKEY_LOCAL_MACHINE, policies, L"NoRecentDocsHistory", 0);
}

std::vector<RecentDocument> ReadRecent() {
    namespace fs = std::filesystem;
    std::vector<RecentDocument> docs;
    if (!HistoryEnabled()) return docs;
    PWSTR dir = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Recent, KF_FLAG_DONT_VERIFY, nullptr, &dir))) return docs;
    fs::path recent(dir);
    CoTaskMemFree(dir);
    // Work from a bounded set of links. Never resolve a link, execute its
    // arguments or ask the shell to locate a missing/network target.
    std::vector<std::pair<fs::file_time_type, fs::path>> links;
    std::error_code ec;
    fs::directory_iterator it(recent, ec);
    for (size_t scanned = 0; !ec && it != fs::directory_iterator{} && scanned < 1024; it.increment(ec), ++scanned) {
        if (_wcsicmp(it->path().extension().c_str(), L".lnk") != 0) continue;
        std::error_code err;
        auto time = it->last_write_time(err);
        if (!err) links.emplace_back(time, it->path());
    }
    std::sort(links.rbegin(), links.rend());
    std::set<std::wstring> seen;
    static const std::set<std::wstring> types = {
        L".txt", L".md", L".pdf", L".rtf", L".doc", L".docx", L".xls", L".xlsx", L".ppt", L".pptx",
        L".csv", L".odt", L".ods", L".odp", L".png", L".jpg", L".jpeg", L".webp", L".gif", L".mp3", L".mp4", L".wav"
    };
    for (size_t i = 0; i < std::min<size_t>(links.size(), 64) && docs.size() < 12; ++i) {
        ComPtr<IShellLinkW> link;
        ComPtr<IPersistFile> file;
        if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) ||
            FAILED(link.As(&file)) || FAILED(file->Load(links[i].second.c_str(), STGM_READ))) continue;
        wchar_t raw[MAX_PATH]{};
        if (link->GetPath(raw, MAX_PATH, nullptr, SLGP_RAWPATH) != S_OK) continue;
        const fs::path path(raw);
        if (!path.is_absolute() || path.root_name().native().size() != 2 ||
            !types.count(FoldForSearch(path.extension().native())) ||
            GetDriveTypeW(path.root_path().c_str()) != DRIVE_FIXED || !fs::is_regular_file(path, ec) ||
            !seen.insert(path.native()).second) continue;
        docs.push_back({path.filename().native(), path.native()});
    }
    return docs;
}
} // namespace

void AppCatalog::Recent(std::function<void(std::vector<RecentDocument>)> done) {
    if (!worker_) return;
    worker_->Post([worker = worker_.get(), done = std::move(done)] {
        std::vector<RecentDocument> docs;
        try { docs = ReadRecent(); } catch (...) { /* Folders remain available. */ }
        worker->DeliverIfRunning([done, docs = std::move(docs)]() mutable { done(std::move(docs)); });
    });
}

void AppCatalog::LoadIcon(const std::wstring& id, int px, std::function<void(std::shared_ptr<const IconPixels>)> done) {
    if (!worker_) return;
    worker_->Post([worker = worker_.get(), id, px, done = std::move(done)] {
        std::shared_ptr<const IconPixels> icon;
        if (auto it = worker->icons_.find(id); it != worker->icons_.end()) {
            icon = it->second;
        } else {
            if (worker->icons_.size() > 160) worker->icons_.clear();  // bound memory: ~13 KB per icon
            icon = ShellItemIcon(L"shell:AppsFolder\\" + id, px);
            worker->icons_[id] = icon;  // also caches misses
        }
        worker->DeliverIfRunning([done, icon] { done(icon); });
    });
}

} // namespace loom::sys
