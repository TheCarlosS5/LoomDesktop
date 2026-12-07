#include "loom/sys/audio.h"
#include "loom/core/log.h"

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>

namespace loom::sys {

using Microsoft::WRL::ComPtr;

namespace {

/// Both callbacks only queue a re-read on the service thread.
class Notifier final : public IAudioEndpointVolumeCallback, public IMMNotificationClient {
public:
    explicit Notifier(ServiceThread* thread, std::function<void()> refresh, std::function<void()> rebind)
        : thread_(thread), refresh_(std::move(refresh)), rebind_(std::move(rebind)) {}

    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG left = --refs_;
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IAudioEndpointVolumeCallback)) {
            *out = static_cast<IAudioEndpointVolumeCallback*>(this);
        } else if (iid == __uuidof(IMMNotificationClient)) {
            *out = static_cast<IMMNotificationClient*>(this);
        } else {
            *out = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA) override {
        thread_->Post(refresh_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole role, LPCWSTR) override {
        if (role == eMultimedia) thread_->Post(rebind_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override {
        thread_->Post(rebind_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

private:
    std::atomic<ULONG> refs_{1};
    ServiceThread* thread_;
    std::function<void()> refresh_;
    std::function<void()> rebind_;
};

} // namespace

struct AudioService::Impl {
    ServiceThread* thread = nullptr;
    HWND notify = nullptr;
    AudioService* owner = nullptr;
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IAudioEndpointVolume> output;
    ComPtr<IAudioEndpointVolume> input;
    ComPtr<Notifier> notifier;

    ComPtr<IAudioEndpointVolume> Open(EDataFlow flow) {
        ComPtr<IMMDevice> device;
        ComPtr<IAudioEndpointVolume> volume;
        if (enumerator && SUCCEEDED(enumerator->GetDefaultAudioEndpoint(flow, eMultimedia, &device))) {
            device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &volume);
        }
        if (volume && notifier) volume->RegisterControlChangeNotify(notifier.Get());
        return volume;
    }

    void Rebind() {
        if (output && notifier) output->UnregisterControlChangeNotify(notifier.Get());
        if (input && notifier) input->UnregisterControlChangeNotify(notifier.Get());
        output = Open(eRender);
        input = Open(eCapture);
        Refresh();
    }

    void Refresh() {
        AudioState s;
        if (output) {
            BOOL mute = FALSE;
            s.has_output = SUCCEEDED(output->GetMasterVolumeLevelScalar(&s.volume)) &&
                           SUCCEEDED(output->GetMute(&mute));
            s.muted = mute != FALSE;
        }
        if (input) {
            BOOL mute = FALSE;
            s.has_input = SUCCEEDED(input->GetMute(&mute));
            s.mic_muted = mute != FALSE;
        }
        owner->state.Publish(s, notify);
    }
};

AudioService::AudioService() : impl_(std::make_unique<Impl>()) {
    impl_->owner = this;
}

AudioService::~AudioService() = default;

void AudioService::Start(ServiceThread& thread, HWND notify) {
    impl_->thread = &thread;
    impl_->notify = notify;
    thread.Post([impl = impl_.get()] {
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&impl->enumerator)))) {
            loom::core::LogWarn(L"Core Audio unavailable");
            impl->Refresh();
            return;
        }
        impl->thread->AtStop([impl] {
            if (impl->output && impl->notifier) impl->output->UnregisterControlChangeNotify(impl->notifier.Get());
            if (impl->input && impl->notifier) impl->input->UnregisterControlChangeNotify(impl->notifier.Get());
            if (impl->enumerator && impl->notifier) impl->enumerator->UnregisterEndpointNotificationCallback(impl->notifier.Get());
            impl->output.Reset();
            impl->input.Reset();
            impl->enumerator.Reset();
            impl->notifier.Reset();
        });
        impl->notifier.Attach(new Notifier(impl->thread, [impl] { impl->Refresh(); }, [impl] { impl->Rebind(); }));
        impl->enumerator->RegisterEndpointNotificationCallback(impl->notifier.Get());
        impl->Rebind();
    });
}

void AudioService::StepVolume(float delta) {
    impl_->thread->Post([impl = impl_.get(), delta] {
        if (!impl->output) return;
        float v = 0.0f;
        impl->output->GetMasterVolumeLevelScalar(&v);
        impl->output->SetMasterVolumeLevelScalar(std::clamp(v + delta, 0.0f, 1.0f), nullptr);
        if (delta > 0.0f) impl->output->SetMute(FALSE, nullptr);
    });
}

void AudioService::ToggleMute() {
    impl_->thread->Post([impl = impl_.get()] {
        BOOL mute = FALSE;
        if (impl->output && SUCCEEDED(impl->output->GetMute(&mute))) impl->output->SetMute(!mute, nullptr);
    });
}

void AudioService::ToggleMicMute() {
    impl_->thread->Post([impl = impl_.get()] {
        BOOL mute = FALSE;
        if (impl->input && SUCCEEDED(impl->input->GetMute(&mute))) impl->input->SetMute(!mute, nullptr);
    });
}

} // namespace loom::sys
