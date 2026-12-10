#pragma once

#include "loom/core/event_bus.h"
#include "loom/sys/service_thread.h"
#include "loom/sys/window_tracker.h"

#include <windows.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace loom::sys {

struct NotificationItem {
    int64_t id = 0;
    int64_t arrival_filetime = 0;  // Win32 FILETIME (100-ns intervals since 1601)
    std::wstring app_id;           // PrimaryId / AUMID
    std::wstring app_name;         // Human-friendly app name
    std::wstring title;
    std::wstring body;
    std::shared_ptr<const IconPixels> icon;
};

struct NotificationUpdate {
    /// Newly arrived toast notifications since the previous update (empty on initial seed).
    std::vector<NotificationItem> incoming;
    /// Most recent notifications stored in Windows' notification DB (newest first, up to 20).
    std::vector<NotificationItem> history;
};

/// Event-driven reader for Windows 11 notifications (`wpndatabase.db` via built-in `winsqlite3.dll`).
/// Watches `%LOCALAPPDATA%\Microsoft\Windows\Notifications` with FindFirstChangeNotificationW at
/// 0% idle CPU and publishes new toasts + recent history over a StateMailbox (no MSIX required).
class NotificationService {
public:
    ~NotificationService();
    void Start(ServiceThread& thread, HWND notify);
    void Stop();
    /// Immediately polls Windows' notification DB (with short WAL-settle retries).
    void TriggerPoll();

    loom::core::StateMailbox<NotificationUpdate> state;

private:
    void Poll(bool initial_seed);
    std::shared_ptr<const IconPixels> IconFor(const std::wstring& primary_id);

    ServiceThread* thread_ = nullptr;
    HWND notify_ = nullptr;
    HANDLE dir_watch_ = INVALID_HANDLE_VALUE;
    HANDLE debounce_ = nullptr;
    HMODULE sqlite_mod_ = nullptr;
    std::wstring db_dir_;
    std::wstring db_path_;
    int64_t last_id_ = 0;
    bool seeded_ = false;
    int pending_retries_ = 0;
    std::map<std::wstring, std::shared_ptr<const IconPixels>> icon_cache_;
};

} // namespace loom::sys
