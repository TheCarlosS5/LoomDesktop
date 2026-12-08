#pragma once

#include "loom/sys/image_decode.h"

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::shell {

/// Image sources of the left sidebar's image tab: ii's anime boards plus wallpaper sites.
/// Safe-rated posts only, unless the user turns NSFW on (/nsfw).
struct BooruProvider {
    enum class Key { None, Optional, Required };
    const wchar_t* id;           // command name: /mode yandere
    const wchar_t* name;
    const wchar_t* description;  // English
    const wchar_t* description_es;
    bool wallpapers = false;     // general wallpapers and photos, not an anime board
    Key key = Key::None;
    const wchar_t* key_url = nullptr;  // where to get one
    bool key_pair = false;             // key and user id (Gelbooru)
    bool has_nsfw = true;              // the site has adult posts at all
};
const std::vector<BooruProvider>& BooruProviders();
const BooruProvider* FindBooruProvider(const std::wstring& id);

/// The provider's API key (DPAPI-encrypted file), "" when none is saved.
std::wstring BooruKey(const std::wstring& provider);
bool SaveBooruKey(const std::wstring& provider, const std::wstring& key);
void DeleteBooruKey(const std::wstring& provider);

struct BooruImage {
    std::wstring post_url;   // page on the site
    std::wstring file_url;   // full image
    std::wstring sample_url; // downloaded for display (the site's preview, as ii)
    std::wstring tags;
    float aspect = 1.0f;     // width / height, known before the image arrives
};

struct BooruPage {
    std::vector<BooruImage> images;
    std::wstring error;
    bool need_key = false;   // the site answered 401/403: ask for a key
};

class BooruClient {
public:
    /// Fetches one page of posts for `tags` on `provider`; `done` runs on hwnd's UI thread.
    static void Search(HWND hwnd, const std::wstring& provider, const std::wstring& tags, int page, bool nsfw,
                       std::function<void(BooruPage)> done);
    /// Downloads and decodes an image to fit max_px; `done` (UI thread) gets null on failure.
    static void FetchImage(HWND hwnd, const std::wstring& url, int max_px,
                          std::function<void(std::shared_ptr<sys::ImagePixels>)> done);
    /// Downloads the full image into Loom's wallpapers folder and sets it as the desktop
    /// background; `done` (UI thread) gets the saved path, or "" on failure.
    static void SetAsWallpaper(HWND hwnd, const std::wstring& url, std::function<void(std::wstring)> done);
    /// Picks a random widescreen SFW wallpaper from Konachan (`anime = true`) or Wallhaven
    /// general (`anime = false`), downloads it and applies it; `done` runs on hwnd's UI thread.
    static void FetchRandomWallpaper(HWND hwnd, bool anime,
                                     std::function<void(std::wstring saved, std::wstring error)> done);
};

} // namespace loom::shell
