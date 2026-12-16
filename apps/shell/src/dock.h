#pragma once

#include "loom/m3e/motion/spring.h"
#include "loom/m3e/render/dcomp_window.h"
#include "loom/m3e/render/painter.h"
#include "loom/m3e/tokens/ii_theme.h"
#include "loom/sys/appbar.h"
#include "loom/sys/foreground.h"
#include "loom/sys/window_tracker.h"

#include <dwmapi.h>

#include <map>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::shell {

class Dock;

/// Live window previews above a dock icon (ii's DockApps preview popup), drawn with DWM
/// thumbnails: the compositor paints them, so they cost no capture and stay live.
class DockPreview final : public m3e::DCompWindow {
public:
    explicit DockPreview(Dock& dock) : dock_(dock) {}
    ~DockPreview() override;

    /// Shows the windows of `app` centered over `anchor_x` (screen px), its bottom at `bottom_y`.
    void Present(const sys::AppEntry& app, int anchor_x, int bottom_y, const RECT& work_area);
    /// Keeps the windows/titles in sync while open.
    void Update(const sys::AppEntry& app);
    void Dismiss();
    [[nodiscard]] bool IsOpenFor(const std::wstring& id) const { return open_ && app_id_ == id; }
    [[nodiscard]] bool IsOpen() const { return open_; }
    void SetColors(const m3e::ii::Colors& c);
    void SetMacOsMode(bool on, bool dark) { macos_mode_ = on; dark_ = dark; if (IsVisible()) RequestFrame(); }

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;

private:
    struct Thumb {
        HWND hwnd = nullptr;
        std::wstring title;
        HTHUMBNAIL handle = nullptr;
        SIZE source{};
        D2D1_RECT_F item{}, close{}, image{};
    };

    void SyncThumbs(const sys::AppEntry& app);
    void LayoutThumbs();
    void ReleaseThumbs();
    void PushThumbProperties();
    int HitItem(float x, float y, bool* on_close) const;

    Dock& dock_;
    bool open_ = false;
    std::wstring app_id_;
    std::vector<Thumb> thumbs_;
    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    m3e::SpringValue alpha_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    int hover_ = -1;
    bool hover_close_ = false;
    int pressed_ = -1;
    bool pressed_close_ = false;
    float content_w_ = 0, content_h_ = 0;
};

/// Native M3E / macOS Glass right-click context menu above a Dock app icon.
class DockContextMenu final : public m3e::DCompWindow {
public:
    explicit DockContextMenu(Dock& dock) : dock_(dock) {}

    void Present(const sys::AppEntry& app, int anchor_x, int bottom_y, const RECT& work_area);
    void Dismiss();
    [[nodiscard]] bool IsOpen() const noexcept { return open_; }
    void SetColors(const m3e::ii::Colors& c);
    void SetMacOsMode(bool on, bool dark) { macos_mode_ = on; dark_ = dark; if (IsVisible()) RequestFrame(); }

protected:
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnKeyDown(UINT vk) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    enum class Action { Launch, TogglePin, MinimizeOrFocus, OpenLocation, CloseAll };
    struct Row {
        Action action = Action::Launch;
        const wchar_t* icon = L"";
        std::wstring label;
        bool destructive = false;
        D2D1_RECT_F rect{};
    };

    Dock& dock_;
    bool open_ = false;
    sys::AppEntry app_{};
    std::vector<Row> rows_;
    m3e::ii::Colors colors_{};
    bool macos_mode_ = false;
    bool dark_ = true;
    m3e::SpringValue alpha_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    int hover_ = -1;
    int pressed_ = -1;
    float content_w_ = 220.0f;
    float content_h_ = 0.0f;
};

/// 2 px strip under the dock's spot that reveals it on hover: at the screen edge, or just
/// above a bottom taskbar. Not created when the taskbar auto-hides on that edge, so the two
/// never compete for the same pixels.
class DockEdgeTrigger final : public m3e::DCompWindow {
public:
    explicit DockEdgeTrigger(Dock& dock) : dock_(dock) {}

protected:
    void OnRender(ID2D1DeviceContext5*, float, float) override {}
    void OnPointerMove(float, float) override;

private:
    Dock& dock_;
};

/// ii's dock: pin toggle, pinned + running apps with window-count dots, overview button.
/// Floats above the Windows taskbar; shows on the empty desktop, on hover, or when pinned.
class Dock final : public m3e::DCompWindow {
public:
    Dock(sys::WindowTracker& tracker, sys::ServiceThread& thread);
    ~Dock() override;

    /// `taskbar_hidden`: Loom hid Explorer's taskbar, so the bottom edge is free for the dock.
    bool Init(const m3e::ii::Colors& colors, bool taskbar_hidden);
    /// The screen edge changed (`g_flipped`, Windows Glass layout): move to it now.
    void ApplyLayout();
    void SetColors(const m3e::ii::Colors& colors);
    void SetForeground(const sys::ActiveWindowInfo& info);
    void SetFullscreenHidden(bool hidden);
    /// The start button: Loom's Start (Windows' Start when unset).
    std::function<void()> on_apps;
    /// Settings: show the dock at all, ii's monochrome icons, pinned state.
    void SetEnabled(bool enabled);
    void SetMonochrome(bool monochrome);
    /// Icon shape, as Android icon packs: 0 the app's own, 1 circle, 2 squircle, 3 rounded square.
    /// Shaped icons sit on a tonal plate of that shape.
    void SetIconShape(int shape);
    void SetPinned(bool pinned);
    /// Look of the start ("apps") button: an id from start_icons.h.
    void SetStartIcon(const std::string& id);
    /// Start button first (as Windows' taskbar) or last (as ii); the pin toggle takes the other end.
    void SetStartLeft(bool left);
    /// Loom's Start is open: show the dock under it (Win key), even when it auto-hides.
    void SetStartOpen(bool open);
    /// Size in % (Loom settings), the macOS-style zoom under the pointer, the Christmas look.
    void SetSize(int percent);
    void SetMagnify(bool on);
    void SetChristmas(bool on);
    void SetMacOsMode(bool on, bool dark = true);
    /// The user toggled the pin button (saved with the settings).
    std::function<void(bool pinned)> on_pinned;
    /// Fired when the pinned dock's reserved band or visible bar rect changes (side panels reposition).
    std::function<void()> on_layout_changed;
    /// Visible pill rect in screen pixels (empty while hidden/animating out), used by Snowfall.
    [[nodiscard]] RECT PillScreenRect() const;
    /// Screen-pixel target rect for a window's Dock icon (falls back to bottom-center if hidden/untracked), used by WindowFX.
    [[nodiscard]] RECT IconScreenRectFor(HWND hwnd) const;
    /// Triggers a juicy physical bounce on the Dock icon owning `hwnd` (or nearest to `fallback_x` if already closed).
    void BounceIconFor(HWND hwnd, int fallback_screen_x = -1, float strength = 1.0f);
    /// Cached high-res app icon pixels for `hwnd` (used by Android app-morph animations in WindowFX).
    [[nodiscard]] std::shared_ptr<const sys::IconPixels> IconPixelsFor(HWND hwnd) const;

    // From the preview, context menu and edge trigger windows.
    void OnPreviewHover(bool hovered);
    void OnEdgeHover();
    void ActivateFromPreview(HWND hwnd);
    void OnMenuClosed();
    void TogglePinById(const std::wstring& id);
    [[nodiscard]] float Scale() const { return DpiScale(); }

protected:
    void OnCreated() override;
    bool OnTick(float dt) override;
    void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) override;
    void OnPointerMove(float x, float y) override;
    void OnPointerLeave() override;
    void OnPointerDown(m3e::PointerButton button, float x, float y) override;
    void OnPointerUp(m3e::PointerButton button, float x, float y) override;
    void OnTimer(UINT_PTR id) override;
    void OnSystemStateDirty() override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;

private:
    struct Item {
        sys::AppEntry app;
        m3e::SpringValue presence{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
        m3e::SpringValue hover{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
        m3e::SpringValue mag{1.0f, m3e::ii::motion::kElementMoveFast, 0.001f};  // zoom under the pointer
        m3e::SpringValue bounce{0.0f, m3e::SpringSpec{420.0f, 0.44f}, 0.05f};   // vertical jump when window arrives/launches
        bool gone = false;
        D2D1_RECT_F rect{};
        float base_cx = 0.0f;  // centre without zoom, which the zoom is measured from
    };
    struct Icon {
        std::shared_ptr<const sys::IconPixels> source;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> color, mono;
        uint64_t generation = 0;
        D2D1_RECT_F src{};  // the opaque part, squared: padded icons are drawn as big as the rest
    };
    enum class Hit { None, Pin, App, Apps };

    void Merge(sys::TaskState state);
    void Relayout();          // recompute widths and resize the window if needed
    void Reposition();
    void UpdateReveal();
    void ScheduleHide();
    void ScheduleHoverPreview();
    void TogglePin(size_t index);
    void RebuildPinsFromItems();
    void OpenContextMenu(size_t index);
    void SavePins() const;
    void ClickApp(size_t index);
    Hit HitTest(float x, float y, size_t* index) const;
    /// Row width in DIPs: at the springs' targets, or as currently animated.
    [[nodiscard]] float ContentWidth(bool animated) const;
    [[nodiscard]] bool IsActiveApp(const sys::AppEntry& app) const;
    ID2D1Bitmap1* IconBitmap(ID2D1DeviceContext5* ctx, const sys::AppEntry& app, D2D1_RECT_F* src);
    /// px per dock unit: DPI scale times the effective dock scale (shrinks to fit the monitor).
    [[nodiscard]] float U() const { return DpiScale() * eff_scale_; }
    void UpdateFitScale(int monitor_w_px);
    void UpdateMagnify();
    void Grow(bool on);  // room above and beside the dock while the zoom is on
    /// The window always keeps the zoom's room (resizing it showed the old frame at the new
    /// position for a moment); outside a hover only the bar itself takes the pointer.
    void ApplyHitRegion();

    sys::WindowTracker& tracker_;
    sys::ServiceThread& thread_;
    sys::AppBar appbar_;
    std::unique_ptr<DockPreview> preview_;
    std::unique_ptr<DockContextMenu> menu_;
    std::unique_ptr<DockEdgeTrigger> edge_;
    m3e::ii::Colors colors_{};

    std::vector<Item> items_;
    std::vector<sys::PinnedApp> pins_;
    std::map<std::wstring, Icon> icons_;
    std::map<std::wstring, size_t> last_focused_;
    int pinned_count_ = 0;

    bool pinned_ = false;
    bool hovered_ = false;
    bool preview_hovered_ = false;
    bool edge_hovered_ = false;
    bool desktop_focused_ = false;
    bool fullscreen_hidden_ = false;
    bool shell_overlay_ = false;
    bool enabled_ = true;
    bool monochrome_ = true;
    int icon_shape_ = 0;
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> squircle_;  // unit superellipse, |x|^5 + |y|^5 = 1
    uint64_t squircle_gen_ = 0;
    void DrawIconPlate(m3e::Painter& p, D2D1_RECT_F r);
    void ApplySuppression();  // Windows' Start/search is open: step aside, even when pinned
    HWND foreground_ = nullptr;

    Hit hover_hit_ = Hit::None;
    size_t hover_index_ = 0;
    Hit pressed_hit_ = Hit::None;
    size_t pressed_index_ = 0;
    size_t drag_index_ = static_cast<size_t>(-1);
    float drag_start_x_ = 0.0f;
    float drag_x_ = 0.0f;
    bool drag_active_ = false;
    bool drag_reordered_ = false;

    m3e::SpringValue reveal_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue pin_hover_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    m3e::SpringValue pin_on_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    std::string start_icon_ = "apps";
    bool start_left_ = true;
    bool start_open_ = false;
    [[nodiscard]] bool WantShown() const;
    m3e::SpringValue apps_hover_{0.0f, m3e::ii::motion::kElementMoveFast, 0.002f};
    D2D1_RECT_F pin_rect_{}, apps_rect_{};
    float size_ = 1.0f;
    float eff_scale_ = 1.0f;  // <= size_; shrinks automatically so many apps never overflow the monitor
    float mag_gain_ = 1.0f;   // 0..1 taper on magnification width when near full monitor width
    bool magnify_ = false;
    bool magnify_pref_ = false;  // the user's choice; off while the dock is at the top
    bool christmas_ = false;
    bool macos_mode_ = false;
    bool dark_ = true;
    bool grown_ = false;
    bool repositioning_ = false;
    float pointer_x_ = -1.0f;
    float apps_base_cx_ = 0.0f;
    m3e::SpringValue apps_mag_{1.0f, m3e::ii::motion::kElementMoveFast, 0.001f};
    int window_width_px_ = 0;
    int last_content_px_ = 0;
    float last_eff_scale_ = 1.0f;
    RECT work_{};
};

} // namespace loom::shell
