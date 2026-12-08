#include "loom/sys/wifi.h"
#include "loom/core/log.h"

#include <wlanapi.h>

#include <algorithm>
#include <map>

namespace loom::sys {

namespace {

std::wstring SsidText(const DOT11_SSID& ssid) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char*>(ssid.ucSSID), static_cast<int>(ssid.uSSIDLength),
                                      nullptr, 0);
    std::wstring out(static_cast<size_t>(std::max(0, n)), L'\0');
    if (n > 0) {
        MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char*>(ssid.ucSSID), static_cast<int>(ssid.uSSIDLength), out.data(), n);
    }
    return out;
}

std::string Utf8(const std::wstring& s) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(std::max(0, n)), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring XmlEscape(const std::wstring& s) {
    std::wstring out;
    for (wchar_t c : s) {
        switch (c) {
            case L'&': out += L"&amp;"; break;
            case L'<': out += L"&lt;"; break;
            case L'>': out += L"&gt;"; break;
            case L'"': out += L"&quot;"; break;
            case L'\'': out += L"&apos;"; break;
            default: out += c; break;
        }
    }
    return out;
}

/// A profile like the one Windows writes when you join from its flyout (connect automatically).
std::wstring BuildProfile(const std::wstring& ssid, DOT11_AUTH_ALGORITHM auth, DOT11_CIPHER_ALGORITHM cipher,
                          const std::wstring& password) {
    const std::string bytes = Utf8(ssid);
    static const char* hex = "0123456789ABCDEF";
    std::wstring hex_ssid;
    for (unsigned char b : bytes) {
        hex_ssid += static_cast<wchar_t>(hex[b >> 4]);
        hex_ssid += static_cast<wchar_t>(hex[b & 15]);
    }
    const wchar_t* authentication = L"open";
    switch (auth) {
        case DOT11_AUTH_ALGO_RSNA_PSK: authentication = L"WPA2PSK"; break;
        case DOT11_AUTH_ALGO_WPA_PSK: authentication = L"WPAPSK"; break;
        case DOT11_AUTH_ALGO_WPA3_SAE: authentication = L"WPA3SAE"; break;
        default: break;
    }
    const bool open = auth == DOT11_AUTH_ALGO_80211_OPEN && cipher == DOT11_CIPHER_ALGO_NONE;
    const wchar_t* encryption = open ? L"none" : cipher == DOT11_CIPHER_ALGO_TKIP ? L"TKIP" : L"AES";
    std::wstring xml = L"<?xml version=\"1.0\"?>"
                       L"<WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">"
                       L"<name>" + XmlEscape(ssid) + L"</name>"
                       L"<SSIDConfig><SSID><hex>" + hex_ssid + L"</hex><name>" + XmlEscape(ssid) + L"</name></SSID></SSIDConfig>"
                       L"<connectionType>ESS</connectionType><connectionMode>auto</connectionMode>"
                       L"<MSM><security><authEncryption><authentication>" + authentication +
                       L"</authentication><encryption>" + encryption + L"</encryption><useOneX>false</useOneX></authEncryption>";
    if (!open) {
        xml += L"<sharedKey><keyType>passPhrase</keyType><protected>false</protected><keyMaterial>" + XmlEscape(password) +
               L"</keyMaterial></sharedKey>";
    }
    xml += L"</security></MSM></WLANProfile>";
    return xml;
}

} // namespace

struct WifiService::Impl {
    ServiceThread* thread = nullptr;
    HWND notify = nullptr;
    WifiService* owner = nullptr;
    HANDLE client = nullptr;
    GUID iface{};
    bool has_iface = false;
    bool scanning = false;
    std::wstring connecting;
    std::wstring failed;
    std::wstring created_profile;  // made by Connect: deleted again if the join fails

    static void WINAPI OnNotify(PWLAN_NOTIFICATION_DATA data, PVOID context) {
        auto* self = static_cast<Impl*>(context);
        if (!data || data->NotificationSource != WLAN_NOTIFICATION_SOURCE_ACM) return;
        const DWORD code = data->NotificationCode;
        DWORD reason = WLAN_REASON_CODE_SUCCESS;
        std::wstring ssid;
        if ((code == wlan_notification_acm_connection_complete || code == wlan_notification_acm_connection_attempt_fail) && data->pData &&
            data->dwDataSize >= sizeof(WLAN_CONNECTION_NOTIFICATION_DATA)) {
            const auto* c = static_cast<const WLAN_CONNECTION_NOTIFICATION_DATA*>(data->pData);
            reason = c->wlanReasonCode;
            ssid = SsidText(c->dot11Ssid);
        }
        // Runs on a Native Wifi thread: only hand the work over.
        self->thread->Post([self, code, reason, ssid] {
            switch (code) {
                case wlan_notification_acm_scan_complete:
                case wlan_notification_acm_scan_fail:
                    self->scanning = false;
                    break;
                case wlan_notification_acm_connection_complete:
                case wlan_notification_acm_connection_attempt_fail:
                    if (!ssid.empty() && ssid == self->connecting) {
                        self->connecting.clear();
                        if (reason != WLAN_REASON_CODE_SUCCESS) {
                            self->failed = ssid;
                            // A wrong password must not stay saved.
                            if (self->created_profile == ssid && self->client && self->has_iface) {
                                WlanDeleteProfile(self->client, &self->iface, ssid.c_str(), nullptr);
                            }
                        }
                        self->created_profile.clear();
                    }
                    break;
                case wlan_notification_acm_disconnected:
                case wlan_notification_acm_network_available:
                case wlan_notification_acm_network_not_available:
                case wlan_notification_acm_interface_arrival:
                case wlan_notification_acm_interface_removal:
                    break;
                default:
                    return;
            }
            self->Refresh();
        });
    }

    bool Open() {
        if (client) return has_iface;
        DWORD version = 0;
        if (WlanOpenHandle(2, nullptr, &version, &client) != ERROR_SUCCESS) {
            client = nullptr;
            return false;
        }
        WlanRegisterNotification(client, WLAN_NOTIFICATION_SOURCE_ACM, TRUE, &Impl::OnNotify, this, nullptr, nullptr);
        return PickInterface();
    }

    bool PickInterface() {
        has_iface = false;
        PWLAN_INTERFACE_INFO_LIST list = nullptr;
        if (WlanEnumInterfaces(client, nullptr, &list) == ERROR_SUCCESS && list) {
            for (DWORD i = 0; i < list->dwNumberOfItems; ++i) {
                // Prefer the adapter that is connected; else the first one.
                if (!has_iface || list->InterfaceInfo[i].isState == wlan_interface_state_connected) {
                    iface = list->InterfaceInfo[i].InterfaceGuid;
                    has_iface = true;
                }
            }
            WlanFreeMemory(list);
        }
        return has_iface;
    }

    void Close() {
        if (!client) return;
        WlanRegisterNotification(client, WLAN_NOTIFICATION_SOURCE_NONE, TRUE, nullptr, nullptr, nullptr, nullptr);
        WlanCloseHandle(client, nullptr);
        client = nullptr;
        has_iface = false;
    }

    /// The adapter's view of one SSID: its auth/cipher, read again when joining.
    bool Lookup(const std::wstring& ssid, WLAN_AVAILABLE_NETWORK& out) {
        PWLAN_AVAILABLE_NETWORK_LIST list = nullptr;
        if (WlanGetAvailableNetworkList(client, &iface, 0, nullptr, &list) != ERROR_SUCCESS || !list) return false;
        bool found = false;
        for (DWORD i = 0; i < list->dwNumberOfItems && !found; ++i) {
            if (SsidText(list->Network[i].dot11Ssid) == ssid) {
                out = list->Network[i];
                found = true;
            }
        }
        WlanFreeMemory(list);
        return found;
    }

    void Refresh() {
        WifiListState s;
        if (!Open() && !PickInterface()) {
            owner->state.Publish(std::move(s), notify);
            return;
        }
        s.available = true;
        s.scanning = scanning;
        s.connecting = connecting;
        s.failed = failed;
        PWLAN_AVAILABLE_NETWORK_LIST list = nullptr;
        if (WlanGetAvailableNetworkList(client, &iface, 0, nullptr, &list) == ERROR_SUCCESS && list) {
            std::map<std::wstring, WifiNetwork> by_ssid;
            for (DWORD i = 0; i < list->dwNumberOfItems; ++i) {
                const WLAN_AVAILABLE_NETWORK& n = list->Network[i];
                const std::wstring ssid = SsidText(n.dot11Ssid);
                if (ssid.empty() || n.dot11BssType != dot11_BSS_type_infrastructure) continue;
                WifiNetwork& w = by_ssid[ssid];
                w.ssid = ssid;
                w.signal = std::max(w.signal, static_cast<int>(n.wlanSignalQuality));
                w.secured = w.secured || n.bSecurityEnabled;
                w.enterprise = w.enterprise || n.dot11DefaultAuthAlgorithm == DOT11_AUTH_ALGO_RSNA ||
                               n.dot11DefaultAuthAlgorithm == DOT11_AUTH_ALGO_WPA || n.dot11DefaultAuthAlgorithm == DOT11_AUTH_ALGO_WPA3 ||
                               n.dot11DefaultAuthAlgorithm == DOT11_AUTH_ALGO_WPA3_ENT_192;
                w.saved = w.saved || (n.dwFlags & WLAN_AVAILABLE_NETWORK_HAS_PROFILE) != 0;
                w.connected = w.connected || (n.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED) != 0;
            }
            WlanFreeMemory(list);
            for (auto& [ssid, w] : by_ssid) s.networks.push_back(std::move(w));
            std::sort(s.networks.begin(), s.networks.end(), [](const WifiNetwork& a, const WifiNetwork& b) {
                if (a.connected != b.connected) return a.connected;
                if (a.saved != b.saved) return a.saved;
                return a.signal > b.signal;
            });
        }
        owner->state.Publish(std::move(s), notify);
    }

    void Scan() {
        if (!Open()) {
            Refresh();
            return;
        }
        scanning = WlanScan(client, &iface, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
        Refresh();
    }

    void Connect(const std::wstring& ssid, const std::wstring& password) {
        if (!Open()) return;
        failed.clear();
        WLAN_AVAILABLE_NETWORK net{};
        if (!Lookup(ssid, net)) {
            failed = ssid;
            Refresh();
            return;
        }
        const bool has_profile = (net.dwFlags & WLAN_AVAILABLE_NETWORK_HAS_PROFILE) != 0;
        std::wstring profile_name = has_profile ? std::wstring(net.strProfileName) : ssid;
        if (!password.empty() || (!has_profile && !net.bSecurityEnabled)) {
            const std::wstring xml = BuildProfile(ssid, net.dot11DefaultAuthAlgorithm, net.dot11DefaultCipherAlgorithm, password);
            DWORD reason = 0;
            const DWORD rc = WlanSetProfile(client, &iface, 0, xml.c_str(), nullptr, TRUE, nullptr, &reason);
            if (rc != ERROR_SUCCESS) {
                loom::core::LogWarn(L"WlanSetProfile failed: " + std::to_wstring(rc) + L"/" + std::to_wstring(reason));
                failed = ssid;
                Refresh();
                return;
            }
            if (!has_profile) created_profile = ssid;
            profile_name = ssid;
        }
        WLAN_CONNECTION_PARAMETERS params{};
        params.wlanConnectionMode = wlan_connection_mode_profile;
        params.strProfile = profile_name.c_str();
        params.dot11BssType = dot11_BSS_type_infrastructure;
        connecting = ssid;
        if (WlanConnect(client, &iface, &params, nullptr) != ERROR_SUCCESS) {
            connecting.clear();
            failed = ssid;
        }
        Refresh();
    }
};

WifiService::WifiService() : impl_(std::make_unique<Impl>()) {
    impl_->owner = this;
}

WifiService::~WifiService() = default;

void WifiService::Start(ServiceThread& thread, HWND notify) {
    impl_->thread = &thread;
    impl_->notify = notify;
    thread.Post([impl = impl_.get()] {
        impl->thread->AtStop([impl] { impl->Close(); });
    });
}

void WifiService::Scan() {
    if (impl_->thread) impl_->thread->Post([impl = impl_.get()] { impl->Scan(); });
}

void WifiService::Connect(const std::wstring& ssid, const std::wstring& password) {
    if (impl_->thread) impl_->thread->Post([impl = impl_.get(), ssid, password] { impl->Connect(ssid, password); });
}

void WifiService::Disconnect() {
    if (!impl_->thread) return;
    impl_->thread->Post([impl = impl_.get()] {
        if (impl->Open()) WlanDisconnect(impl->client, &impl->iface, nullptr);
        impl->Refresh();
    });
}

void WifiService::Forget(const std::wstring& ssid) {
    if (!impl_->thread) return;
    impl_->thread->Post([impl = impl_.get(), ssid] {
        if (impl->Open()) {
            WLAN_AVAILABLE_NETWORK net{};
            const std::wstring name = impl->Lookup(ssid, net) && (net.dwFlags & WLAN_AVAILABLE_NETWORK_HAS_PROFILE) ? net.strProfileName : ssid;
            WlanDeleteProfile(impl->client, &impl->iface, name.c_str(), nullptr);
        }
        impl->Refresh();
    });
}

} // namespace loom::sys
