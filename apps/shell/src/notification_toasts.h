#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/sys/notifications.h"

#include <wrl/client.h>

#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::shell {

/// Pixel / Material 3 Expressive & macOS Liquid Glass floating notification toasts.
///
/// Features:
///  - Fluid 60/120 fps spring slide-in, vertical stack reflow, and 1:1 horizontal swipe-to-dismiss.
///  - Hover pauses auto-dismiss countdown and shows the close pill.
///  - Connected to ALL personalization: dynamic HCT colors, dark/light, M3E vs macOS Glass,
///    global surface transparency (SurfaceFill), dynamic font, UI scale, Game Mode, and fullscreen suppression.
///  - 0% idle CPU and 0 MB idle VRAM (hides and releases GPU swapchain when stack is empty).
class NotificationToasts final : public m3e::DCompWindow {
public:
    enum class Position { TopRight = 0, TopCenter = 1, BottomRight = 2 };

    ~NotificationToasts() override;
    bool Init(const m3e::ii::Colors& colors, bool dark);
    void SetColors(const m3e::ii::Colors& colors, bool dark);
    void SetMacOsMode(bool on, bool dark);
    void SetEnabled(bool enabled);
    void SetPosition(int pos);
    void SetFullscreenHidden(bool hidden);

    /// Pushes a live notification onto the floating stack.
    void Push(const sys::NotificationItem& item);
    /// Pushes an expressive preview notification (from Settings -> Extras).
    void PushDemo();
    /// Dismisses all currently visible toasts cleanly.
    void ClearAll();

    /// Fired when the user clicks a toast body (e.g., to open/focus the owning app or right sidebar).
    std::function<void(const std::wstring& app_id)> on_activate;
    /// Fired immediately when Windows' native toast window tries to show so NotificationService can poll at once.
    std::function<void()> on_native_toast;
    /// Called internally by the WinEvent hook when ShellExperienceHost tries to show a native toast.
    void HandleNativeToastEvent(HWND hwnd, DWORD event);

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    struct Toast {
        int64_t id = 0;
        std::wstring app_id;
        std::wstring app_name;
        std::wstring title;
        std::wstring body;
        std::shared_ptr<const sys::IconPixels> icon;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
        uint64_t bitmap_gen = 0;

        float height = 84.0f;
        float title_h = 18.0f;  // whole lines of title (max 2) and body (max 4), measured in Push
        float body_h = 0.0f;
        float elapsed = 0.0f;
        float duration = 5.4f;
        bool closing = false;
        bool hovered = false;

        m3e::SpringValue enter{0.0f, m3e::SpringSpec{380.0f, 0.72f}, 0.002f};
        m3e::SpringValue y{0.0f, m3e::SpringSpec{420.0f, 0.80f}, 0.15f};
        m3e::SpringValue drag_x{0.0f, m3e::SpringSpec{460.0f, 0.76f}, 0.2f};
        m3e::SpringValue drag_y{0.0f, m3e::SpringSpec{460.0f, 0.76f}, 0.2f};
        D2D1_RECT_F card_rect{};
        D2D1_RECT_F close_rect{};
    };

    void Reposition();
    void LayoutTargets();
    void ApplyHitRegion();
    void DismissToast(size_t index, float fling_dir = 1.0f, bool fling_up = false);
    void SyncNativeSuppression();
    void RestoreNativeToasts();
    ID2D1Bitmap1* IconBitmap(ID2D1DeviceContext5* ctx, Toast& t);

    m3e::ii::Colors colors_{};
    bool dark_ = true;
    bool macos_mode_ = false;
    bool enabled_ = true;
    bool fullscreen_hidden_ = false;
    Position pos_ = Position::TopCenter;

    std::vector<Toast> toasts_;
    int hover_idx_ = -1;
    bool hover_close_ = false;
    int drag_idx_ = -1;
    float drag_start_x_ = 0.0f;
    float drag_start_y_ = 0.0f;
    bool dragging_ = false;
    bool dragging_up_ = false;
    int64_t demo_seq_ = -1;

    HWINEVENTHOOK native_hook_ = nullptr;
    HWND suppressed_native_ = nullptr;
    ULONGLONG last_native_wake_ = 0;
};

} // namespace loom::shell
