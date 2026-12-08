#include "stickers.h"

#include "loom/core/log.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/sys/http.h"
#include "loom/sys/image_decode.h"
#include "loom/sys/secrets.h"

#include <memory>

namespace loom::shell {

const std::vector<StickerDef>& StickerCatalog() {
    // GIPHY and Tenor media links (public CDN files; nothing about the user is sent).
    static const std::vector<StickerDef> catalog = {
        {"padoru", L"Padoru", L"https://media.giphy.com/media/2umK4clQxBBGLKfDVd/giphy.gif"},
        {"bad-apple", L"Bad Apple!!", L"https://media.tenor.com/NQYm4xI1nscAAAAM/touhou-bad-apple.gif"},
        {"reimu", L"Reimu", L"https://media.giphy.com/media/HV4rPXWKVQvjdG6gRN/giphy.gif"},
        {"reimu-fumo", L"Reimu fumo", L"https://media.giphy.com/media/mvZZ9mKnFJG2mCKwK9/giphy.gif"},
        {"cirno", L"Cirno", L"https://media.giphy.com/media/djHobIt8ehr0R8IrVn/giphy.gif"},
        {"chen", L"Chen", L"https://media.giphy.com/media/pMrDNdLVHgkjrKFNle/giphy.gif"},
        {"remilia", L"Remilia", L"https://media.giphy.com/media/DYrDmHDtOMftzMqpnf/giphy.gif"},
        {"aya", L"Aya", L"https://media.giphy.com/media/JevOshPUEf3bzvVMgt/giphy.gif"},
        {"momiji", L"Momiji", L"https://media.giphy.com/media/7VlKI1LDs63dM4FwyC/giphy.gif"},
        {"miku", L"Miku", L"https://media.giphy.com/media/13xxoHrXk4Rrdm/giphy.gif"},
    };
    return catalog;
}

namespace {

const StickerDef* Find(const std::string& id) {
    for (const StickerDef& d : StickerCatalog()) {
        if (id == d.id) return &d;
    }
    return nullptr;
}

std::wstring Widen(const std::string& s) { return std::wstring(s.begin(), s.end()); }

bool WriteFile(const std::wstring& path, const std::string& bytes) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = ::WriteFile(f, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) && written == bytes.size();
    CloseHandle(f);
    return ok;
}

} // namespace

std::wstring StickerCachePath(const std::string& id) {
    return sys::LoomDataPath(L"stickers\\" + Widen(id) + L".gif");
}

bool StickerCached(const std::string& id) {
    return GetFileAttributesW(StickerCachePath(id).c_str()) != INVALID_FILE_ATTRIBUTES;
}

void FetchSticker(const std::string& id, HWND notify, std::function<void(bool)> done) {
    const StickerDef* def = Find(id);
    if (!def) {
        if (done) done(false);
        return;
    }
    const std::wstring folder = sys::LoomDataPath(L"stickers");
    CreateDirectoryW(folder.c_str(), nullptr);
    const std::wstring path = StickerCachePath(id);
    sys::HttpRequest req;
    req.url = def->url;
    // The call keeps itself alive on its worker thread; the result comes back to the UI thread.
    sys::HttpStart(std::move(req), nullptr, [notify, path, id, done](sys::HttpResult r) {
        bool ok = r.status == 200 && r.body.size() > 6 && r.body.compare(0, 4, "GIF8") == 0;
        if (ok) ok = WriteFile(path + L".part", r.body) && MoveFileExW((path + L".part").c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
        if (ok) ok = sys::DecodeAnimation(path, 32, 32, 1) != nullptr;
        if (!ok) {
            DeleteFileW(path.c_str());
            core::LogWarn(L"Sticker download failed: " + Widen(id) + L" (" + std::to_wstring(r.status) + L")");
        }
        m3e::DCompWindow::PostUiTask(notify, [done, ok] {
            if (done) done(ok);
        });
    });
}

bool ApplySticker(const std::string& id) {
    const std::wstring target = sys::LoomDataPath(L"sticker.gif");
    if (id.empty()) {
        DeleteFileW(target.c_str());
        return true;
    }
    return CopyFileW(StickerCachePath(id).c_str(), target.c_str(), FALSE) != FALSE;
}

} // namespace loom::shell
