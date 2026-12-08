#pragma once

#include "loom/sys/window_tracker.h"

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::sys {

/// One notification-area icon of a background app.
struct TrayItem {
    std::wstring key;    // unique while it lives: GUID, or owner window + id
    std::wstring ident;  // stable across runs (exe name + id/GUID): for the user's pin choices
    std::wstring tip;    // tooltip text
    std::wstring exe;    // owner's executable path
    std::shared_ptr<const IconPixels> icon;
    bool hidden = false;  // NIS_HIDDEN
};

/// Loom's own notification area. Windows' Shell_NotifyIcon delivers icons to the top-most
/// window of class "Shell_TrayWnd"; Loom creates one above Explorer's (its taskbar is hidden
/// while Loom runs) and then asks every app to re-add its icons (the "TaskbarCreated"
/// broadcast, as after an Explorer restart). Everything is also forwarded to Explorer, so its
/// notification area stays complete and nothing is lost when Loom exits or crashes; on exit
/// the broadcast is repeated for Explorer. App-bar messages and anything else meant for
/// Explorer's taskbar are forwarded to it unchanged. UI thread only.
class TrayHost {
public:
    TrayHost() = default;
    ~TrayHost();
    TrayHost(const TrayHost&) = delete;
    TrayHost& operator=(const TrayHost&) = delete;

    /// `icon_px`: icon size in pixels. `on_change` runs on the UI thread after any change.
    bool Start(int icon_px, std::function<void()> on_change);
    void Stop();
    [[nodiscard]] bool running() const noexcept { return hwnd_ != nullptr; }

    /// Visible items, in the order they were added.
    [[nodiscard]] std::vector<TrayItem> Items() const;

    enum class Click { Left, Right, Double, Hover };
    /// Sends the click to the app as Explorer would (NOTIFYICON_VERSION_4 or older); `anchor`
    /// is the icon's screen position, used by apps to place their menus.
    void Send(const std::wstring& key, Click click, POINT anchor);
    /// Where the icon is on screen (answers Shell_NotifyIconGetRect).
    void SetIconRect(const std::wstring& key, RECT screen);

    /// Temporarily yields "Shell_TrayWnd" z-order back to Explorer while Loom itself calls
    /// SHAppBarMessage (shell32 allocates SHAllocShared for the PID of FindWindow("Shell_TrayWnd"),
    /// so AppBar calls must hit Explorer directly rather than forwarding through Loom).
    class ScopedYield {
    public:
        ScopedYield();
        ~ScopedYield();
        ScopedYield(const ScopedYield&) = delete;
        ScopedYield& operator=(const ScopedYield&) = delete;
    };

private:
    struct Entry {
        std::wstring key, ident, tip, exe;
        HWND owner = nullptr;
        UINT uid = 0;
        GUID guid{};
        bool has_guid = false;
        UINT callback = 0;
        UINT version = 0;
        DWORD pid = 0;
        bool hidden = false;
        HICON hicon = nullptr;  // our copy
        std::shared_ptr<const IconPixels> icon;
        RECT rect{};
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT OnCopyData(WPARAM wp, const COPYDATASTRUCT* cds);
    BOOL OnNotifyIcon(DWORD message, const void* nid_data, size_t size);
    LRESULT Forward(UINT msg, WPARAM wp, LPARAM lp);
    /// Returns true when Explorer's tray window had got in front and Loom's was raised again.
    bool KeepOnTop();
    void Prune();
    void Changed();
    void Broadcast();
    Entry* Find(const std::wstring& key);
    /// Explorer shows, hides and reorders its taskbar now and then, and its tray window lands in
    /// front of Loom's: watch for that and step back in front at once.
    void HookExplorer();
    void UnhookExplorer();
    static void CALLBACK OnExplorerEvent(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);

    HWND hwnd_ = nullptr;
    HWINEVENTHOOK explorer_hook_ = nullptr;
    int icon_px_ = 20;
    std::function<void()> on_change_;
    std::vector<Entry> entries_;
    bool change_posted_ = false;
    ULONGLONG own_broadcast_at_ = 0;
    int check_ticks_ = 0;
    bool rebroadcast_due_ = false;  // icons may have gone to Explorer while it was in front
};

} // namespace loom::sys
