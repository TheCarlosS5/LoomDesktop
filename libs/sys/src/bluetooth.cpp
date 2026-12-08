#include "loom/sys/bluetooth.h"
#include "loom/core/log.h"

#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>

#include <mmdeviceapi.h>
#include <devicetopology.h>
#include <propkey.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>

#include <algorithm>
#include <cwctype>
#include <map>
#include <set>

namespace loom::sys {

using Microsoft::WRL::ComPtr;
using winrt::Windows::Devices::Enumeration::DeviceInformation;
using winrt::Windows::Devices::Enumeration::DeviceInformationKind;
using winrt::Windows::Devices::Enumeration::DeviceInformationUpdate;
using winrt::Windows::Devices::Enumeration::DeviceWatcher;

namespace {

// The Bluetooth audio driver's one-shot connect/disconnect requests (KSPROPSETID_BtAudio in
// ksmedia.h): what Windows' own quick settings send to connect paired headphones.
struct KsProp {
    GUID set;
    ULONG id;
    ULONG flags;
};
MIDL_INTERFACE("28F54685-06FD-11D2-B27A-00A0C9223196")
IKsControlLite : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE KsProperty(KsProp* property, ULONG length, void* data, ULONG data_length, ULONG* returned) = 0;
    virtual HRESULT STDMETHODCALLTYPE KsMethod(KsProp* method, ULONG length, void* data, ULONG data_length, ULONG* returned) = 0;
    virtual HRESULT STDMETHODCALLTYPE KsEvent(KsProp* event, ULONG length, void* data, ULONG data_length, ULONG* returned) = 0;
};
constexpr GUID kKsBtAudio = {0x7fa06c40, 0xb8f6, 0x4c7e, {0x85, 0x56, 0xe8, 0xc3, 0x3a, 0x12, 0xe5, 0x4d}};
constexpr ULONG kOneShotReconnect = 0;
constexpr ULONG kOneShotDisconnect = 1;
constexpr ULONG kKsGet = 1;

constexpr const wchar_t* kPropConnected = L"System.Devices.Aep.IsConnected";
constexpr const wchar_t* kPropAddress = L"System.Devices.Aep.DeviceAddress";
constexpr const wchar_t* kPropMajor = L"System.Devices.Aep.Bluetooth.Cod.Major";

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

/// One Bluetooth audio endpoint's driver filter.
struct AudioFilter {
    std::wstring filter_id;     // lower case device-topology id (carries the address for A2DP)
    std::wstring endpoint_name; // lower case "Headphones (WH-1000XM4)"
    ComPtr<IMMDevice> filter;
};

std::vector<AudioFilter> BluetoothAudioFilters() {
    std::vector<AudioFilter> out;
    ComPtr<IMMDeviceEnumerator> en;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&en)))) return out;
    ComPtr<IMMDeviceCollection> all;
    if (FAILED(en->EnumAudioEndpoints(eAll, DEVICE_STATE_ACTIVE | DEVICE_STATE_UNPLUGGED, &all))) return out;
    UINT count = 0;
    all->GetCount(&count);
    std::set<std::wstring> seen;
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> endpoint;
        ComPtr<IDeviceTopology> topology, filter_topology;
        ComPtr<IConnector> connector, connected;
        ComPtr<IPart> part;
        if (FAILED(all->Item(i, &endpoint)) ||
            FAILED(endpoint->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(topology.GetAddressOf()))) ||
            FAILED(topology->GetConnector(0, &connector)) || FAILED(connector->GetConnectedTo(&connected)) ||
            FAILED(connected.As(&part)) || FAILED(part->GetTopologyObject(&filter_topology))) {
            continue;
        }
        LPWSTR raw = nullptr;
        if (FAILED(filter_topology->GetDeviceId(&raw)) || !raw) continue;
        const std::wstring original = raw;
        const std::wstring id = Lower(original);
        CoTaskMemFree(raw);
        if (id.find(L"bthenum") == std::wstring::npos && id.find(L"bthhfenum") == std::wstring::npos) continue;
        AudioFilter f;
        f.filter_id = id;
        ComPtr<IPropertyStore> store;
        if (SUCCEEDED(endpoint->OpenPropertyStore(STGM_READ, &store))) {
            PROPVARIANT v;
            PropVariantInit(&v);
            if (SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &v)) && v.vt == VT_LPWSTR) f.endpoint_name = Lower(v.pwszVal);
            PropVariantClear(&v);
        }
        if (FAILED(en->GetDevice(original.c_str(), &f.filter))) continue;
        if (!seen.insert(id).second) continue;
        out.push_back(std::move(f));
    }
    return out;
}

bool Matches(const AudioFilter& f, const BluetoothDevice& d) {
    if (!d.address.empty() && f.filter_id.find(Lower(d.address)) != std::wstring::npos) return true;
    const std::wstring name = Lower(d.name);
    return name.size() >= 3 && f.endpoint_name.find(name) != std::wstring::npos;
}

BluetoothKind KindFromMajor(uint32_t major) {
    switch (major) {
        case 1: return BluetoothKind::Computer;
        case 2: return BluetoothKind::Phone;
        case 4: return BluetoothKind::Audio;
        case 5: return BluetoothKind::Input;
        case 7: return BluetoothKind::Wearable;
        default: return BluetoothKind::Other;
    }
}

} // namespace

struct BluetoothService::Impl {
    ServiceThread* thread = nullptr;
    HWND notify = nullptr;
    BluetoothService* owner = nullptr;
    struct Watcher {
        DeviceWatcher watcher{nullptr};
        bool low_energy = false;
        winrt::event_token added{}, updated{}, removed{}, completed{};
    };
    std::vector<Watcher> watchers;
    std::map<std::wstring, std::pair<DeviceInformation, bool>> devices;  // id -> (info, low energy)
    int completed = 0;
    std::wstring busy;

    BluetoothDevice Describe(const DeviceInformation& info, bool le) const {
        BluetoothDevice d;
        d.id = std::wstring(info.Id());
        d.name = std::wstring(info.Name());
        d.low_energy = le;
        const auto props = info.Properties();
        try {
            if (props.HasKey(kPropConnected)) d.connected = winrt::unbox_value_or<bool>(props.Lookup(kPropConnected), false);
            if (props.HasKey(kPropAddress)) {
                for (wchar_t c : std::wstring(winrt::unbox_value_or<winrt::hstring>(props.Lookup(kPropAddress), L""))) {
                    if (std::iswxdigit(c)) d.address += static_cast<wchar_t>(std::towupper(c));
                }
            }
            if (props.HasKey(kPropMajor)) d.kind = KindFromMajor(winrt::unbox_value_or<uint32_t>(props.Lookup(kPropMajor), 0u));
        } catch (...) {
        }
        return d;
    }

    void Publish() {
        BluetoothListState s;
        s.loaded = completed >= static_cast<int>(watchers.size());
        s.busy = busy;
        const std::vector<AudioFilter> filters = BluetoothAudioFilters();
        std::set<std::wstring> names;
        for (const auto& [id, entry] : devices) {
            BluetoothDevice d = Describe(entry.first, entry.second);
            if (d.name.empty()) continue;
            for (const AudioFilter& f : filters) d.can_connect = d.can_connect || Matches(f, d);
            if (d.can_connect) d.kind = BluetoothKind::Audio;
            s.devices.push_back(std::move(d));
        }
        // A dual-mode device is paired twice (classic + LE): keep one row, the more useful.
        std::stable_sort(s.devices.begin(), s.devices.end(), [](const BluetoothDevice& a, const BluetoothDevice& b) {
            if (a.connected != b.connected) return a.connected;
            if (a.can_connect != b.can_connect) return a.can_connect;
            return a.name < b.name;
        });
        std::vector<BluetoothDevice> unique;
        for (auto& d : s.devices) {
            if (names.insert(d.name).second) unique.push_back(std::move(d));
            else if (d.connected) {
                for (auto& u : unique) if (u.name == d.name) u.connected = true;
            }
        }
        s.devices = std::move(unique);
        owner->state.Publish(std::move(s), notify);
    }

    void StartWatchers() {
        if (!watchers.empty()) return;
        try {
            const winrt::Windows::Foundation::Collections::IVector<winrt::hstring> props{
                winrt::single_threaded_vector<winrt::hstring>({kPropConnected, kPropAddress, kPropMajor})};
            const std::pair<winrt::hstring, bool> selectors[] = {
                {winrt::Windows::Devices::Bluetooth::BluetoothDevice::GetDeviceSelectorFromPairingState(true), false},
                {winrt::Windows::Devices::Bluetooth::BluetoothLEDevice::GetDeviceSelectorFromPairingState(true), true},
            };
            for (const auto& [aqs, le] : selectors) {
                Watcher w;
                w.low_energy = le;
                w.watcher = DeviceInformation::CreateWatcher(aqs, props, DeviceInformationKind::AssociationEndpoint);
                w.added = w.watcher.Added([this, le](auto&&, const DeviceInformation& info) {
                    thread->Post([this, info, le] {
                        devices.insert_or_assign(std::wstring(info.Id()), std::make_pair(info, le));
                        if (completed >= static_cast<int>(watchers.size())) Publish();
                    });
                });
                w.updated = w.watcher.Updated([this](auto&&, const DeviceInformationUpdate& update) {
                    thread->Post([this, update] {
                        const auto it = devices.find(std::wstring(update.Id()));
                        if (it == devices.end()) return;
                        try {
                            it->second.first.Update(update);
                        } catch (...) {
                        }
                        if (busy == it->first) busy.clear();
                        Publish();
                    });
                });
                w.removed = w.watcher.Removed([this](auto&&, const DeviceInformationUpdate& update) {
                    thread->Post([this, id = std::wstring(update.Id())] {
                        devices.erase(id);
                        Publish();
                    });
                });
                w.completed = w.watcher.EnumerationCompleted([this](auto&&, auto&&) {
                    thread->Post([this] {
                        ++completed;
                        Publish();
                    });
                });
                watchers.push_back(std::move(w));
            }
            for (auto& w : watchers) w.watcher.Start();
        } catch (const winrt::hresult_error& e) {
            loom::core::LogWarn(L"Bluetooth watcher failed: " + std::wstring(e.message()));
            completed = static_cast<int>(watchers.size());
            Publish();
        }
    }

    void StopWatchers() {
        for (auto& w : watchers) {
            try {
                w.watcher.Added(w.added);
                w.watcher.Updated(w.updated);
                w.watcher.Removed(w.removed);
                w.watcher.EnumerationCompleted(w.completed);
                w.watcher.Stop();
            } catch (...) {
            }
        }
        watchers.clear();
        devices.clear();
    }

    void Connect(const std::wstring& id, bool connect) {
        const auto it = devices.find(id);
        if (it == devices.end()) return;
        const BluetoothDevice d = Describe(it->second.first, it->second.second);
        bool sent = false;
        for (const AudioFilter& f : BluetoothAudioFilters()) {
            if (!Matches(f, d)) continue;
            ComPtr<IKsControlLite> ks;
            if (FAILED(f.filter->Activate(__uuidof(IKsControlLite), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(ks.GetAddressOf())))) {
                continue;
            }
            KsProp prop{kKsBtAudio, connect ? kOneShotReconnect : kOneShotDisconnect, kKsGet};
            ULONG returned = 0;
            const HRESULT hr = ks->KsProperty(&prop, sizeof(prop), nullptr, 0, &returned);
            sent = sent || SUCCEEDED(hr);
        }
        if (!sent) loom::core::LogWarn(L"Bluetooth: no audio driver answered for " + d.name);
        busy = sent ? id : std::wstring();
        Publish();
    }
};

BluetoothService::BluetoothService() : impl_(std::make_unique<Impl>()) {
    impl_->owner = this;
}

BluetoothService::~BluetoothService() = default;

void BluetoothService::Start(ServiceThread& thread, HWND notify) {
    impl_->thread = &thread;
    impl_->notify = notify;
    thread.Post([impl = impl_.get()] { impl->thread->AtStop([impl] { impl->StopWatchers(); }); });
}

void BluetoothService::Watch(bool on) {
    if (!impl_->thread) return;
    impl_->thread->Post([impl = impl_.get(), on] {
        if (on) {
            if (impl->watchers.empty()) impl->StartWatchers();
            else impl->Publish();
        }
    });
}

void BluetoothService::Connect(const std::wstring& id, bool connect) {
    if (impl_->thread) impl_->thread->Post([impl = impl_.get(), id, connect] { impl->Connect(id, connect); });
}

} // namespace loom::sys
