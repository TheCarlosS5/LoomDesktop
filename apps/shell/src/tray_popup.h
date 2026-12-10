#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/sys/tray_host.h"

#include <d2d1_3.h>
#include <wrl/client.h>

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace loom::shell {

/// GPU bitmaps of tray icons for one window (rebuilt when the icon or the device changes).
class TrayIconCache {
public:
    ID2D1Bitmap1* Get(ID2D1DeviceContext5* ctx, const sys::TrayItem& item, bool mono);
    /// Forgets icons no longer in `items`.
    void Retain(const std::vector<sys::TrayItem>& items);
    void Clear() { slots_.clear(); }

private:
    struct Slot {
        std::shared_ptr<const sys::IconPixels> pixels;
        bool mono = false;
        uint64_t generation = 0;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
    };
    std::unordered_map<std::wstring, Slot> slots_;
};

/// ii's SysTrayItem look: the icon, desaturated with a faint overlay when monochrome.
void DrawTrayIcon(m3e::Painter& p, ID2D1Bitmap1* bitmap, D2D1_RECT_F r, bool mono, const m3e::ii::Colors& colors);

/// ii's StyledToolTip under the bar (inverse surface, small text). Never takes the mouse.
class TrayTooltip final : public m3e::DCompWindow {
public:
    bool Init(const m3e::ii::Colors& colors);
    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark);
    /// `anchor_x`: screen pixel the tip centers on; `top`: screen pixel row it starts at.
    void ShowText(const std::wstring& text, int anchor_x, int top);
    void Dismiss();

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;

private:
    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    std::vector<std::wstring> lines_;
    bool shown_ = false;
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
};

/// ii's tray overflow (StyledPopup): a grid of the icons that do not fit in the bar.
class TrayOverflow final : public m3e::DCompWindow {
public:
    bool Init(const m3e::ii::Colors& colors);
    void SetColors(const m3e::ii::Colors& colors);
    void SetMacOsMode(bool on, bool dark);
    void SetMonochrome(bool mono);
    void Open(std::vector<sys::TrayItem> items, int anchor_x, int top);
    void SetItems(std::vector<sys::TrayItem> items);
    void Dismiss();
    [[nodiscard]] bool IsOpen() const noexcept { return open_; }

    /// Drag in progress (from the bar or from here): `hidden_key`'s cell is left empty and,
    /// while the pointer is over this popup, `ghost` follows it. Empty key: no drag.
    void SetDrag(const std::wstring& hidden_key, const sys::TrayItem* ghost, POINT screen);
    /// The cell an icon dropped at `screen` would take (0..item count).
    [[nodiscard]] int CellAt(POINT screen) const;

    enum class DragPhase { Start, Move, Drop, Cancel };
    /// An icon of this popup is being dragged (screen coordinates): the bar decides where it goes.
    std::function<void(const std::wstring& key, POINT screen, DragPhase phase)> on_drag;
    std::function<void(const std::wstring& key, sys::TrayHost::Click click)> on_click;
    /// Hovered item (empty key: none) with the screen point a tooltip should center on.
    std::function<void(const std::wstring& key, const std::wstring& tip, int x, int top)> on_hover;
    std::function<void()> on_closed;

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    void Reposition();
    [[nodiscard]] int HitTest(float x, float y) const;
    [[nodiscard]] D2D1_RECT_F CellRect(int index) const;

    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    bool mono_ = true;
    std::vector<sys::TrayItem> items_;
    TrayIconCache icons_;
    int anchor_x_ = 0, top_ = 0;
    int columns_ = 1;
    int hover_ = -1, pressed_ = -1;
    std::wstring last_click_key_;
    // Dragging
    bool drag_pending_ = false, dragging_ = false;
    float drag_x_ = 0, drag_y_ = 0;
    std::wstring drag_key_;
    std::wstring hidden_key_;
    std::shared_ptr<sys::TrayItem> ghost_;
    POINT ghost_pt_{};
    ULONGLONG last_click_at_ = 0;
    bool open_ = false;
    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
};

} // namespace loom::shell
