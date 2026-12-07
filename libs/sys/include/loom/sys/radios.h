#pragma once

#include "loom/core/event_bus.h"
#include "loom/sys/service_thread.h"

#include <windows.h>

#include <memory>

namespace loom::sys {

struct RadioState {
    bool wifi_present = false;
    bool wifi_on = false;
    bool bluetooth_present = false;
    bool bluetooth_on = false;
};

/// Wi-Fi and Bluetooth radios through Windows.Devices.Radios (the same switches as Windows'
/// quick settings), with StateChanged events instead of polling.
class RadioService {
public:
    RadioService();
    ~RadioService();

    void Start(ServiceThread& thread, HWND notify);
    void ToggleWifi();
    void ToggleBluetooth();

    loom::core::StateMailbox<RadioState> state;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::sys
