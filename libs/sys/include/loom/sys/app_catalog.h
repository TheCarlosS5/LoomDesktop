#pragma once

#include "loom/sys/window_tracker.h"

#include <windows.h>

#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace loom::sys {

/// One entry of Windows' "All apps" list (shell:AppsFolder): desktop shortcuts and
/// packaged apps, the same set Start shows.
struct CatalogApp {
    std::wstring name;
    std::wstring id;      // parsing name inside AppsFolder (AUMID or path)
    std::wstring folded;  // lower case, accents removed: for matching
};

/// Lower case and strips diacritics ("Cámara" -> "camara").
std::wstring FoldForSearch(std::wstring_view text);

/// Lists apps and decodes their icons on its own STA worker thread. Results are posted
/// to the UI thread with DCompWindow::PostUiTask-style callbacks (`deliver`).
class AppCatalog {
public:
    using Deliver = std::function<void(std::function<void()>)>;

    AppCatalog() = default;
    ~AppCatalog();
    AppCatalog(const AppCatalog&) = delete;
    AppCatalog& operator=(const AppCatalog&) = delete;

    void Start(Deliver deliver);
    void Stop();

    /// Re-enumerates; `done` runs on the UI thread.
    void Refresh(std::function<void(std::vector<CatalogApp>)> done);
    /// Decodes one icon (cached after the first time); `done` runs on the UI thread.
    void LoadIcon(const std::wstring& id, int px, std::function<void(std::shared_ptr<const IconPixels>)> done);

private:
    void Run();
    void Post(std::function<void()> task);

    Deliver deliver_;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::function<void()>> tasks_;
    bool stop_ = false;
    std::map<std::wstring, std::shared_ptr<const IconPixels>> icons_;  // worker thread only
};

} // namespace loom::sys
