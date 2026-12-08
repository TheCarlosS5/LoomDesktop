#pragma once

#include "loom/core/event_bus.h"
#include "loom/sys/service_thread.h"

#include <windows.h>

namespace loom::sys {

struct BatteryState {
    bool present = false;
    int percent = 100;
    bool plugged = false;
    bool charging = false;
    bool saver = false;
};

/// Instant read (no I/O). Re-read on WM_POWERBROADCAST after RegisterBatteryNotifications.
BatteryState ReadBattery();
/// Asks Windows to send WM_POWERBROADCAST/PBT_POWERSETTINGCHANGE to `hwnd` when the
/// battery level or power source changes.
void RegisterBatteryNotifications(HWND hwnd);

struct ResourceState {
    float cpu = 0.0f;     // 0..1
    float memory = 0.0f;  // 0..1
    float swap = 0.0f;    // page file usage 0..1
};

/// Samples CPU, memory and page file on the service thread every `interval_ms`
/// (ii refreshes resources the same way) and publishes only when a rounded % changes.
class ResourceService {
public:
    ~ResourceService();
    void Start(ServiceThread& thread, HWND notify, int interval_ms = 3000);

    loom::core::StateMailbox<ResourceState> state;

private:
    void Sample();

    HWND notify_ = nullptr;
    HANDLE timer_ = nullptr;
    void* pdh_query_ = nullptr;
    void* pdh_swap_ = nullptr;
    ULONGLONG last_idle_ = 0, last_total_ = 0;
    int last_cpu_ = -1, last_mem_ = -1, last_swap_ = -1;
};

/// The signed-in user's account picture: the largest one set in Windows' account settings
/// (`custom` true), else the picture Windows shows for accounts without one. Empty if neither.
struct UserPicture {
    std::wstring path;
    bool custom = false;
};
UserPicture GetUserPicture();

/// Opens a URI/app with the shell on a short-lived STA thread (ShellExecute may block).
void LaunchShell(const wchar_t* target, const wchar_t* args = nullptr);

} // namespace loom::sys
