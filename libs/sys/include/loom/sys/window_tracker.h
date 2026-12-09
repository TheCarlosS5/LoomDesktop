#pragma once

#include "loom/core/event_bus.h"
#include "loom/sys/service_thread.h"

#include <windows.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace loom::sys {

/// An app icon decoded on the service thread: 32-bit premultiplied BGRA, plus a
/// desaturated copy for ii's monochrome dock icons.
struct IconPixels {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> color;
    std::vector<uint8_t> mono;
};

/// Icon of a shell item by parsing name (a path, or "shell:AppsFolder\<AUMID>").
/// Needs COM on the calling thread; nullptr when the item has none.
std::shared_ptr<IconPixels> ShellItemIcon(const std::wstring& parsing_name, int px);

struct PinnedApp {
    std::wstring id;      // grouping key (see AppIdentity)
    std::wstring launch;  // ShellExecute target (a .lnk keeps its arguments and AUMID)
    std::wstring name;
    std::wstring exe;     // target executable: matches windows of apps that set no AUMID
};

struct TrackedWindow {
    HWND hwnd = nullptr;
    std::wstring title;
};

struct AppEntry {
    std::wstring id;
    std::wstring launch;
    std::wstring name;
    std::wstring exe_path;
    bool pinned = false;
    std::shared_ptr<const IconPixels> icon;
    std::vector<TrackedWindow> windows;
};

/// What a taskbar/dock shows: pinned apps first in pin order, then running apps in the
/// order they first appeared.
struct TaskState {
    std::vector<AppEntry> apps;
    int pinned_count = 0;
};

/// Follows app windows. A shell hook window (RegisterShellHookWindow) forwards
/// HSHELL_* notifications through RequestRefresh(); refreshes are coalesced on a short
/// timer and run on the service thread together with icon extraction.
class WindowTracker {
public:
    ~WindowTracker();
    void Start(ServiceThread& thread, HWND notify, std::vector<PinnedApp> pins, int icon_px);
    void RequestRefresh();
    void SetPins(std::vector<PinnedApp> pins);
    void SetOrder(std::vector<PinnedApp> pins, std::vector<std::wstring> running_order);

    /// The registered "SHELLHOOK" message id for RegisterShellHookWindow clients.
    static UINT ShellHookMessage();

    loom::core::StateMailbox<TaskState> state;

private:
    void Refresh();
    std::shared_ptr<const IconPixels> IconFor(const std::wstring& id, const std::wstring& launch, const std::wstring& exe);
    std::wstring NameFor(const std::wstring& id, const std::wstring& exe);

    ServiceThread* thread_ = nullptr;
    HWND notify_ = nullptr;
    HANDLE debounce_ = nullptr;
    int icon_px_ = 64;
    std::vector<PinnedApp> pins_;
    std::vector<std::wstring> order_;  // running ids by first appearance
    struct WindowInfo { std::wstring id, launch, exe; };
    std::map<HWND, WindowInfo> window_cache_;
    std::map<std::wstring, std::shared_ptr<const IconPixels>> icons_;
    std::map<std::wstring, std::wstring> names_;
};

} // namespace loom::sys
