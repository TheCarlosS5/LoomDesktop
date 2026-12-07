#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <wlanapi.h>

#include "loom/sys/network.h"
#include "loom/core/log.h"

#include <algorithm>

namespace loom::sys {
namespace {

void CALLBACK OnConnectivityHint(PVOID context, NL_NETWORK_CONNECTIVITY_HINT) {
    static_cast<NetworkService*>(context)->PostRefresh();
}

void WINAPI OnWlanNotification(PWLAN_NOTIFICATION_DATA data, PVOID context) {
    if (!data) return;
    const bool relevant =
        (data->NotificationSource == WLAN_NOTIFICATION_SOURCE_MSM &&
         (data->NotificationCode == wlan_notification_msm_signal_quality_change ||
          data->NotificationCode == wlan_notification_msm_connected ||
          data->NotificationCode == wlan_notification_msm_disconnected)) ||
        (data->NotificationSource == WLAN_NOTIFICATION_SOURCE_ACM &&
         (data->NotificationCode == wlan_notification_acm_connection_complete ||
          data->NotificationCode == wlan_notification_acm_disconnected ||
          data->NotificationCode == wlan_notification_acm_interface_removal));
    if (relevant) static_cast<NetworkService*>(context)->PostRefresh();
}

} // namespace

NetworkService::~NetworkService() {
    if (connectivity_handle_) CancelMibChangeNotify2(connectivity_handle_);
    if (wlan_) {
        WlanRegisterNotification(wlan_, WLAN_NOTIFICATION_SOURCE_NONE, TRUE, nullptr, nullptr, nullptr, nullptr);
        WlanCloseHandle(wlan_, nullptr);
    }
}

void NetworkService::Start(ServiceThread& thread, HWND notify) {
    thread_ = &thread;
    notify_ = notify;
    thread.Post([this] {
        DWORD version = 0;
        if (WlanOpenHandle(2, nullptr, &version, &wlan_) == ERROR_SUCCESS) {
            WlanRegisterNotification(wlan_, WLAN_NOTIFICATION_SOURCE_MSM | WLAN_NOTIFICATION_SOURCE_ACM, TRUE,
                                     OnWlanNotification, this, nullptr, nullptr);
        } else {
            wlan_ = nullptr;  // no WLAN service (desktop without Wi-Fi)
        }
        if (NotifyNetworkConnectivityHintChange(OnConnectivityHint, this, FALSE, &connectivity_handle_) != NO_ERROR) {
            loom::core::LogWarn(L"Connectivity notifications unavailable");
            connectivity_handle_ = nullptr;
        }
        Refresh();
    });
}

void NetworkService::PostRefresh() {
    if (thread_) thread_->Post([this] { Refresh(); });
}

void NetworkService::Refresh() {
    NetworkState s;

    NL_NETWORK_CONNECTIVITY_HINT hint{};
    if (GetNetworkConnectivityHint(&hint) == NO_ERROR) {
        s.connected = hint.ConnectivityLevel != NetworkConnectivityLevelHintNone &&
                      hint.ConnectivityLevel != NetworkConnectivityLevelHintUnknown;
        s.internet = hint.ConnectivityLevel == NetworkConnectivityLevelHintInternetAccess ||
                     hint.ConnectivityLevel == NetworkConnectivityLevelHintConstrainedInternetAccess;
    }

    if (wlan_) {
        PWLAN_INTERFACE_INFO_LIST list = nullptr;
        if (WlanEnumInterfaces(wlan_, nullptr, &list) == ERROR_SUCCESS && list) {
            for (DWORD i = 0; i < list->dwNumberOfItems; ++i) {
                const auto& itf = list->InterfaceInfo[i];
                if (itf.isState != wlan_interface_state_connected) continue;
                DWORD size = 0;
                PWLAN_CONNECTION_ATTRIBUTES attrs = nullptr;
                if (WlanQueryInterface(wlan_, &itf.InterfaceGuid, wlan_intf_opcode_current_connection, nullptr,
                                       &size, reinterpret_cast<PVOID*>(&attrs), nullptr) == ERROR_SUCCESS && attrs) {
                    s.wifi = true;
                    s.signal = static_cast<int>(attrs->wlanAssociationAttributes.wlanSignalQuality);
                    const auto& ssid = attrs->wlanAssociationAttributes.dot11Ssid;
                    const int len = MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char*>(ssid.ucSSID),
                                                        static_cast<int>(ssid.uSSIDLength), nullptr, 0);
                    s.ssid.resize(static_cast<size_t>(std::max(0, len)));
                    MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char*>(ssid.ucSSID),
                                        static_cast<int>(ssid.uSSIDLength), s.ssid.data(), len);
                    WlanFreeMemory(attrs);
                    break;
                }
            }
            WlanFreeMemory(list);
        }
    }

    state.Publish(std::move(s), notify_);
}

} // namespace loom::sys
