#pragma once
// Process-wide marks shared by the libraries without a dependency between them.
#include <atomic>
#include <windows.h>

namespace loom::core {

/// When Loom last started an app or opened a URI (GetTickCount64). A panel that closes right after
/// a launch must not hand the foreground back to the previous window: the new app would open behind it.
inline std::atomic<ULONGLONG> g_last_launch{0};

inline void NoteLaunch() noexcept { g_last_launch = GetTickCount64(); }
inline bool LaunchedRecently(ULONGLONG ms = 4000) noexcept {
    const ULONGLONG t = g_last_launch.load();
    return t != 0 && GetTickCount64() - t < ms;
}

} // namespace loom::core
