#pragma once

#include <windows.h>
#include <atomic>
#include <mutex>
#include <optional>
#include <utility>

namespace loom::core {

/// Custom Win32 message posted to the STA UI window when a worker publishes a snapshot.
inline constexpr UINT kWmStateDirty = WM_APP + 1;

/// Thread-safe single-slot mailbox for passing immutable state snapshots from
/// background MTA/worker threads to the STA UI thread without blocking.
template <typename T>
class StateMailbox {
public:
    void Publish(T snapshot, HWND notify_hwnd = nullptr) {
        std::lock_guard lock(mutex_);
        latest_ = std::move(snapshot);
        // A burst needs only one wakeup for the latest state, even if the UI is busy.
        if (notify_hwnd && notified_ != notify_hwnd && PostMessageW(notify_hwnd, kWmStateDirty, 0, 0))
            notified_ = notify_hwnd;
    }

    /// Take the snapshot and clear its wakeup under the same lock as Publish.
    std::optional<T> Consume() {
        std::lock_guard lock(mutex_);
        notified_ = nullptr;
        return std::exchange(latest_, std::nullopt);
    }

private:
    std::mutex mutex_;
    std::optional<T> latest_;
    HWND notified_ = nullptr;
};

} // namespace loom::core
