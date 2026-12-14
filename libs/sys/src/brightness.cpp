#include "loom/sys/brightness.h"
#include "loom/core/log.h"

#include <oleauto.h>
#include <highlevelmonitorconfigurationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <physicalmonitorenumerationapi.h>
#include <wbemidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace loom::sys {

using Microsoft::WRL::ComPtr;

namespace {

struct Bstr {
    BSTR value;
    explicit Bstr(const wchar_t* text) : value(SysAllocString(text)) {}
    ~Bstr() { SysFreeString(value); }
    operator BSTR() const { return value; }
};

/// Built-in panel through WMI (laptops, tablets).
class WmiBacklight {
public:
    bool Open() {
        ComPtr<IWbemLocator> locator;
        if (FAILED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&locator))) ||
            FAILED(locator->ConnectServer(Bstr(L"ROOT\\WMI"), nullptr, nullptr, nullptr, 0, nullptr, nullptr, &service_)) ||
            FAILED(CoSetProxyBlanket(service_.Get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
                                     RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE))) {
            service_.Reset();
            return false;
        }
        return Read() >= 0;
    }

    /// 0..100, or -1 without a WMI-controllable panel.
    int Read() {
        ComPtr<IWbemClassObject> obj = First(L"SELECT CurrentBrightness FROM WmiMonitorBrightness WHERE Active=TRUE");
        if (!obj) return -1;
        VARIANT v;
        VariantInit(&v);
        int out = -1;
        if (SUCCEEDED(obj->Get(L"CurrentBrightness", 0, &v, nullptr, nullptr)) &&
            SUCCEEDED(VariantChangeType(&v, &v, 0, VT_I4))) {
            out = v.lVal;
        }
        VariantClear(&v);
        return out;
    }

    bool Write(int percent) {
        ComPtr<IWbemClassObject> methods = First(L"SELECT * FROM WmiMonitorBrightnessMethods WHERE Active=TRUE");
        if (!methods) return false;
        VARIANT path;
        VariantInit(&path);
        if (FAILED(methods->Get(L"__PATH", 0, &path, nullptr, nullptr)) || path.vt != VT_BSTR) {
            VariantClear(&path);
            return false;
        }
        ComPtr<IWbemClassObject> cls, in_def, in, out;
        bool ok = SUCCEEDED(service_->GetObject(Bstr(L"WmiMonitorBrightnessMethods"), 0, nullptr, &cls, nullptr)) &&
                  SUCCEEDED(cls->GetMethod(L"WmiSetBrightness", 0, &in_def, nullptr)) &&
                  SUCCEEDED(in_def->SpawnInstance(0, &in));
        if (ok) {
            VARIANT timeout, level;
            VariantInit(&timeout);
            VariantInit(&level);
            timeout.vt = VT_I4;
            timeout.lVal = 0;
            level.vt = VT_UI1;
            level.bVal = static_cast<BYTE>(std::clamp(percent, 0, 100));
            ok = SUCCEEDED(in->Put(L"Timeout", 0, &timeout, 0)) && SUCCEEDED(in->Put(L"Brightness", 0, &level, 0)) &&
                 SUCCEEDED(service_->ExecMethod(path.bstrVal, Bstr(L"WmiSetBrightness"), 0, nullptr, in.Get(), &out, nullptr));
        }
        VariantClear(&path);
        return ok;
    }

private:
    ComPtr<IWbemClassObject> First(const wchar_t* query) {
        ComPtr<IEnumWbemClassObject> e;
        ComPtr<IWbemClassObject> obj;
        ULONG got = 0;
        if (!service_ ||
            FAILED(service_->ExecQuery(Bstr(L"WQL"), Bstr(query), WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
                                       nullptr, &e)) ||
            e->Next(2000, 1, &obj, &got) != S_OK || !got) {
            return nullptr;
        }
        return obj;
    }
    ComPtr<IWbemServices> service_;
};

/// External monitor of the primary display through DDC/CI (VCP 0x10).
class DdcMonitor {
public:
    ~DdcMonitor() {
        if (!monitors_.empty()) DestroyPhysicalMonitors(static_cast<DWORD>(monitors_.size()), monitors_.data());
    }
    bool Open() {
        HMONITOR primary = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
        DWORD count = 0;
        if (!GetNumberOfPhysicalMonitorsFromHMONITOR(primary, &count) || count == 0 || count > 8) return false;
        monitors_.resize(count);
        if (!GetPhysicalMonitorsFromHMONITOR(primary, count, monitors_.data())) {
            monitors_.clear();
            return false;
        }
        return Read() >= 0.0f;
    }
    float Read() {
        if (monitors_.empty()) return -1.0f;
        HANDLE h = monitors_[0].hPhysicalMonitor;
        DWORD min = 0, cur = 0, max = 0;
        high_level_ = GetMonitorBrightness(h, &min, &cur, &max) != FALSE;
        if (!high_level_) {
            MC_VCP_CODE_TYPE type{};
            if (!GetVCPFeatureAndVCPFeatureReply(h, 0x10, &type, &cur, &max)) return -1.0f;
            min = 0;
        }
        if (max <= min) return -1.0f;
        min_ = min;
        max_ = max;
        return static_cast<float>(cur - min) / static_cast<float>(max - min);
    }
    bool Write(float value) {
        if (monitors_.empty() || max_ <= min_) return false;
        HANDLE h = monitors_[0].hPhysicalMonitor;
        const DWORD raw = min_ + static_cast<DWORD>(std::lround(std::clamp(value, 0.0f, 1.0f) * (max_ - min_)));
        return high_level_ ? SetMonitorBrightness(h, raw) != FALSE : SetVCPFeature(h, 0x10, raw) != FALSE;
    }

private:
    std::vector<PHYSICAL_MONITOR> monitors_;
    DWORD min_ = 0, max_ = 0;
    bool high_level_ = false;
};

} // namespace

// Keep driver-facing state alive if a slow DDC/CI operation finishes after Stop.
struct BrightnessService::Worker {
    void Run();
    void Publish(BrightnessState value) {
        std::lock_guard lock(mutex_);
        if (!stop_) state.Publish(value, notify_);
    }
    loom::core::StateMailbox<BrightnessState> state;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stop_ = false;
    bool refresh_ = false;
    float pending_ = -1.0f;
    float step_ = 0.0f;
    HWND notify_ = nullptr;
};

std::optional<BrightnessState> BrightnessService::Consume() {
    return worker_ ? worker_->state.Consume() : std::nullopt;
}

BrightnessService::~BrightnessService() {
    Stop();
}

void BrightnessService::Start(HWND notify) {
    if (thread_.joinable()) return;
    worker_ = std::make_shared<Worker>();
    worker_->notify_ = notify;
    thread_ = std::thread([worker = worker_] { worker->Run(); });
}

void BrightnessService::Stop() {
    if (!thread_.joinable()) return;
    {
        std::lock_guard lock(worker_->mutex_);
        worker_->stop_ = true;
    }
    worker_->wake_.notify_all();
    // A DDC/CI call stuck in a driver must not hang shutdown.
    if (WaitForSingleObject(thread_.native_handle(), 3000) == WAIT_OBJECT_0) thread_.join();
    else thread_.detach();
}

void BrightnessService::Refresh() {
    if (!worker_) return;
    {
        std::lock_guard lock(worker_->mutex_);
        worker_->refresh_ = true;
    }
    worker_->wake_.notify_all();
}

void BrightnessService::Set(float value) {
    if (!worker_) return;
    {
        std::lock_guard lock(worker_->mutex_);
        worker_->pending_ = std::clamp(value, 0.0f, 1.0f);
        worker_->step_ = 0.0f;
    }
    worker_->wake_.notify_all();
}

void BrightnessService::Step(float delta) {
    if (!worker_) return;
    {
        std::lock_guard lock(worker_->mutex_);
        worker_->step_ += delta;
    }
    worker_->wake_.notify_all();
}

void BrightnessService::Worker::Run() {
    SetThreadDescription(GetCurrentThread(), L"loom-brightness");
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        WmiBacklight wmi;
        DdcMonitor ddc;
        const bool has_wmi = wmi.Open();
        const bool has_ddc = !has_wmi && ddc.Open();
        float current = has_wmi ? wmi.Read() / 100.0f : has_ddc ? ddc.Read() : 0.0f;
        Publish(BrightnessState{has_wmi || has_ddc, current});
        loom::core::LogInfo(has_wmi ? L"Brightness: built-in panel (WMI)"
                            : has_ddc ? L"Brightness: external monitor (DDC/CI)"
                                      : L"Brightness: not controllable");

        for (;;) {
            float target = -1.0f, step = 0.0f;
            bool refresh = false;
            {
                std::unique_lock lock(mutex_);
                wake_.wait(lock, [&] { return stop_ || refresh_ || pending_ >= 0.0f || step_ != 0.0f; });
                if (stop_) break;
                target = pending_;
                step = step_;
                refresh = refresh_;
                pending_ = -1.0f;
                step_ = 0.0f;
                refresh_ = false;
            }
            if (!has_wmi && !has_ddc) continue;
            if (refresh) {
                const float read = has_wmi ? wmi.Read() / 100.0f : ddc.Read();
                if (read >= 0.0f) current = read;
            }
            if (step != 0.0f) target = std::clamp(current + step, 0.0f, 1.0f);
            if (target >= 0.0f) {
                const bool ok = has_wmi ? wmi.Write(static_cast<int>(std::lround(target * 100.0f))) : ddc.Write(target);
                if (ok) current = target;
                // DDC/CI monitors need a breather between writes.
                if (has_ddc) Sleep(50);
            }
            Publish(BrightnessState{true, current});
        }
    }
    CoUninitialize();
}

} // namespace loom::sys
