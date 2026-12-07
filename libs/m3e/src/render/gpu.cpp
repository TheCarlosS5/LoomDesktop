#include "loom/m3e/render/gpu.h"
#include "loom/core/log.h"

#include <iterator>

namespace loom::m3e {

GpuContext& GpuContext::Get() {
    static GpuContext instance;
    return instance;
}

void GpuContext::Reset() {
    dcomp_device_.Reset();
    d2d_device_.Reset();
    d2d_factory_.Reset();
    dxgi_factory_.Reset();
    dxgi_device_.Reset();
    d3d_device_.Reset();
}

bool GpuContext::EnsureCreated() {
    if (d3d_device_ && d2d_device_ && dcomp_device_) {
        return true;
    }
    return Recreate();
}

bool GpuContext::Recreate() {
    Reset();

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#ifdef _DEBUG
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
    const D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
    };

    HRESULT hr = D3D11CreateDevice(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
        levels, static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION,
        &d3d_device_, nullptr, nullptr);
    if (FAILED(hr)) {
        // WARP keeps the shell usable on machines without a working GPU driver.
        hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
            levels, static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION,
            &d3d_device_, nullptr, nullptr);
    }
    if (FAILED(hr) || !d3d_device_) {
        loom::core::LogError(L"D3D11CreateDevice failed");
        Reset();
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    D2D1_FACTORY_OPTIONS d2d_opts{};
    if (FAILED(d3d_device_.As(&dxgi_device_)) ||
        FAILED(dxgi_device_->GetAdapter(&adapter)) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(&dxgi_factory_))) ||
        FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory6), &d2d_opts, &d2d_factory_)) ||
        FAILED(d2d_factory_->CreateDevice(dxgi_device_.Get(), &d2d_device_)) ||
        FAILED(DCompositionCreateDevice(dxgi_device_.Get(), IID_PPV_ARGS(&dcomp_device_)))) {
        loom::core::LogError(L"GPU device chain creation failed");
        Reset();
        return false;
    }

    ++generation_;
    return true;
}

IDWriteFactory5* GpuContext::DWrite() {
    if (!dwrite_factory_) {
        DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory5),
            reinterpret_cast<IUnknown**>(dwrite_factory_.ReleaseAndGetAddressOf()));
    }
    return dwrite_factory_.Get();
}

} // namespace loom::m3e
