#include "booru.h"

#include "loom/core/json.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/sys/http.h"
#include "loom/sys/secrets.h"

#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace loom::shell {

using loom::core::Json;
using Key = BooruProvider::Key;

const std::vector<BooruProvider>& BooruProviders() {
    static const std::vector<BooruProvider> providers{
        {L"yandere", L"yande.re", L"All-rounder | Good quality, decent quantity", L"Variado | Buena calidad, bastante cantidad"},
        {L"konachan", L"Konachan", L"For desktop wallpapers | Good quality", L"Para fondos de escritorio | Buena calidad"},
        {L"danbooru", L"Danbooru", L"The popular one | Best quantity, quality varies", L"El más popular | Más cantidad, calidad variable"},
        {L"safebooru", L"Safebooru", L"Safe images only | Huge collection", L"Solo imágenes aptas | Colección enorme", false, Key::None, nullptr,
         false, false},
        {L"gelbooru", L"Gelbooru", L"Huge board | Needs an API key and user id", L"Enorme | Pide API key e id de usuario", false, Key::Required,
         L"https://gelbooru.com/index.php?page=account&s=options", true},
        {L"wallhaven", L"Wallhaven", L"Wallpapers of every kind | Key optional", L"Fondos de todo tipo | Key opcional", true, Key::Optional,
         L"https://wallhaven.cc/settings/account"},
        {L"unsplash", L"Unsplash", L"Free photos | Needs a free API key", L"Fotos gratis | Pide una API key gratuita", true, Key::Required,
         L"https://unsplash.com/oauth/applications", false, false},
        {L"pexels", L"Pexels", L"Free photos | Needs a free API key", L"Fotos gratis | Pide una API key gratuita", true, Key::Required,
         L"https://www.pexels.com/api/", false, false},
    };
    return providers;
}

const BooruProvider* FindBooruProvider(const std::wstring& id) {
    for (const auto& p : BooruProviders()) {
        if (id == p.id) return &p;
    }
    return nullptr;
}

std::wstring BooruKey(const std::wstring& provider) { return sys::LoadSecret(L"images-" + provider); }
bool SaveBooruKey(const std::wstring& provider, const std::wstring& key) { return sys::SaveSecret(L"images-" + provider, key); }
void DeleteBooruKey(const std::wstring& provider) { sys::DeleteSecret(L"images-" + provider); }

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

std::wstring Or(const std::wstring& a, const std::wstring& b) { return a.empty() ? b : a; }

/// "key user_id" as saved for Gelbooru.
void SplitPair(const std::wstring& key, std::wstring& first, std::wstring& second) {
    std::wistringstream in(key);
    in >> first >> second;
}

bool IsVideo(const std::wstring& url) {
    const size_t dot = url.find_last_of(L'.');
    if (dot == std::wstring::npos) return false;
    std::wstring ext = url.substr(dot + 1);
    if (const size_t q = ext.find(L'?'); q != std::wstring::npos) ext.resize(q);
    return ext == L"mp4" || ext == L"webm" || ext == L"zip" || ext == L"swf" || ext == L"gif";
}

} // namespace

void BooruClient::Search(HWND hwnd, const std::wstring& provider, const std::wstring& tags, int page, bool nsfw,
                         std::function<void(BooruPage)> done) {
    sys::HttpRequest req;
    std::wstring query = tags;
    const std::wstring key = BooruKey(provider);
    const std::wstring pg = std::to_wstring(page);
    if (provider == L"danbooru") {
        // Anonymous Danbooru searches allow two tags: add the rating filter when it fits,
        // otherwise filter the results here.
        if (!nsfw && CountTags(tags) < 2) query += L" rating:general";
        req.url = L"https://danbooru.donmai.us/posts.json?limit=20&page=" + pg + L"&tags=" + sys::UrlEncode(query);
    } else if (provider == L"safebooru" || provider == L"gelbooru") {
        const bool gel = provider == L"gelbooru";
        if (gel && !nsfw) query += L" rating:general";
        std::wstring url = std::wstring(gel ? L"https://gelbooru.com" : L"https://safebooru.org") +
                           L"/index.php?page=dapi&s=post&q=index&json=1&limit=20&pid=" + std::to_wstring(std::max(0, page - 1)) +
                           L"&tags=" + sys::UrlEncode(query);
        if (gel) {
            std::wstring api_key, user_id;
            SplitPair(key, api_key, user_id);
            url += L"&api_key=" + sys::UrlEncode(api_key) + L"&user_id=" + sys::UrlEncode(user_id);
        }
        req.url = std::move(url);
    } else if (provider == L"wallhaven") {
        // Categories: general/anime/people. Purity: sfw/sketchy/nsfw (nsfw needs the key).
        std::wstring url = std::wstring(L"https://wallhaven.cc/api/v1/search?sorting=") + (tags.empty() ? L"toplist" : L"relevance") +
                           L"&page=" + pg + L"&q=" + sys::UrlEncode(query) + L"&categories=" + (nsfw ? L"111" : L"110") +
                           L"&purity=" + (nsfw ? (key.empty() ? L"110" : L"111") : L"100");
        if (!key.empty()) url += L"&apikey=" + sys::UrlEncode(key);
        req.url = std::move(url);
    } else if (provider == L"unsplash") {
        req.url = L"https://api.unsplash.com/search/photos?per_page=20&orientation=landscape&content_filter=high&page=" + pg +
                  L"&query=" + sys::UrlEncode(tags.empty() ? L"wallpaper" : tags);
        req.headers = L"Authorization: Client-ID " + key + L"\r\nAccept-Version: v1\r\n";
    } else if (provider == L"pexels") {
        req.url = tags.empty() ? L"https://api.pexels.com/v1/curated?per_page=20&page=" + pg
                               : L"https://api.pexels.com/v1/search?per_page=20&orientation=landscape&page=" + pg + L"&query=" +
                                     sys::UrlEncode(tags);
        req.headers = L"Authorization: " + key + L"\r\n";
    } else {
        const std::wstring host = provider == L"konachan" ? (nsfw ? L"https://konachan.com" : L"https://konachan.net") : L"https://yande.re";
        if (!nsfw) query += L" rating:safe";
        req.url = host + L"/post.json?limit=20&page=" + pg + L"&tags=" + sys::UrlEncode(query);
    }

    const BooruProvider* def = FindBooruProvider(provider);
    if (def && def->key == Key::Required && key.empty()) {
        BooruPage none;
        none.need_key = true;
        m3e::DCompWindow::PostUiTask(hwnd, [done = std::move(done), none = std::move(none)]() mutable { done(std::move(none)); });
        return;
    }

    sys::HttpStart(std::move(req), nullptr, [hwnd, provider, nsfw, done = std::move(done)](sys::HttpResult r) mutable {
        BooruPage page;
        if (r.status == 401 || r.status == 403) {
            page.need_key = true;
        } else if (r.status != 200) {
            page.error = !r.error.empty() ? r.error : L"HTTP " + std::to_wstring(r.status);
        } else {
            const Json doc = Json::Parse(r.body);
            auto add = [&](BooruImage img, float w, float h) {
                if (img.sample_url.empty() || w <= 0 || h <= 0) return;
                // Animated/video posts have no still sample to show.
                if (IsVideo(img.sample_url)) return;
                img.aspect = w / h;
                page.images.push_back(std::move(img));
            };
            if (provider == L"danbooru") {
                for (const Json& item : doc.items()) {
                    if (!nsfw && item["rating"].str() != "g") continue;
                    BooruImage img;
                    // ii shows previews; Danbooru's own is 180 px, so take its 720 px variant.
                    for (const Json& v : item["media_asset"]["variants"].items()) {
                        if (v["type"].str() == "720x720") img.sample_url = v["url"].wstr();
                    }
                    if (img.sample_url.empty()) img.sample_url = Or(item["large_file_url"].wstr(), item["file_url"].wstr());
                    img.file_url = Or(item["file_url"].wstr(), item["large_file_url"].wstr());
                    img.post_url = L"https://danbooru.donmai.us/posts/" + item["id"].wstr();
                    img.tags = item["tag_string"].wstr();
                    add(std::move(img), static_cast<float>(item["image_width"].num()), static_cast<float>(item["image_height"].num()));
                }
                if (!doc.IsArray()) page.error = L"Unexpected response";
            } else if (provider == L"safebooru" || provider == L"gelbooru") {
                const bool gel = provider == L"gelbooru";
                const Json& list = gel ? doc["post"] : doc;
                for (const Json& item : list.items()) {
                    const std::string rating = item["rating"].str();
                    if (!nsfw && gel && rating != "general") continue;
                    BooruImage img;
                    img.file_url = item["file_url"].wstr();
                    img.sample_url = Or(item["sample_url"].wstr(), img.file_url);
                    img.post_url = std::wstring(gel ? L"https://gelbooru.com" : L"https://safebooru.org") +
                                   L"/index.php?page=post&s=view&id=" + item["id"].wstr();
                    img.tags = item["tags"].wstr();
                    add(std::move(img), static_cast<float>(item["width"].num()), static_cast<float>(item["height"].num()));
                }
                // Safebooru answers an empty body when nothing matches.
            } else if (provider == L"wallhaven") {
                for (const Json& item : doc["data"].items()) {
                    BooruImage img;
                    img.file_url = item["path"].wstr();
                    img.sample_url = Or(item["thumbs"]["large"].wstr(), img.file_url);
                    img.post_url = item["url"].wstr();
                    add(std::move(img), static_cast<float>(item["dimension_x"].num()), static_cast<float>(item["dimension_y"].num()));
                }
                if (!doc["data"].IsArray()) page.error = L"Unexpected response";
            } else if (provider == L"unsplash") {
                for (const Json& item : doc["results"].items()) {
                    BooruImage img;
                    img.file_url = Or(item["urls"]["full"].wstr(), item["urls"]["raw"].wstr());
                    img.sample_url = item["urls"]["small"].wstr();
                    img.post_url = item["links"]["html"].wstr();
                    img.tags = item["alt_description"].wstr();
                    add(std::move(img), static_cast<float>(item["width"].num()), static_cast<float>(item["height"].num()));
                }
                if (!doc["results"].IsArray()) page.error = L"Unexpected response";
            } else if (provider == L"pexels") {
                for (const Json& item : doc["photos"].items()) {
                    BooruImage img;
                    img.file_url = item["src"]["original"].wstr();
                    img.sample_url = Or(item["src"]["medium"].wstr(), item["src"]["large"].wstr());
                    img.post_url = item["url"].wstr();
                    img.tags = item["alt"].wstr();
                    add(std::move(img), static_cast<float>(item["width"].num()), static_cast<float>(item["height"].num()));
                }
                if (!doc["photos"].IsArray()) page.error = L"Unexpected response";
            } else {
                const std::wstring host = provider == L"konachan" ? (nsfw ? L"https://konachan.com" : L"https://konachan.net") : L"https://yande.re";
                for (const Json& item : doc.items()) {
                    if (!nsfw && item["rating"].str() != "s") continue;
                    BooruImage img;
                    img.sample_url = Absolute(Or(item["preview_url"].wstr(), item["sample_url"].wstr()), host);
                    img.file_url = Absolute(Or(item["file_url"].wstr(), img.sample_url), host);
                    img.post_url = host + L"/post/show/" + item["id"].wstr();
                    img.tags = item["tags"].wstr();
                    add(std::move(img), static_cast<float>(item["width"].num()), static_cast<float>(item["height"].num()));
                }
                if (!doc.IsArray()) page.error = L"Unexpected response";
            }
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

void BooruClient::SetAsWallpaper(HWND hwnd, const std::wstring& url, std::function<void(std::wstring)> done) {
    sys::HttpRequest req;
    req.url = url;
    sys::HttpStart(std::move(req), nullptr, [hwnd, url, done = std::move(done)](sys::HttpResult r) mutable {
        std::wstring saved;
        // Only real images: JPEG, PNG or WebP headers.
        const std::string& b = r.body;
        const bool jpg = b.size() > 3 && static_cast<unsigned char>(b[0]) == 0xFF && static_cast<unsigned char>(b[1]) == 0xD8;
        const bool png = b.size() > 8 && b.compare(1, 3, "PNG") == 0;
        const bool webp = b.size() > 12 && b.compare(0, 4, "RIFF") == 0 && b.compare(8, 4, "WEBP") == 0;
        if (r.status == 200 && (jpg || png || webp) && sys::DecodeImage(b, 64, 64)) {
            std::error_code ec;
            const std::filesystem::path dir = sys::LoomDataPath(L"wallpapers");
            std::filesystem::create_directories(dir, ec);
            std::wstring name = std::to_wstring(std::hash<std::wstring>{}(url)) + (png ? L".png" : webp ? L".webp" : L".jpg");
            const std::filesystem::path file = dir / name;
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            out.write(b.data(), static_cast<std::streamsize>(b.size()));
            out.close();
            if (out && SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, const_cast<wchar_t*>(file.c_str()), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)) {
                saved = file.wstring();
            }
        }
        m3e::DCompWindow::PostUiTask(hwnd, [done = std::move(done), saved = std::move(saved)]() mutable { done(std::move(saved)); });
    });
}

void BooruClient::FetchRandomWallpaper(HWND hwnd, bool anime,
                                       std::function<void(std::wstring saved, std::wstring error)> done) {
    static thread_local std::mt19937 rng{std::random_device{}()};
    sys::HttpRequest req;
    if (anime) {
        std::uniform_int_distribution<int> page_dist(1, 40);
        const int page = page_dist(rng);
        req.url = L"https://konachan.net/post.json?limit=20&page=" + std::to_wstring(page) + L"&tags=rating%3Asafe";
    } else {
        // Wallhaven general-only (categories=100), SFW-only (purity=100), random HD widescreen.
        req.url = L"https://wallhaven.cc/api/v1/search?categories=100&purity=100&sorting=random&atleast=1920x1080&ratios=16x9,16x10";
        const std::wstring key = BooruKey(L"wallhaven");
        if (!key.empty()) req.url += L"&apikey=" + sys::UrlEncode(key);
    }

    sys::HttpStart(std::move(req), nullptr, [hwnd, anime, done = std::move(done)](sys::HttpResult r) mutable {
        auto fail = [&](std::wstring err) {
            m3e::DCompWindow::PostUiTask(hwnd, [done = std::move(done), err = std::move(err)]() mutable { done(L"", std::move(err)); });
        };
        if (r.status != 200) {
            fail(!r.error.empty() ? r.error : L"HTTP " + std::to_wstring(r.status));
            return;
        }
        const Json doc = Json::Parse(r.body);
        std::vector<std::wstring> landscape;
        std::vector<std::wstring> fallback;
        if (anime) {
            for (const Json& item : doc.items()) {
                if (item["rating"].str() != "s") continue;
                std::wstring url = Absolute(Or(item["file_url"].wstr(), item["sample_url"].wstr()), L"https://konachan.net");
                if (url.empty() || IsVideo(url)) continue;
                const double w = item["width"].num(), h = item["height"].num();
                if (w > 0 && h > 0 && (w / h) >= 1.25) landscape.push_back(std::move(url));
                else fallback.push_back(std::move(url));
            }
        } else {
            for (const Json& item : doc["data"].items()) {
                std::wstring url = item["path"].wstr();
                if (url.empty() || IsVideo(url)) continue;
                landscape.push_back(std::move(url));
            }
        }
        const auto& pool = !landscape.empty() ? landscape : fallback;
        if (pool.empty()) {
            fail(L"No images returned");
            return;
        }
        std::mt19937 pick_rng{std::random_device{}()};
        std::uniform_int_distribution<size_t> pick(0, pool.size() - 1);
        const std::wstring chosen_url = pool[pick(pick_rng)];
        SetAsWallpaper(hwnd, chosen_url, [done = std::move(done)](std::wstring saved) mutable {
            if (saved.empty()) done(L"", L"Download failed");
            else done(std::move(saved), L"");
        });
    });
}

} // namespace loom::shell
