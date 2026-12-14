#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <unordered_map>

namespace loom::sys {

struct ActiveWindowInfo {
    HWND hwnd = nullptr;
    DWORD pid = 0;
    std::wstring app_name;   // file description of the process, e.g. "Firefox"
    std::wstring title;
    bool is_desktop = true;  // nothing focused, or the desktop/taskbar
    /// Windows' Start menu, search or notification center has the focus. The other fields
    /// keep describing the last real window (the bar keeps its title).
    bool shell_overlay = false;
    /// The overlay is Windows' Start or search (not the notification center).
    bool start_overlay = false;
    bool search_overlay = false;
    HWND overlay_hwnd = nullptr;  // actual overlay, distinct from the last application's hwnd
};

/// Follows the foreground window through WinEvents (no polling): focus changes,
/// restores, and title changes of the focused window. UI thread only: the callbacks
/// arrive through that thread's message loop.
class ForegroundWatcher {
public:
    using Callback = std::function<void(const ActiveWindowInfo&)>;

    ~ForegroundWatcher();
    bool Start(Callback on_change);
    void Stop();
    [[nodiscard]] const ActiveWindowInfo& Current() const noexcept { return current_; }

private:
    static void CALLBACK WinEventProc(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG id_object,
                                      LONG id_child, DWORD thread, DWORD time);
    void OnForeground(HWND hwnd);
    void OnNameChange(HWND hwnd);
    void HookTitleOf(DWORD pid);
    std::wstring AppNameFor(DWORD pid);

    Callback callback_;
    ActiveWindowInfo current_;
    HWINEVENTHOOK focus_hook_ = nullptr;
    HWINEVENTHOOK restore_hook_ = nullptr;
    HWINEVENTHOOK title_hook_ = nullptr;
    DWORD title_hook_pid_ = 0;
    std::unordered_map<std::wstring, std::wstring> name_cache_;
};

} // namespace loom::sys
