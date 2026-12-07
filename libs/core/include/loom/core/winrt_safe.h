#pragma once

#include "loom/core/log.h"

#include <exception>
#include <type_traits>
#include <utility>

namespace loom::core {

/// Explicit null-check helper for WinRT / COM projected objects.
/// In C++/WinRT, getters can return S_OK with a null ABI pointer; calling any method
/// on an empty projection dereferences address 0 (0xC0000005).
template <typename T>
[[nodiscard]] inline bool IsNotNull(const T& obj) noexcept {
    if constexpr (std::is_pointer_v<T>) {
        return obj != nullptr;
    } else {
        return static_cast<bool>(obj);
    }
}

/// Executes a WinRT/COM callable safely, catching C++ exceptions (including winrt::hresult_error)
/// so a transient system provider error never crashes the shell UI process.
template <typename Fn>
inline bool TryWinRtCall(const wchar_t* context, Fn&& fn) noexcept {
    try {
        std::forward<Fn>(fn)();
        return true;
    } catch (const std::exception& ex) {
        (void)ex;
        LogWarn(context ? context : L"WinRT call threw std::exception");
        return false;
    } catch (...) {
        LogWarn(context ? context : L"WinRT call threw unknown exception");
        return false;
    }
}

} // namespace loom::core
