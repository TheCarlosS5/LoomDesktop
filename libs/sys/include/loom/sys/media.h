#pragma once

#include "loom/core/event_bus.h"
#include "loom/sys/image_decode.h"
#include "loom/sys/service_thread.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <string>

namespace loom::sys {

struct MediaState {
    bool has_session = false;
    bool playing = false;
    std::wstring title;
    std::wstring artist;
    std::wstring album;
    std::wstring app;          // the player's AppUserModelID (e.g. Spotify.exe)
    /// Cover art (up to 512 px), null when the player shares none. Same pointer while the song lasts.
    std::shared_ptr<const ImagePixels> art;
    double position_s = 0.0;   // at `stamp`
    double duration_s = 0.0;   // 0 when unknown
    std::chrono::steady_clock::time_point stamp{};

    /// Position now, extrapolated while playing.
    [[nodiscard]] double PositionNow() const {
        if (!playing) return position_s;
        const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - stamp).count();
        return duration_s > 0.0 ? std::min(duration_s, position_s + elapsed) : position_s + elapsed;
    }
};

/// Windows' System Media Transport Controls (what the volume flyout's media card shows),
/// followed through WinRT events. All WinRT work runs on the service thread.
class MediaService {
public:
    MediaService();
    ~MediaService();

    void Start(ServiceThread& thread, HWND notify);
    void TogglePlayPause();
    void Next();
    void Previous();

    loom::core::StateMailbox<MediaState> state;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::sys
