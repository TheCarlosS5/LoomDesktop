#pragma once

#include "loom/core/event_bus.h"
#include "loom/sys/service_thread.h"

#include <windows.h>

#include <memory>

namespace loom::sys {

struct AudioState {
    bool has_output = false;
    float volume = 0.0f;  // 0..1
    bool muted = false;
    bool has_input = false;
    bool mic_muted = false;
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

    loom::core::StateMailbox<AudioState> state;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::sys
