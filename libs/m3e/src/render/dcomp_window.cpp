#include "loom/m3e/render/dcomp_window.h"
#include "loom/core/event_bus.h"
#include "loom/core/log.h"

#include <windowsx.h>
#include <algorithm>

namespace loom::m3e {
namespace {

constexpr wchar_t kWindowClassName[] = L"LoomDesktop.DCompWindow";

} // namespace

DCompWindow::~DCompWindow() {
    ReleaseGpuSurface();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

bool DCompWindow::Create(const wchar_t* title, int x, int y, int width, int height, UINT initial_dpi) {
    dpi_ = initial_dpi ? initial_dpi : 96;
    width_px_ = std::max(1, width);
    height_px_ = std::max(1, height);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProcStatic;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWindowClassName;
    RegisterClassExW(&wc);

    const DWORD ex_style = WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW;
    const DWORD style = WS_POPUP;

    hwnd_ = CreateWindowExW(
        ex_style,
        kWindowClassName,
        title ? title : L"LoomDesktop",
        style,
        x, y, width_px_, height_px_,
        nullptr, nullptr, GetModuleHandleW(nullptr), this);

    if (!hwnd_) {
        loom::core::LogError(L"CreateWindowExW failed");
        return false;
    }

    if (!InitDeviceResources()) {
        return false;
    }

    if (!CreateSwapChainAndTarget()) {
        return false;
    }

    OnCreated();
    return true;
}

bool DCompWindow::InitDeviceResources() {
    // Drop every device-bound object first so device-lost recovery can rebuild cleanly.
    // An HWND accepts only one live IDCompositionTarget: the old one must be released
    // before CreateTargetForHwnd, or it fails with DCOMPOSITION_ERROR_WINDOW_ALREADY_COMPOSED.
    if (d2d_ctx_) d2d_ctx_->SetTarget(nullptr);
    target_bitmap_.Reset();
    swap_chain_.Reset();
    dcomp_visual_.Reset();
    dcomp_target_.Reset();
    dcomp_device_.Reset();
    d2d_ctx_.Reset();
    d2d_device_.Reset();
    d2d_factory_.Reset();
    dxgi_factory_.Reset();
    dxgi_device_.Reset();
    d3d_device_.Reset();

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
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        flags,
        levels,
        static_cast<UINT>(std::size(levels)),
        D3D11_SDK_VERSION,
        &d3d_device_,
        nullptr,
        nullptr);

    if (FAILED(hr)) {
        // Fallback to WARP if hardware D3D11 is unavailable (e.g., headless VM).
        hr = D3D11CreateDevice(
            nullptr,
            D3D_DRIVER_TYPE_WARP,
            nullptr,
            flags,
            levels,
            static_cast<UINT>(std::size(levels)),
            D3D11_SDK_VERSION,
            &d3d_device_,
            nullptr,
            nullptr);
    }
    if (FAILED(hr) || !d3d_device_) {
        loom::core::LogError(L"D3D11CreateDevice failed");
        return false;
    }

    if (FAILED(d3d_device_.As(&dxgi_device_))) return false;

    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    if (FAILED(dxgi_device_->GetAdapter(&adapter))) return false;
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(&dxgi_factory_)))) return false;

    D2D1_FACTORY_OPTIONS d2d_opts{};
    if (FAILED(D2D1CreateFactory(
            D2D1_FACTORY_TYPE_SINGLE_THREADED,
            __uuidof(ID2D1Factory6),
            &d2d_opts,
            &d2d_factory_))) {
        return false;
    }

    if (FAILED(d2d_factory_->CreateDevice(dxgi_device_.Get(), &d2d_device_))) return false;
    if (FAILED(d2d_device_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2d_ctx_))) return false;

    if (FAILED(DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory5),
            reinterpret_cast<IUnknown**>(dwrite_factory_.ReleaseAndGetAddressOf())))) {
        return false;
    }

    if (FAILED(DCompositionCreateDevice(
            dxgi_device_.Get(), IID_PPV_ARGS(&dcomp_device_)))) {
        return false;
    }

    if (FAILED(dcomp_device_->CreateTargetForHwnd(hwnd_, TRUE, &dcomp_target_))) return false;
    if (FAILED(dcomp_device_->CreateVisual(&dcomp_visual_))) return false;
    if (FAILED(dcomp_target_->SetRoot(dcomp_visual_.Get()))) return false;

    return true;
}

bool DCompWindow::CreateSwapChainAndTarget() {
    if (!dxgi_factory_ || !d3d_device_ || !d2d_ctx_ || !dcomp_visual_) {
        return false;
    }

    target_bitmap_.Reset();
    d2d_ctx_->SetTarget(nullptr);

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = static_cast<UINT>(std::max(1, width_px_));
    desc.Height = static_cast<UINT>(std::max(1, height_px_));
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

    HRESULT hr = dxgi_factory_->CreateSwapChainForComposition(
        d3d_device_.Get(), &desc, nullptr, &swap_chain_);
    if (FAILED(hr) || !swap_chain_) {
        loom::core::LogError(L"CreateSwapChainForComposition failed");
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGISurface> surface;
    if (FAILED(swap_chain_->GetBuffer(0, IID_PPV_ARGS(&surface)))) return false;

    const float dpi_f = static_cast<float>(dpi_);
    const D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        dpi_f,
        dpi_f);

    if (FAILED(d2d_ctx_->CreateBitmapFromDxgiSurface(surface.Get(), &props, &target_bitmap_))) {
        return false;
    }

    d2d_ctx_->SetDpi(dpi_f, dpi_f);
    d2d_ctx_->SetTarget(target_bitmap_.Get());

    if (FAILED(dcomp_visual_->SetContent(swap_chain_.Get()))) return false;
    if (FAILED(dcomp_device_->Commit())) return false;

    return true;
}

void DCompWindow::ReleaseGpuSurface() {
    if (d2d_ctx_) {
        d2d_ctx_->SetTarget(nullptr);
    }
    target_bitmap_.Reset();
    if (dcomp_visual_) {
        dcomp_visual_->SetContent(nullptr);
    }
    if (dcomp_device_) {
        dcomp_device_->Commit();
    }
    swap_chain_.Reset();
}

void DCompWindow::ResizeSurface(int width_px, int height_px) {
    width_px_ = std::max(1, width_px);
    height_px_ = std::max(1, height_px);
    if (!swap_chain_) {
        CreateSwapChainAndTarget();
        return;
    }

    d2d_ctx_->SetTarget(nullptr);
    target_bitmap_.Reset();

    HRESULT hr = swap_chain_->ResizeBuffers(
        2,
        static_cast<UINT>(width_px_),
        static_cast<UINT>(height_px_),
        DXGI_FORMAT_B8G8R8A8_UNORM,
        0);

    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        ReleaseGpuSurface();
        InitDeviceResources();
        CreateSwapChainAndTarget();
        return;
    }

    Microsoft::WRL::ComPtr<IDXGISurface> surface;
    if (SUCCEEDED(swap_chain_->GetBuffer(0, IID_PPV_ARGS(&surface)))) {
        const float dpi_f = static_cast<float>(dpi_);
        const D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            dpi_f,
            dpi_f);
        if (SUCCEEDED(d2d_ctx_->CreateBitmapFromDxgiSurface(surface.Get(), &props, &target_bitmap_))) {
            d2d_ctx_->SetDpi(dpi_f, dpi_f);
            d2d_ctx_->SetTarget(target_bitmap_.Get());
        }
    }
}

void DCompWindow::Show() {
    if (!hwnd_) return;
    if (!swap_chain_) {
        CreateSwapChainAndTarget();
    }
    visible_ = true;
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    RequestFrame();
}

void DCompWindow::Hide() {
    visible_ = false;
    animating_ = false;
    if (hwnd_) {
        ShowWindow(hwnd_, SW_HIDE);
    }
}

void DCompWindow::Close() {
    if (hwnd_) {
        PostMessageW(hwnd_, WM_CLOSE, 0, 0);
    }
}

void DCompWindow::RequestFrame() {
    animating_ = true;
}

void DCompWindow::RenderFrame() {
    if (!visible_ || !d2d_ctx_) return;
    if (!swap_chain_ && !CreateSwapChainAndTarget()) return;

    d2d_ctx_->BeginDraw();
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Identity());
    d2d_ctx_->Clear(D2D1::ColorF(0, 0, 0, 0));

    OnRender(d2d_ctx_.Get(), LogicalWidth(), LogicalHeight());

    HRESULT hr = d2d_ctx_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        ReleaseGpuSurface();
        InitDeviceResources();
        CreateSwapChainAndTarget();
        return;
    }

    hr = swap_chain_->Present(1, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        ReleaseGpuSurface();
        InitDeviceResources();
        CreateSwapChainAndTarget();
        return;
    }
    dcomp_device_->Commit();
}

int DCompWindow::RunMessageLoop() {
    LARGE_INTEGER freq{}, last{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);

    MSG msg{};
    for (;;) {
        if (!animating_) {
            // 0.0% CPU sleep until Windows delivers input, timer, or WM_APP_STATE_DIRTY.
            BOOL ret = GetMessageW(&msg, nullptr, 0, 0);
            if (ret <= 0) {
                return static_cast<int>(msg.wParam);
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            QueryPerformanceCounter(&last);
        } else {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    return static_cast<int>(msg.wParam);
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }

            LARGE_INTEGER now{};
            QueryPerformanceCounter(&now);
            const float dt = static_cast<float>(now.QuadPart - last.QuadPart) / static_cast<float>(freq.QuadPart);
            last = now;

            animating_ = OnTick(dt);
            RenderFrame();
        }
    }
}

LRESULT CALLBACK DCompWindow::WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    DCompWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<DCompWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<DCompWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) {
        return self->HandleMessage(msg, wp, lp);
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT DCompWindow::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE:
            ResizeSurface(LOWORD(lp), HIWORD(lp));
            RequestFrame();
            return 0;

        case WM_DPICHANGED: {
            dpi_ = HIWORD(wp);
            const auto* suggested = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(
                hwnd_, nullptr,
                suggested->left, suggested->top,
                suggested->right - suggested->left,
                suggested->bottom - suggested->top,
                SWP_NOZORDER | SWP_NOACTIVATE);
            ResizeSurface(suggested->right - suggested->left, suggested->bottom - suggested->top);
            RequestFrame();
            return 0;
        }

        case WM_MOUSEMOVE: {
            if (!tracking_mouse_) {
                TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd_, 0 };
                TrackMouseEvent(&tme);
                tracking_mouse_ = true;
            }
            const float scale = DpiScale();
            OnPointerMove(
                static_cast<float>(GET_X_LPARAM(lp)) / scale,
                static_cast<float>(GET_Y_LPARAM(lp)) / scale);
            return 0;
        }

        case WM_MOUSELEAVE:
            tracking_mouse_ = false;
            OnPointerLeave();
            return 0;

        case WM_LBUTTONDOWN: {
            SetCapture(hwnd_);
            const float scale = DpiScale();
            OnPointerDown(
                static_cast<float>(GET_X_LPARAM(lp)) / scale,
                static_cast<float>(GET_Y_LPARAM(lp)) / scale);
            return 0;
        }

        case WM_LBUTTONUP: {
            if (GetCapture() == hwnd_) {
                ReleaseCapture();
            }
            const float scale = DpiScale();
            OnPointerUp(
                static_cast<float>(GET_X_LPARAM(lp)) / scale,
                static_cast<float>(GET_Y_LPARAM(lp)) / scale);
            return 0;
        }

        case WM_KEYDOWN:
            OnKeyDown(static_cast<UINT>(wp));
            return 0;

        case WM_TIMER:
            OnTimer(static_cast<UINT_PTR>(wp));
            return 0;

        case loom::core::kWmStateDirty:
            OnSystemStateDirty();
            return 0;

        case WM_CLOSE:
            DestroyWindow(hwnd_);
            return 0;

        case WM_DESTROY:
            hwnd_ = nullptr;
            PostQuitMessage(0);
            return 0;

        default:
            return DefWindowProcW(hwnd_, msg, wp, lp);
    }
}

} // namespace loom::m3e
