#pragma once
// The right sidebar's sticker gallery: a few animated chibis downloaded on demand (the GIFs are
// third-party fan art, so they are never shipped with Loom, only fetched to the user's data folder).

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

namespace loom::shell {

struct StickerDef {
    const char* id;
    const wchar_t* name;
    const wchar_t* url;
};

/// The gallery, in display order.
const std::vector<StickerDef>& StickerCatalog();

/// `stickers\<id>.gif` in Loom's data folder.
std::wstring StickerCachePath(const std::string& id);
[[nodiscard]] bool StickerCached(const std::string& id);

/// Downloads a gallery sticker into the cache. `done` runs on `notify`'s UI thread.
void FetchSticker(const std::string& id, HWND notify, std::function<void(bool ok)> done);

/// Makes a cached sticker the panel's (sticker.gif); an empty id removes the sticker.
bool ApplySticker(const std::string& id);

} // namespace loom::shell
