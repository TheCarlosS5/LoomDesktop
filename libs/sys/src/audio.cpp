#include "loom/sys/audio.h"
#include "loom/core/log.h"

#include "loom/sys/window_utils.h"

#include <audiopolicy.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <map>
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
    HWND mixer_notify = nullptr;
    std::map<std::wstring, std::shared_ptr<const IconPixels>> mixer_icons;  // service thread only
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
            input->GetMasterVolumeLevelScalar(&s.mic_volume);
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

namespace {

/// Calls `fn(control2, simple_volume)` for each live session on the default speaker.
template <typename Fn>
void ForEachSession(IMMDeviceEnumerator* enumerator, Fn&& fn) {
    if (!enumerator) return;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioSessionManager2> manager;
    ComPtr<IAudioSessionEnumerator> sessions;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &device)) ||
        FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &manager)) ||
        FAILED(manager->GetSessionEnumerator(&sessions))) {
        return;
    }
    int count = 0;
    sessions->GetCount(&count);
    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> control;
        ComPtr<IAudioSessionControl2> control2;
        ComPtr<ISimpleAudioVolume> volume;
        if (FAILED(sessions->GetSession(i, &control)) || FAILED(control.As(&control2)) || FAILED(control.As(&volume))) continue;
        AudioSessionState state{};
        if (FAILED(control->GetState(&state)) || state == AudioSessionStateExpired) continue;
        fn(control2.Get(), volume.Get());
    }
}

std::wstring SessionId(IAudioSessionControl2* control) {
    PWSTR raw = nullptr;
    std::wstring id;
    if (SUCCEEDED(control->GetSessionInstanceIdentifier(&raw)) && raw) {
        id = raw;
        CoTaskMemFree(raw);
    }
    return id;
}

} // namespace

void AudioService::SetVolume(float value) {
    impl_->thread->Post([impl = impl_.get(), value] {
        if (!impl->output) return;
        impl->output->SetMasterVolumeLevelScalar(std::clamp(value, 0.0f, 1.0f), nullptr);
        if (value > 0.0f) impl->output->SetMute(FALSE, nullptr);
    });
}

void AudioService::SetMicVolume(float value) {
    impl_->thread->Post([impl = impl_.get(), value] {
        if (impl->input) impl->input->SetMasterVolumeLevelScalar(std::clamp(value, 0.0f, 1.0f), nullptr);
    });
}

void AudioService::RefreshMixer(HWND notify) {
    impl_->mixer_notify = notify;
    impl_->thread->Post([impl = impl_.get(), notify] {
        MixerState s;
        ForEachSession(impl->enumerator.Get(), [&](IAudioSessionControl2* control, ISimpleAudioVolume* volume) {
            MixerApp app;
            app.id = SessionId(control);
            app.system = control->IsSystemSoundsSession() == S_OK;
            DWORD pid = 0;
            control->GetProcessId(&pid);
            if (app.system) {
                app.name = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH ? L"Sonidos del sistema" : L"System sounds";
            } else {
                const std::wstring path = ImagePathOf(pid);
                app.exe = path;
                if (!path.empty()) {
                    auto [it, fresh] = impl->mixer_icons.try_emplace(path);
                    if (fresh) it->second = ShellItemIcon(path, 40);
                    app.icon = it->second;
                }
                app.name = FileDescriptionOf(path);
                if (app.name.empty()) {
                    const size_t slash = path.find_last_of(L'\\');
                    app.name = slash == std::wstring::npos ? path : path.substr(slash + 1);
                }
                if (app.name.empty()) return;
            }
            BOOL mute = FALSE;
            volume->GetMasterVolume(&app.volume);
            volume->GetMute(&mute);
            app.muted = mute != FALSE;
            s.apps.push_back(std::move(app));
        });
        // System sounds last, apps by name.
        std::stable_sort(s.apps.begin(), s.apps.end(), [](const MixerApp& a, const MixerApp& b) {
            if (a.system != b.system) return !a.system;
            return a.name < b.name;
        });
        impl->owner->mixer.Publish(std::move(s), notify);
    });
}

void AudioService::SetAppVolume(const std::wstring& id, float value) {
    impl_->thread->Post([impl = impl_.get(), id, value] {
        ForEachSession(impl->enumerator.Get(), [&](IAudioSessionControl2* control, ISimpleAudioVolume* volume) {
            if (SessionId(control) == id) volume->SetMasterVolume(std::clamp(value, 0.0f, 1.0f), nullptr);
        });
    });
}

void AudioService::ToggleAppMute(const std::wstring& id) {
    impl_->thread->Post([impl = impl_.get(), id] {
        ForEachSession(impl->enumerator.Get(), [&](IAudioSessionControl2* control, ISimpleAudioVolume* volume) {
            if (SessionId(control) != id) return;
            BOOL mute = FALSE;
            volume->GetMute(&mute);
            volume->SetMute(!mute, nullptr);
        });
    });
    RefreshMixer(impl_->mixer_notify);
}

} // namespace loom::sys
