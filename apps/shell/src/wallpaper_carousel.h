#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/sys/image_decode.h"

#include <wrl/client.h>

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace loom::shell {

/// Material 3 Expressive horizontal wallpaper carousel overlay (Win+Alt+W).
/// Scans the user's configured wallpaper folder, decodes thumbnails off the UI thread,
/// and applies the chosen wallpaper live (triggering Loom's animated HCT color transition).
class WallpaperCarousel final : public m3e::DCompWindow {
public:
    bool Init(const m3e::ii::Colors& colors, const std::wstring& dir);
    void Toggle();
    void Open();
    void Dismiss();
    [[nodiscard]] bool IsOpen() const noexcept { return open_; }

    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark) { macos_mode_ = on; dark_ = dark; if (IsVisible()) RequestFrame(); }
    void SetDirectory(const std::wstring& dir);

    /// User picked a new folder inside the carousel (saved to settings.json).
    std::function<void(const std::wstring& dir)> on_dir_changed;

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnWheel(float delta, float x, float y) override;
    void OnKeyDown(UINT vk) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class HotId { None, Close, PickFolder, Apply, RandomAnime, RandomSerious, Prev, Next, Card };
    struct Hot {
        D2D1_RECT_F rect{};
        HotId id = HotId::None;
        int a = 0;
    };
    struct Entry {
        std::wstring path;
        std::wstring name;
        std::shared_ptr<sys::Animation> thumb;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
        uint64_t generation = 0;
        bool failed = false;
    };

    void Reposition();
    void ScanFolder();
    std::wstring ResolveFolder() const;
    void RequestNearbyThumbs();
    void Select(int index);
    void ApplySelected();
    void ApplyRandom(bool anime);
    void PickFolder();
    ID2D1Bitmap1* BitmapFor(ID2D1DeviceContext5* ctx, Entry& e);
    const Hot* HitTest(float x, float y) const;
    [[nodiscard]] bool IsHover(HotId id, int a = 0) const { return hover_.id == id && hover_.a == a; }

    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    std::wstring configured_dir_;
    std::wstring active_dir_;
    std::wstring current_wallpaper_;
    bool open_ = false;
    bool picking_ = false;
    bool random_busy_ = false;
    std::wstring status_text_;
    uint64_t scan_epoch_ = 0;

    std::vector<Entry> items_;
    std::set<std::wstring> decoding_;
    int selected_ = 0;

    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMove, 0.002f};
    m3e::SpringValue index_spring_{0.0f, m3e::ii::motion::kElementMove, 0.002f};

    std::vector<Hot> hots_;
    Hot hover_{};
    Hot pressed_{};
};

} // namespace loom::shell
