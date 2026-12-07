#pragma once

#include "loom/sys/image_decode.h"

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::shell {

/// Anime image boards (ii's Booru service). Only safe-rated posts are requested and kept.
struct BooruProvider {
    const wchar_t* id;           // command name: /mode yandere
    const wchar_t* name;
    const wchar_t* description;
};
const std::vector<BooruProvider>& BooruProviders();

struct BooruImage {
    std::wstring post_url;   // page on the board
    std::wstring file_url;   // full image
    std::wstring sample_url; // downloaded for display (the board's preview, as ii)
    std::wstring tags;
    float aspect = 1.0f;     // width / height, known before the image arrives
};

struct BooruPage {
    std::vector<BooruImage> images;
    std::wstring error;
};

class BooruClient {
public:
    /// Fetches one page of posts for `tags` on `provider`; `done` runs on hwnd's UI thread.
    static void Search(HWND hwnd, const std::wstring& provider, const std::wstring& tags, int page,
                       std::function<void(BooruPage)> done);
    /// Downloads and decodes an image to fit max_px; `done` (UI thread) gets null on failure.
    static void FetchImage(HWND hwnd, const std::wstring& url, int max_px,
                          std::function<void(std::shared_ptr<sys::ImagePixels>)> done);
};

} // namespace loom::shell
