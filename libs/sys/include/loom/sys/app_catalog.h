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

struct RecentDocument {
    std::wstring name;
    std::wstring path;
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
    /// Local documents from Windows Recent, read on the catalog's STA.
    void Recent(std::function<void(std::vector<RecentDocument>)> done);
    /// Decodes one icon (cached after the first time); `done` runs on the UI thread.
    void LoadIcon(const std::wstring& id, int px, std::function<void(std::shared_ptr<const IconPixels>)> done);

private:
    struct Worker;
    std::shared_ptr<Worker> worker_;
    std::thread thread_;
};

} // namespace loom::sys
