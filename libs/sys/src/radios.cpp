#include "loom/sys/radios.h"
#include "loom/core/log.h"

#include <winrt/Windows.Devices.Radios.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <vector>

namespace loom::sys {

using winrt::Windows::Devices::Radios::Radio;
using winrt::Windows::Devices::Radios::RadioAccessStatus;
using winrt::Windows::Devices::Radios::RadioKind;
using SwitchState = winrt::Windows::Devices::Radios::RadioState;  // ours is loom::sys::RadioState

struct RadioService::Impl {
    ServiceThread* thread = nullptr;
    HWND notify = nullptr;
    RadioService* owner = nullptr;
    std::vector<std::pair<Radio, winrt::event_token>> radios;

    void Refresh() {
        RadioState s;
        for (auto& [radio, token] : radios) {
            try {
                const bool on = radio.State() == SwitchState::On;
                if (radio.Kind() == RadioKind::WiFi) {
                    s.wifi_present = true;
                    s.wifi_on = s.wifi_on || on;
                } else if (radio.Kind() == RadioKind::Bluetooth) {
                    s.bluetooth_present = true;
                    s.bluetooth_on = s.bluetooth_on || on;
                }
            } catch (...) {
            }
        }
        owner->state.Publish(s, notify);
    }

    void Toggle(RadioKind kind) {
        for (auto& [radio, token] : radios) {
            try {
                if (radio.Kind() != kind) continue;
                const auto next = radio.State() == SwitchState::On ? SwitchState::Off : SwitchState::On;
                const auto result = radio.SetStateAsync(next).get();
                if (result != RadioAccessStatus::Allowed) loom::core::LogWarn(L"Radio change not allowed");
            } catch (const winrt::hresult_error& e) {
                loom::core::LogWarn(L"Radio toggle failed: " + std::wstring(e.message()));
            }
        }
        Refresh();
    }
};

RadioService::RadioService() : impl_(std::make_unique<Impl>()) {
    impl_->owner = this;
}

RadioService::~RadioService() = default;

void RadioService::Start(ServiceThread& thread, HWND notify) {
    impl_->thread = &thread;
    impl_->notify = notify;
    thread.Post([impl = impl_.get()] {
        impl->thread->AtStop([impl] {
            for (auto& [radio, token] : impl->radios) {
                try {
                    radio.StateChanged(token);
                } catch (...) {
                }
            }
            impl->radios.clear();
        });
        try {
            if (Radio::RequestAccessAsync().get() != RadioAccessStatus::Allowed) {
                loom::core::LogWarn(L"Radio access denied");
            }
            for (const Radio& radio : Radio::GetRadiosAsync().get()) {
                const auto kind = radio.Kind();
                if (kind != RadioKind::WiFi && kind != RadioKind::Bluetooth) continue;
                auto token = radio.StateChanged([impl](auto&&, auto&&) {
                    impl->thread->Post([impl] { impl->Refresh(); });
                });
                impl->radios.emplace_back(radio, token);
            }
        } catch (const winrt::hresult_error& e) {
            loom::core::LogWarn(L"Radios unavailable: " + std::wstring(e.message()));
        }
        impl->Refresh();
    });
}

void RadioService::ToggleWifi() {
    impl_->thread->Post([impl = impl_.get()] { impl->Toggle(RadioKind::WiFi); });
}

void RadioService::ToggleBluetooth() {
    impl_->thread->Post([impl = impl_.get()] { impl->Toggle(RadioKind::Bluetooth); });
}

} // namespace loom::sys
