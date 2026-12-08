#pragma once

#include "loom/core/event_bus.h"
#include "loom/sys/service_thread.h"

#include <windows.h>

#include <memory>
#include <string>
#include <vector>

namespace loom::sys {

enum class BluetoothKind { Other, Audio, Phone, Computer, Input, Wearable };

struct BluetoothDevice {
    std::wstring id;        // DeviceInformation id
    std::wstring name;
    std::wstring address;   // 12 hex digits, upper case ("" when unknown)
    BluetoothKind kind = BluetoothKind::Other;
    bool connected = false;
    bool low_energy = false;
    /// Windows can connect/disconnect it on request (audio devices: headphones, speakers).
    bool can_connect = false;
};

struct BluetoothListState {
    bool loaded = false;
    std::wstring busy;      // id being connected/disconnected
    std::vector<BluetoothDevice> devices;  // paired devices, connected first
};

/// Paired Bluetooth devices (classic and LE) through Windows.Devices.Enumeration, watched
/// live. Audio devices connect and disconnect the way Windows' quick settings do it: a
/// one-shot reconnect/disconnect request to the device's Bluetooth audio driver.
class BluetoothService {
public:
    BluetoothService();
    ~BluetoothService();

    void Start(ServiceThread& thread, HWND notify);
    /// Starts watching (call when the list is shown) / stops (when hidden).
    void Watch(bool on);
    void Connect(const std::wstring& id, bool connect);

    loom::core::StateMailbox<BluetoothListState> state;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::sys
