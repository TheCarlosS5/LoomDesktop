#pragma once

#include "loom/core/event_bus.h"
#include "loom/sys/service_thread.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <vector>

struct IVirtualDesktopManager;

namespace loom::sys {

struct DesktopsState {
    int count = 1;
    int current = 0;          // 0-based
    uint64_t occupied = 0;    // bit i: desktop i holds at least one app window
};

/// Windows' virtual desktops through documented means only: the registry values Explorer
/// keeps (watched with RegNotifyChangeKeyValue) and IVirtualDesktopManager for window
/// placement. Switching uses Windows' own Ctrl+Win+Arrow shortcuts.
class VirtualDesktopService {
public:
    void Start(ServiceThread& thread, HWND notify);

    /// Recount which desktops hold windows (call after focus changes; coalesced).
    void RequestRefresh();

    /// Goes from desktop `from` to `to` (0-based). Desktops past the last one are created
    /// first, like ii's workspaces that exist on demand.
    static void SwitchTo(int from, int to, int count);
    /// One step left (-1) or right (+1), without creating desktops.
    static void Step(int direction);

    loom::core::StateMailbox<DesktopsState> state;

private:
    void ArmRegistryWatch();
    void Refresh();

    ServiceThread* thread_ = nullptr;
    HWND notify_ = nullptr;
    IVirtualDesktopManager* manager_ = nullptr;
    HKEY key_ = nullptr;
    HANDLE reg_event_ = nullptr;
    std::atomic<bool> refresh_pending_{false};
    std::vector<GUID> ids_;
    DesktopsState last_{};
    bool published_ = false;
};

} // namespace loom::sys
