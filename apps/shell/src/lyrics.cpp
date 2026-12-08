#include "lyrics.h"

#include "loom/core/json.h"
#include "loom/core/log.h"
#include "loom/m3e/render/dcomp_window.h"

#include <algorithm>
#include <mutex>
#include <sstream>

namespace loom::shell {

namespace {

std::wstring Key(const std::wstring& title, const std::wstring& artist) { return title + L"\x1f" + artist; }

/// "Song (Official Video) [HD]" -> "Song": what video sites add around a title.
std::wstring CleanTitle(std::wstring t) {
    for (const wchar_t* open : {L" (", L" ["}) {
        const size_t at = t.find(open);
        if (at != std::wstring::npos && at > 0) t.erase(at);
    }
    return t;
}

} // namespace

struct LyricsService::Shared {
    std::mutex mutex;
    std::map<std::wstring, std::shared_ptr<const Lyrics>> cache;  // null value: looked up, none found
};

int Lyrics::LineAt(double position_s) const {
    if (!synced || lines.empty()) return -1;
    const auto it = std::upper_bound(lines.begin(), lines.end(), position_s,
                                     [](double t, const LyricLine& l) { return t < l.time_s; });
    return static_cast<int>(it - lines.begin()) - 1;
}

Lyrics ParseLrc(const std::wstring& text) {
    Lyrics out;
    std::wistringstream in(text);
    std::wstring line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        // One line may carry several stamps: "[00:12.00][01:30.50] text".
        std::vector<double> stamps;
        size_t pos = 0;
        while (pos < line.size() && line[pos] == L'[') {
            const size_t close = line.find(L']', pos);
            if (close == std::wstring::npos) break;
            const std::wstring tag = line.substr(pos + 1, close - pos - 1);
            const size_t colon = tag.find(L':');
            if (colon != std::wstring::npos && colon > 0 && iswdigit(tag[0])) {
                try {
                    stamps.push_back(std::stod(tag.substr(0, colon)) * 60.0 + std::stod(tag.substr(colon + 1)));
                } catch (...) {
                }
            }
            pos = close + 1;
        }
        std::wstring words = line.substr(pos);
        while (!words.empty() && iswspace(words.front())) words.erase(words.begin());
        for (double t : stamps) out.lines.push_back({t, words});
    }
    std::stable_sort(out.lines.begin(), out.lines.end(), [](const LyricLine& a, const LyricLine& b) { return a.time_s < b.time_s; });
    out.synced = !out.lines.empty();
    return out;
}

LyricsService::LyricsService() : shared_(std::make_shared<Shared>()) {}

LyricsService::~LyricsService() {
    if (call_) call_->Cancel();
}

std::shared_ptr<const Lyrics> LyricsService::Cached(const std::wstring& title, const std::wstring& artist) const {
    std::lock_guard lock(shared_->mutex);
    const auto it = shared_->cache.find(Key(title, artist));
    return it == shared_->cache.end() ? nullptr : it->second;
}

void LyricsService::Request(HWND notify, const std::wstring& title, const std::wstring& artist, const std::wstring& album,
                            double duration_s, std::function<void(std::shared_ptr<const Lyrics>)> done) {
    if (title.empty()) return;
    const std::wstring key = Key(title, artist);
    {
        std::lock_guard lock(shared_->mutex);
        const auto it = shared_->cache.find(key);
        if (it != shared_->cache.end()) {
            done(it->second);
            return;
        }
    }
    if (pending_ == key) return;
    if (call_) call_->Cancel();
    pending_ = key;

    // The exact match first (title, artist, album, length); /api/search when that fails.
    const std::wstring clean = CleanTitle(title);
    sys::HttpRequest req;
    if (!artist.empty() && duration_s > 0.0) {
        req.url = L"https://lrclib.net/api/get?track_name=" + sys::UrlEncode(clean) + L"&artist_name=" + sys::UrlEncode(artist) +
                  (album.empty() ? L"" : L"&album_name=" + sys::UrlEncode(album)) +
                  L"&duration=" + std::to_wstring(static_cast<int>(duration_s + 0.5));
    } else {
        req.url = L"https://lrclib.net/api/search?q=" + sys::UrlEncode(clean + (artist.empty() ? L"" : L" " + artist));
    }
    req.headers = L"Lrclib-Client: LoomDesktop/0.1\r\n";
    const std::wstring search_url = L"https://lrclib.net/api/search?track_name=" + sys::UrlEncode(clean) +
                                    (artist.empty() ? L"" : L"&artist_name=" + sys::UrlEncode(artist));
    auto shared = shared_;
    auto finish = [shared, key, notify, done](std::shared_ptr<const Lyrics> lyrics) {
        {
            std::lock_guard lock(shared->mutex);
            shared->cache[key] = lyrics;
        }
        m3e::DCompWindow::PostUiTask(notify, [done, lyrics] { done(lyrics); });
    };
    // Picks synced lyrics out of one record (or the first record of a search) that has them.
    auto pick = [](const core::Json& j) -> std::shared_ptr<const Lyrics> {
        const auto from = [](const core::Json& rec) -> std::shared_ptr<const Lyrics> {
            if (rec.IsNull() || rec["instrumental"].boolean()) return nullptr;
            const std::wstring synced = rec["syncedLyrics"].wstr();
            if (!synced.empty()) {
                auto l = std::make_shared<Lyrics>(ParseLrc(synced));
                if (l->synced) return l;
            }
            const std::wstring plain = rec["plainLyrics"].wstr();
            if (plain.empty()) return nullptr;
            auto l = std::make_shared<Lyrics>();
            std::wistringstream in(plain);
            std::wstring line;
            while (std::getline(in, line)) l->lines.push_back({0.0, line});
            return l;
        };
        if (j.IsArray()) {
            for (const core::Json& rec : j.items()) {
                if (!rec["syncedLyrics"].wstr().empty()) return from(rec);
            }
            return j.size() ? from(j[0]) : nullptr;
        }
        return from(j);
    };
    call_ = sys::HttpStart(std::move(req), nullptr, [finish, pick, search_url](sys::HttpResult r) {
        if (r.cancelled) return;
        std::shared_ptr<const Lyrics> found;
        if (r.status == 200) found = pick(core::Json::Parse(r.body));
        if (found) return finish(found);
        // Second try: a looser search (the second request runs on this worker thread).
        auto second = sys::HttpStart(sys::HttpRequest{L"GET", search_url, L"Lrclib-Client: LoomDesktop/0.1\r\n", {}}, nullptr,
                                     [finish, pick](sys::HttpResult r2) {
                                         if (r2.cancelled) return;
                                         finish(r2.status == 200 ? pick(core::Json::Parse(r2.body)) : nullptr);
                                     });
        (void)second;
    });
}

} // namespace loom::shell
