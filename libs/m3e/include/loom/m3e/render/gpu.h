#pragma once

#include <windows.h>
#include <d2d1_3.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwrite_3.h>
#include <dxgi1_3.h>
#include <wrl/client.h>

#include <cstdint>

namespace loom::m3e {

/// Process-wide GPU objects shared by every DCompWindow on the UI thread:
/// one D3D11 device, one D2D device and one DirectComposition device, so extra
/// surfaces (screen corners, popups) cost a swapchain, not a whole device.
/// Not thread-safe: use from the UI thread only.
class GpuContext {
public:
    static GpuContext& Get();

    /// Creates the devices if needed. Returns false if no D3D11 device can be made.
    bool EnsureCreated();

    /// Drops and recreates every device after DXGI_ERROR_DEVICE_REMOVED/RESET or
    /// D2DERR_RECREATE_TARGET. Windows notice through Generation() and rebuild.
    bool Recreate();

    /// Bumped on every successful (re)creation.
    [[nodiscard]] uint64_t Generation() const noexcept { return generation_; }

    [[nodiscard]] ID3D11Device* D3D() const noexcept { return d3d_device_.Get(); }
    [[nodiscard]] IDXGIFactory2* DxgiFactory() const noexcept { return dxgi_factory_.Get(); }
    [[nodiscard]] ID2D1Factory6* D2DFactory() const noexcept { return d2d_factory_.Get(); }
    [[nodiscard]] ID2D1Device5* D2DDevice() const noexcept { return d2d_device_.Get(); }
    [[nodiscard]] IDCompositionDevice* DComp() const noexcept { return dcomp_device_.Get(); }
    /// DirectWrite is device-independent and survives device loss.
    [[nodiscard]] IDWriteFactory5* DWrite();

private:
    GpuContext() = default;
    void Reset();

    uint64_t generation_ = 0;
    Microsoft::WRL::ComPtr<ID3D11Device> d3d_device_;
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgi_device_;
    Microsoft::WRL::ComPtr<IDXGIFactory2> dxgi_factory_;
    Microsoft::WRL::ComPtr<ID2D1Factory6> d2d_factory_;
    Microsoft::WRL::ComPtr<ID2D1Device5> d2d_device_;
    Microsoft::WRL::ComPtr<IDCompositionDevice> dcomp_device_;
    Microsoft::WRL::ComPtr<IDWriteFactory5> dwrite_factory_;
};

} // namespace loom::m3e
