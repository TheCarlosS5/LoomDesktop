#include "booru.h"

#include "loom/core/json.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/sys/http.h"

#include <sstream>

namespace loom::shell {

using loom::core::Json;

const std::vector<BooruProvider>& BooruProviders() {
    static const std::vector<BooruProvider> providers{
        {L"yandere", L"yande.re", L"All-rounder | Good quality, decent quantity"},
        {L"konachan", L"Konachan", L"For desktop wallpapers | Good quality"},
        {L"danbooru", L"Danbooru", L"The popular one | Best quantity, quality varies"},
    };
    return providers;
}

namespace {

int CountTags(const std::wstring& tags) {
    std::wistringstream in(tags);
    std::wstring t;
    int n = 0;
    while (in >> t) ++n;
    return n;
}

std::wstring Absolute(std::wstring url, const std::wstring& base) {
    if (url.rfind(L"//", 0) == 0) return L"https:" + url;
    if (!url.empty() && url[0] == L'/') return base + url;
    return url;
}

} // namespace

void BooruClient::Search(HWND hwnd, const std::wstring& provider, const std::wstring& tags, int page,
                         std::function<void(BooruPage)> done) {
    sys::HttpRequest req;
    std::wstring query = tags;
    if (provider == L"danbooru") {
        // Anonymous Danbooru searches allow two tags: add the rating filter when it fits,
        // otherwise filter the results here.
        if (CountTags(tags) < 2) query += L" rating:general";
        req.url = L"https://danbooru.donmai.us/posts.json?limit=20&page=" + std::to_wstring(page) +
                  L"&tags=" + sys::UrlEncode(query);
    } else {
        const std::wstring host = provider == L"konachan" ? L"https://konachan.net" : L"https://yande.re";
        query += L" rating:safe";
        req.url = host + L"/post.json?limit=20&page=" + std::to_wstring(page) + L"&tags=" + sys::UrlEncode(query);
    }

    sys::HttpStart(std::move(req), nullptr, [hwnd, provider, done = std::move(done)](sys::HttpResult r) mutable {
        BooruPage page;
        if (r.status != 200) {
            page.error = !r.error.empty() ? r.error : L"HTTP " + std::to_wstring(r.status);
        } else {
            const Json list = Json::Parse(r.body);
            for (const Json& item : list.items()) {
                BooruImage img;
                std::string rating = item["rating"].str();
                float w = 0, h = 0;
                if (provider == L"danbooru") {
                    if (rating != "g") continue;
                    w = static_cast<float>(item["image_width"].num());
                    h = static_cast<float>(item["image_height"].num());
                    // ii shows previews; Danbooru's own is 180 px, so take its 720 px variant.
                    for (const Json& v : item["media_asset"]["variants"].items()) {
                        if (v["type"].str() == "720x720") img.sample_url = v["url"].wstr();
                    }
                    if (img.sample_url.empty()) img.sample_url = item["large_file_url"].wstr(item["file_url"].wstr());
                    img.file_url = item["file_url"].wstr(item["large_file_url"].wstr());
                    img.post_url = L"https://danbooru.donmai.us/posts/" + item["id"].wstr();
                    img.tags = item["tag_string"].wstr();
                } else {
                    if (rating != "s") continue;
                    const std::wstring host = provider == L"konachan" ? L"https://konachan.net" : L"https://yande.re";
                    w = static_cast<float>(item["width"].num());
                    h = static_cast<float>(item["height"].num());
                    img.sample_url = Absolute(item["preview_url"].wstr(item["sample_url"].wstr()), host);
                    img.file_url = Absolute(item["file_url"].wstr(img.sample_url), host);
                    img.post_url = host + L"/post/show/" + item["id"].wstr();
                    img.tags = item["tags"].wstr();
                }
                if (img.sample_url.empty() || w <= 0 || h <= 0) continue;
                // Animated/video posts have no still sample to show.
                const std::wstring ext = img.sample_url.substr(img.sample_url.find_last_of(L'.') + 1);
                if (ext == L"mp4" || ext == L"webm" || ext == L"zip" || ext == L"swf") continue;
                img.aspect = w / h;
                page.images.push_back(std::move(img));
            }
            if (!list.IsArray()) page.error = L"Unexpected response";
        }
        m3e::DCompWindow::PostUiTask(hwnd, [done = std::move(done), page = std::move(page)]() mutable { done(std::move(page)); });
    });
}

void BooruClient::FetchImage(HWND hwnd, const std::wstring& url, int max_px,
                            std::function<void(std::shared_ptr<sys::ImagePixels>)> done) {
    sys::HttpRequest req;
    req.url = url;
    sys::HttpStart(std::move(req), nullptr, [hwnd, max_px, done = std::move(done)](sys::HttpResult r) mutable {
        std::shared_ptr<sys::ImagePixels> pixels;
        if (r.status == 200) pixels = sys::DecodeImage(r.body, max_px, max_px * 3);
        m3e::DCompWindow::PostUiTask(hwnd, [done = std::move(done), pixels = std::move(pixels)]() mutable { done(std::move(pixels)); });
    });
}

} // namespace loom::shell
