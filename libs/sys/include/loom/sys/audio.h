#pragma once

#include "loom/core/event_bus.h"
#include "loom/sys/service_thread.h"
#include "loom/sys/window_tracker.h"

#include <windows.h>

#include <memory>
#include <string>
#include <vector>

namespace loom::sys {

struct AudioState {
    bool has_output = false;
    float volume = 0.0f;  // 0..1
    bool muted = false;
    bool has_input = false;
    bool mic_muted = false;
    float mic_volume = 0.0f;
};

/// One app's audio session on the default speaker (Windows' volume mixer).
struct MixerApp {
    std::wstring id;    // session instance identifier
    std::wstring name;
    float volume = 1.0f;
    bool muted = false;
    bool system = false;  // "System sounds"
    std::wstring exe;     // for the icon cache of the UI
    std::shared_ptr<const IconPixels> icon;
};
struct MixerState {
    std::vector<MixerApp> apps;
};

/// Default speaker and microphone through Core Audio, with change callbacks (no polling).
/// Changing the volume here does not pop Windows' own volume flyout.
class AudioService {
public:
    AudioService();
    ~AudioService();

    void Start(ServiceThread& thread, HWND notify);
    void StepVolume(float delta);
    void ToggleMute();
    void ToggleMicMute();
    void SetVolume(float value);
    void SetMicVolume(float value);

    /// Re-reads the app sessions (called while the mixer is visible); `notify` gets kWmStateDirty.
    void RefreshMixer(HWND notify);
    void SetAppVolume(const std::wstring& id, float value);
    void ToggleAppMute(const std::wstring& id);

    loom::core::StateMailbox<AudioState> state;
    loom::core::StateMailbox<MixerState> mixer;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::sys
