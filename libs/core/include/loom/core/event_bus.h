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
        {
            std::lock_guard lock(mutex_);
            latest_ = std::move(snapshot);
        }
        dirty_.store(true, std::memory_order_release);
        if (notify_hwnd && IsWindow(notify_hwnd)) {
            PostMessageW(notify_hwnd, kWmStateDirty, 0, 0);
        }
    }

    /// Consumes the latest snapshot if dirty; returns std::nullopt otherwise.
    std::optional<T> Consume() {
        if (!dirty_.exchange(false, std::memory_order_acq_rel)) {
            return std::nullopt;
        }
        std::lock_guard lock(mutex_);
        return latest_;
    }

private:
    std::mutex mutex_;
    std::optional<T> latest_;
    std::atomic<bool> dirty_{false};
};

} // namespace loom::core
