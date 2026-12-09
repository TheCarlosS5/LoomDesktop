#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"

#include <dwmapi.h>

#include <string>
#include <vector>

namespace loom::shell {

/// Native Loom Alt+Tab window switcher with live DWM thumbnails.
/// Driven directly by StartBlocker's non-blocking messages (kWmAltTabStep / Commit / Cancel).
class AltTabSwitcher final : public m3e::DCompWindow {
public:
    ~AltTabSwitcher() override;

    bool Init(const m3e::ii::Colors& colors);
    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark);

    void Step(bool reverse);
    void Commit();
    void Cancel();
    [[nodiscard]] bool IsOpen() const noexcept { return open_; }

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    struct Entry {
        HWND hwnd = nullptr;
        std::wstring title;
        HTHUMBNAIL thumb = nullptr;
        SIZE source{};
        D2D1_RECT_F card{};
        D2D1_RECT_F preview{};
    };

    void CollectWindows();
    void LayoutAndPosition();
    void PushThumbnails();
    void ReleaseThumbnails();
    int HitCard(float x, float y) const;

    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    bool open_ = false;
    int selected_ = 0;
    int hover_ = -1;
    ULONGLONG opened_at_ = 0;
    ULONGLONG commit_pending_ = 0;
    D2D1_RECT_F panel_{};
    std::vector<Entry> entries_;
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
};

} // namespace loom::shell
