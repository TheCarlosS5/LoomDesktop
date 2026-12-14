#include "loom/sys/media.h"
#include "loom/core/log.h"

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>

namespace loom::sys {

using namespace winrt::Windows::Media::Control;

struct MediaService::Impl {
    ServiceThread* thread = nullptr;
    HWND notify = nullptr;
    MediaService* owner = nullptr;

    GlobalSystemMediaTransportControlsSessionManager manager{nullptr};
    GlobalSystemMediaTransportControlsSession session{nullptr};
    winrt::event_token sessions_changed{}, current_changed{};
    winrt::event_token props_changed{}, playback_changed{}, timeline_changed{};
    // The cover is read once per song (players often send it a moment after the title).
    std::wstring art_key;
    std::shared_ptr<const ImagePixels> art;
    int art_tries = 0;

    static std::shared_ptr<const ImagePixels> ReadArt(
        const winrt::Windows::Storage::Streams::IRandomAccessStreamReference& ref) {
        using namespace winrt::Windows::Storage::Streams;
        if (!ref) return nullptr;
        const auto stream = ref.OpenReadAsync().get();
        if (!stream) return nullptr;
        const uint64_t size = stream.Size();
        if (!size || size > 16u * 1024u * 1024u) return nullptr;
        Buffer buffer(static_cast<uint32_t>(size));
        const auto read = stream.ReadAsync(buffer, static_cast<uint32_t>(size), InputStreamOptions::None).get();
        if (!read || !read.Length()) return nullptr;
        const std::string_view bytes(reinterpret_cast<const char*>(read.data()), read.Length());
        return DecodeImage(bytes, 512, 512);
    }

    void PostRefresh() {
        if (thread) thread->Post([this] { Refresh(); });
    }

    void Unbind() {
        if (!session) return;
        try {
            session.MediaPropertiesChanged(props_changed);
            session.PlaybackInfoChanged(playback_changed);
            session.TimelinePropertiesChanged(timeline_changed);
        } catch (...) {
        }
        session = nullptr;
    }

    void Bind() {
        Unbind();
        session = manager ? manager.GetCurrentSession() : nullptr;
        if (!session) return;
        // Handlers run on WinRT thread-pool threads: only hand the work to our thread.
        props_changed = session.MediaPropertiesChanged([this](auto&&, auto&&) { PostRefresh(); });
        playback_changed = session.PlaybackInfoChanged([this](auto&&, auto&&) { PostRefresh(); });
        timeline_changed = session.TimelinePropertiesChanged([this](auto&&, auto&&) { PostRefresh(); });
    }

    void Refresh() {
        MediaState s;
        s.stamp = std::chrono::steady_clock::now();
        try {
            if (!session) Bind();
            if (session) {
                s.has_session = true;
                const auto playback = session.GetPlaybackInfo();
                s.playing = playback && playback.PlaybackStatus() ==
                                            GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;

                const auto props = session.TryGetMediaPropertiesAsync().get();
                s.app = std::wstring(session.SourceAppUserModelId());
                if (props) {
                    s.title = std::wstring(props.Title());
                    s.artist = std::wstring(props.Artist());
                    s.album = std::wstring(props.AlbumTitle());
                    const std::wstring key = s.app + L"|" + s.title + L"|" + s.artist;
                    if (key != art_key) {
                        art_key = key;
                        art = nullptr;
                        art_tries = 0;
                    }
                    if (!art && art_tries < 4) {
                        ++art_tries;
                        try {
                            art = ReadArt(props.Thumbnail());
                        } catch (...) {
                        }
                    }
                    s.art = art;
                }

                const auto timeline = session.GetTimelineProperties();
                if (timeline) {
                    using seconds = std::chrono::duration<double>;
                    const double start = std::chrono::duration_cast<seconds>(timeline.StartTime()).count();
                    const double end = std::chrono::duration_cast<seconds>(timeline.EndTime()).count();
                    double position = std::chrono::duration_cast<seconds>(timeline.Position()).count() - start;
                    s.duration_s = std::max(0.0, end - start);
                    if (s.playing) {
                        // Apps report the position only now and then: add the time since.
                        const auto updated = timeline.LastUpdatedTime();
                        const auto now = winrt::clock::now();
                        if (updated.time_since_epoch().count() > 0 && updated <= now) {
                            position += std::chrono::duration_cast<seconds>(now - updated).count();
                        }
                    }
                    s.position_s = s.duration_s > 0.0 ? std::clamp(position, 0.0, s.duration_s) : std::max(0.0, position);
                }
            }
        } catch (const winrt::hresult_error& e) {
            loom::core::LogWarn(L"Media refresh failed: " + std::wstring(e.message()));
            Unbind();
            s.has_session = false;
        } catch (...) {
            Unbind();
            s.has_session = false;
        }
        owner->state.Publish(std::move(s), notify);
    }

    template <typename Fn>
    void Command(Fn&& fn) {
        if (!thread) return;
        thread->Post([this, fn = std::forward<Fn>(fn)] {
            try {
                if (!session) Bind();
                if (session) fn(session);
            } catch (...) {
            }
        });
    }
};

MediaService::MediaService() : impl_(std::make_unique<Impl>()) {
    impl_->owner = this;
}

MediaService::~MediaService() = default;

void MediaService::Start(ServiceThread& thread, HWND notify) {
    impl_->thread = &thread;
    impl_->notify = notify;
    thread.Post([impl = impl_.get()] {
        try {
            impl->thread->AtStop([impl] {
                impl->Unbind();
                if (impl->manager) {
                    try {
                        impl->manager.SessionsChanged(impl->sessions_changed);
                        impl->manager.CurrentSessionChanged(impl->current_changed);
                    } catch (...) {
                    }
                    impl->manager = nullptr;
                }
            });
            impl->manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
            if (!impl->manager) {
                loom::core::LogWarn(L"Media session manager returned null");
                impl->Refresh();
                return;
            }
            impl->sessions_changed = impl->manager.SessionsChanged([impl](auto&&, auto&&) {
                impl->thread->Post([impl] { impl->Bind(); impl->Refresh(); });
            });
            impl->current_changed = impl->manager.CurrentSessionChanged([impl](auto&&, auto&&) {
                impl->thread->Post([impl] { impl->Bind(); impl->Refresh(); });
            });
            impl->Bind();
        } catch (...) {
            loom::core::LogWarn(L"Media session manager unavailable");
        }
        impl->Refresh();
    });
}

void MediaService::TogglePlayPause() {
    impl_->Command([](auto& s) { s.TryTogglePlayPauseAsync(); });
}

void MediaService::Next() {
    impl_->Command([](auto& s) { s.TrySkipNextAsync(); });
}

void MediaService::Previous() {
    impl_->Command([](auto& s) { s.TrySkipPreviousAsync(); });
}

} // namespace loom::sys
