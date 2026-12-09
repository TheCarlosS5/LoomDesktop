#pragma once

#include "loom/m3e/render/gpu.h"

#include <windows.h>
#include <d2d1_3.h>
#include <wrl/client.h>

#include <cstdint>
#include <functional>

namespace loom::m3e {

/// Loom's own size on top of Windows' display scaling (1 = as Windows says). Set it before
/// creating windows: every window takes its DPI from LoomDpiForMonitor().
void SetUiScale(float scale) noexcept;
[[nodiscard]] float UiScale() noexcept;
/// A monitor's effective DPI times Loom's size.
[[nodiscard]] UINT LoomDpiForMonitor(HMONITOR monitor) noexcept;
/// A DPI Windows reported (WM_DPICHANGED) times Loom's size.
[[nodiscard]] UINT LoomDpi(UINT windows_dpi) noexcept;

/// Global surface transparency in percent (0 = opaque, 15..75 = translucent).
/// Applies to every Loom surface (bar, hub, sidebars, dock, widgets, menus, pills) while keeping text opaque.
void SetSurfaceTransparency(int percent) noexcept;
[[nodiscard]] int SurfaceTransparency() noexcept;
[[nodiscard]] float SurfaceOpacity() noexcept;

struct WindowOptions {
    bool topmost = true;
    /// Clicking never activates the window, so the app the user was in keeps focus
    /// (the bar must not become "the active window" it is reporting).
    bool no_activate = true;
    /// Input passes through to whatever is below (decorative surfaces such as screen corners).
    bool click_through = false;
};

enum class PointerButton { Left, Right, Middle, Back, Forward };

/// Base class for transparent, GPU-accelerated DirectComposition + Direct2D windows.
/// Sleeps at 0% CPU when idle and only ticks while OnTick() reports running springs.
class DCompWindow {
public:
    DCompWindow() = default;
    virtual ~DCompWindow();

    DCompWindow(const DCompWindow&) = delete;
    DCompWindow& operator=(const DCompWindow&) = delete;

    /// Creates the window and its composition surface. Coordinates are physical pixels.
    bool Create(const wchar_t* title, int x, int y, int width, int height, UINT dpi, const WindowOptions& options = {});

    void Show();
    /// Shows the window and gives it keyboard focus (panels with text input). The window that had
    /// the focus gets it back when this one hides while still holding it (Esc, a click inside),
    /// unless an app was just launched: otherwise that app stays unfocused and the next Alt+Tab
    /// only re-focuses it instead of switching.
    void ShowActivated();

    /// Runs `task` on this window's UI thread (from any thread). Returns false, dropping the
    /// task, if the window is gone. Tasks only run while the window exists.
    static bool PostUiTask(HWND hwnd, std::function<void()> task);
    void Hide();
    void Close();
    [[nodiscard]] bool IsVisible() const noexcept { return visible_; }

    /// Moves/resizes the window (physical pixels) and its swapchain.
    void SetBounds(int x, int y, int width, int height);
    void SetDpi(UINT dpi);

    /// Drops the swapchain to release VRAM while a lazy overlay is hidden.
    void ReleaseGpuSurface();

    /// Renders at least one more frame (and keeps ticking while OnTick returns true).
    void RequestFrame();

    /// Runs the shared idle-sleep message loop until WM_QUIT (drives every DCompWindow).
    static int RunMessageLoop();

    [[nodiscard]] HWND Hwnd() const noexcept { return hwnd_; }
    [[nodiscard]] UINT Dpi() const noexcept { return dpi_; }
    [[nodiscard]] float DpiScale() const noexcept { return static_cast<float>(dpi_) / 96.0f; }
    [[nodiscard]] float LogicalWidth() const noexcept { return static_cast<float>(width_px_) / DpiScale(); }
    [[nodiscard]] float LogicalHeight() const noexcept { return static_cast<float>(height_px_) / DpiScale(); }

protected:
    virtual void OnCreated() {}
    /// Advance animations by dt seconds. Return true to keep ticking at VSync.
    virtual bool OnTick(float /*dt*/) { return false; }
    /// Render in DIPs: the context DPI already matches the monitor.
    virtual void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) = 0;

    virtual void OnPointerMove(float /*x_dip*/, float /*y_dip*/) {}
    virtual void OnPointerLeave() {}
    virtual void OnPointerDown(PointerButton /*button*/, float /*x_dip*/, float /*y_dip*/) {}
    virtual void OnPointerUp(PointerButton /*button*/, float /*x_dip*/, float /*y_dip*/) {}
    /// delta > 0 scrolls up/away from the user (one notch = 1.0).
    virtual void OnWheel(float /*delta*/, float /*x_dip*/, float /*y_dip*/) {}
    virtual void OnKeyDown(UINT /*vk*/) {}
    /// Translated characters (WM_CHAR), UTF-16 code units.
    virtual void OnChar(wchar_t /*ch*/) {}
    virtual void OnTimer(UINT_PTR /*id*/) {}
    virtual void OnSystemStateDirty() {}
    /// Sees every message first. Return true (and set result) to consume it.
    virtual bool OnMessage(UINT /*msg*/, WPARAM /*wp*/, LPARAM /*lp*/, LRESULT& /*result*/) { return false; }

private:
    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);

    bool BuildSurface();
    void DropSurface();
    void ResizeSurface(int width_px, int height_px);
    /// Returns true while this window wants more frames.
    bool TickAndRender(float dt);
    void RenderFrame();
    void HandleDeviceLoss();
    void PointerEvent(UINT msg, WPARAM wp, LPARAM lp);

    HWND hwnd_ = nullptr;
    UINT dpi_ = 96;
    int width_px_ = 1;
    int height_px_ = 1;
    bool visible_ = false;
    HWND focus_return_ = nullptr;
    bool animating_ = false;
    bool tracking_mouse_ = false;
    uint64_t gpu_generation_ = 0;

    Microsoft::WRL::ComPtr<ID2D1DeviceContext5> d2d_ctx_;
    Microsoft::WRL::ComPtr<IDCompositionTarget> dcomp_target_;
    Microsoft::WRL::ComPtr<IDCompositionVisual> dcomp_visual_;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> swap_chain_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> target_bitmap_;
};

} // namespace loom::m3e
