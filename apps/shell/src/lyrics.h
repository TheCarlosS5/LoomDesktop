#pragma once

#include "loom/sys/http.h"

#include <windows.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace loom::shell {

struct LyricLine {
    double time_s = 0.0;
    std::wstring text;
};

struct Lyrics {
    bool synced = false;              // false: plain text only (no timestamps)
    std::vector<LyricLine> lines;

    /// Index of the line sung at `position_s` (-1 before the first).
    [[nodiscard]] int LineAt(double position_s) const;
};

/// Song lyrics from LRCLIB (lrclib.net, free and keyless). Only the title, artist, album and
/// length of the song are sent. Results are cached for the session; one request at a time.
class LyricsService {
public:
    LyricsService();
    ~LyricsService();

    /// `notify` receives the result on its UI thread (DCompWindow::PostUiTask).
    void Request(HWND notify, const std::wstring& title, const std::wstring& artist, const std::wstring& album, double duration_s,
                 std::function<void(std::shared_ptr<const Lyrics>)> done);
    /// Cached result for this song, or null (unknown yet / none found).
    [[nodiscard]] std::shared_ptr<const Lyrics> Cached(const std::wstring& title, const std::wstring& artist) const;

private:
    struct Shared;
    std::shared_ptr<Shared> shared_;
    std::shared_ptr<sys::HttpCall> call_;
    std::wstring pending_;
};

/// Parses LRC text ("[mm:ss.xx] line").
Lyrics ParseLrc(const std::wstring& text);

} // namespace loom::shell
