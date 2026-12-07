#pragma once

#include <windows.h>
#include <d2d1_3.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwrite_3.h>
#include <dxgi1_3.h>
#include <wrl/client.h>

#include <cstdint>
#include <string>

namespace loom::m3e {

/// Base class for transparent, GPU-accelerated DirectComposition + Direct2D 1.3 windows.
/// Sleeps at 0.0% CPU when idle and wakes on input, timers, or active M3E spring animations.
class DCompWindow {
public:
    DCompWindow() = default;
    virtual ~DCompWindow();

    DCompWindow(const DCompWindow&) = delete;
    DCompWindow& operator=(const DCompWindow&) = delete;

    /// Creates the Win32 window and initializes D3D11/D2D1/DirectWrite/DirectComposition.
    /// Coordinates (x, y, width, height) are in physical screen pixels.
    bool Create(const wchar_t* title, int x, int y, int width, int height, UINT initial_dpi = 96);

    void Show();
    void Hide();
    void Close();

    /// Drops the swapchain and D2D target to release VRAM when a lazy overlay is hidden.
    void ReleaseGpuSurface();

    /// Requests at least one frame render (and starts VSync ticking if OnTick returns true).
    void RequestFrame();

    /// Runs the idle-sleep message loop until WM_QUIT.
    int RunMessageLoop();

    [[nodiscard]] HWND Hwnd() const noexcept { return hwnd_; }
    [[nodiscard]] float DpiScale() const noexcept { return static_cast<float>(dpi_) / 96.0f; }
    [[nodiscard]] float LogicalWidth() const noexcept { return static_cast<float>(width_px_) / DpiScale(); }
    [[nodiscard]] float LogicalHeight() const noexcept { return static_cast<float>(height_px_) / DpiScale(); }

protected:
    [[nodiscard]] ID2D1DeviceContext5* D2DContext() const noexcept { return d2d_ctx_.Get(); }
    [[nodiscard]] IDWriteFactory5* DWriteFactory() const noexcept { return dwrite_factory_.Get(); }

    virtual void OnCreated() {}
    /// Advance spring physics by dt seconds. Return true to keep ticking at VSync.
    virtual bool OnTick(float /*dt*/) { return false; }
    /// Render UI in logical DIPs (D2D transform is pre-scaled to monitor DPI).
    virtual void OnRender(ID2D1DeviceContext5* ctx, float width_dip, float height_dip) = 0;

    virtual void OnPointerMove(float /*x_dip*/, float /*y_dip*/) {}
    virtual void OnPointerLeave() {}
    virtual void OnPointerDown(float /*x_dip*/, float /*y_dip*/) {}
    virtual void OnPointerUp(float /*x_dip*/, float /*y_dip*/) {}
    virtual void OnKeyDown(UINT /*vk*/) {}
    virtual void OnTimer(UINT_PTR /*id*/) {}
    virtual void OnSystemStateDirty() {}

private:
    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);

    bool InitDeviceResources();
    bool CreateSwapChainAndTarget();
    void ResizeSurface(int width_px, int height_px);
    void RenderFrame();

    HWND hwnd_ = nullptr;
    UINT dpi_ = 96;
    int width_px_ = 100;
    int height_px_ = 44;
    bool visible_ = false;
    bool animating_ = false;
    bool tracking_mouse_ = false;

    Microsoft::WRL::ComPtr<ID3D11Device> d3d_device_;
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgi_device_;
    Microsoft::WRL::ComPtr<IDXGIFactory2> dxgi_factory_;
    // ID2D1Factory6 -> ID2D1Device5 -> ID2D1DeviceContext5 (SVG + color fonts, Win10 1703+).
    Microsoft::WRL::ComPtr<ID2D1Factory6> d2d_factory_;
    Microsoft::WRL::ComPtr<ID2D1Device5> d2d_device_;
    Microsoft::WRL::ComPtr<ID2D1DeviceContext5> d2d_ctx_;
    Microsoft::WRL::ComPtr<IDWriteFactory5> dwrite_factory_;

    Microsoft::WRL::ComPtr<IDCompositionDevice> dcomp_device_;
    Microsoft::WRL::ComPtr<IDCompositionTarget> dcomp_target_;
    Microsoft::WRL::ComPtr<IDCompositionVisual> dcomp_visual_;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> swap_chain_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> target_bitmap_;
};

} // namespace loom::m3e
