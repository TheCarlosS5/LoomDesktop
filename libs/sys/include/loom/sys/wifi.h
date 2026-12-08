#pragma once

#include "loom/core/event_bus.h"
#include "loom/sys/service_thread.h"

#include <windows.h>

#include <memory>
#include <string>
#include <vector>

namespace loom::sys {

struct WifiNetwork {
    std::wstring ssid;
    int signal = 0;          // 0..100
    bool secured = false;
    bool enterprise = false; // 802.1X: needs Windows' own sign-in UI
    bool saved = false;      // Windows has a profile for it
    bool connected = false;
};

struct WifiListState {
    bool available = false;  // a Wi-Fi adapter exists
    bool scanning = false;
    std::wstring connecting; // SSID being joined
    std::wstring failed;     // SSID whose last join failed
    std::vector<WifiNetwork> networks;  // connected first, then by signal
};

/// Nearby Wi-Fi networks through the Native Wifi API (what Windows' network flyout lists):
/// scan, join (a saved profile, or a new one built from the password), disconnect.
/// All calls run on the service thread; results arrive through `state`.
class WifiService {
public:
    WifiService();
    ~WifiService();

    void Start(ServiceThread& thread, HWND notify);
    /// Asks the adapter for a fresh scan; the list updates when it completes.
    void Scan();
    /// Joins `ssid`. An empty password uses the saved profile (or an open network).
    void Connect(const std::wstring& ssid, const std::wstring& password = {});
    void Disconnect();
    /// Deletes Windows' saved profile ("forget").
    void Forget(const std::wstring& ssid);

    loom::core::StateMailbox<WifiListState> state;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::sys
