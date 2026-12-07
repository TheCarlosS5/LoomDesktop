#pragma once

#include "loom/core/event_bus.h"
#include "loom/sys/service_thread.h"

#include <windows.h>

#include <string>

namespace loom::sys {

struct NetworkState {
    bool connected = false;  // any network, even without internet
    bool internet = false;
    bool wifi = false;
    int signal = 0;          // Wi-Fi quality 0..100
    std::wstring ssid;

    /// ii's Network.materialSymbol.
    [[nodiscard]] const wchar_t* Icon() const {
        if (!connected) return wifi ? L"signal_wifi_off" : L"signal_wifi_statusbar_not_connected";
        if (!wifi) return L"lan";
        if (!internet) return L"signal_wifi_statusbar_not_connected";
        if (signal > 80) return L"signal_wifi_4_bar";
        if (signal > 60) return L"network_wifi_3_bar";
        if (signal > 40) return L"network_wifi_2_bar";
        if (signal > 20) return L"network_wifi_1_bar";
        return L"signal_wifi_0_bar";
    }
};

/// Connectivity through NotifyNetworkConnectivityHintChange and Wi-Fi quality through
/// WLAN notifications: both event-driven.
class NetworkService {
public:
    ~NetworkService();
    void Start(ServiceThread& thread, HWND notify);

    loom::core::StateMailbox<NetworkState> state;

    /// Queues a re-read on the service thread (used by the system callbacks).
    void PostRefresh();

private:
    void Refresh();

    ServiceThread* thread_ = nullptr;
    HWND notify_ = nullptr;
    HANDLE connectivity_handle_ = nullptr;
    HANDLE wlan_ = nullptr;
};

} // namespace loom::sys
