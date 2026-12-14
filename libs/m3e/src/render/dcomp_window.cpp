#include "loom/m3e/render/dcomp_window.h"
#include "loom/core/activity.h"
#include "loom/core/event_bus.h"
#include "loom/core/log.h"

#include <dwmapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace loom::m3e {

namespace {
float g_ui_scale = 1.0f;
int g_surface_transparency = 0;
} // namespace

void SetUiScale(float scale) noexcept { g_ui_scale = std::clamp(scale, 0.5f, 2.5f); }
float UiScale() noexcept { return g_ui_scale; }
UINT LoomDpi(UINT windows_dpi) noexcept {
    return static_cast<UINT>(std::lround(static_cast<float>(windows_dpi ? windows_dpi : 96) * g_ui_scale));
}
UINT LoomDpiForMonitor(HMONITOR monitor) noexcept {
    UINT dpi = 96, dpi_y = 96;
    if (FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &dpi_y))) dpi = 96;
    return LoomDpi(dpi);
}
int SurfaceTransparency() noexcept { return g_surface_transparency; }
float SurfaceOpacity() noexcept { return std::clamp(1.0f - static_cast<float>(g_surface_transparency) / 100.0f, 0.20f, 1.0f); }

namespace {

constexpr UINT kWmUiTask = WM_APP + 2;

// Keep ownership of outstanding callbacks when Windows discards the queued messages
// of a destroyed window. Never run or destroy a callback while holding the registry lock.
using TaskQueue = std::deque<std::function<void()>>;
std::mutex g_tasks_mutex;
std::unordered_map<HWND, TaskQueue> g_tasks;

void DropUiTasks(HWND hwnd) {
    TaskQueue pending;
    std::lock_guard lock(g_tasks_mutex);
    if (auto it = g_tasks.find(hwnd); it != g_tasks.end()) {
        pending.swap(it->second);
        g_tasks.erase(it);
    }
}

constexpr wchar_t kWindowClassName[] = L"LoomDesktop.DCompWindow";

// Every live DCompWindow. All of them live on the UI thread, which owns the message loop.
std::vector<DCompWindow*>& Windows() {
    static std::vector<DCompWindow*> windows;
    return windows;
}

bool RegisterWindowClassOnce() {
    static bool registered = false;
    if (registered) return true;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;  // replaced per instance below via WndProcStatic
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hIcon = static_cast<HICON>(LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON,
                                             GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    wc.hIconSm = static_cast<HICON>(LoadImageW(wc.hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWindowClassName;
    registered = RegisterClassExW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    return registered;
}

} // namespace

void SetSurfaceTransparency(int percent) noexcept {
    const int clamped = std::clamp(percent, 0, 80);
    if (clamped == g_surface_transparency) return;
    g_surface_transparency = clamped;
    for (DCompWindow* w : Windows()) {
        if (w && w->IsVisible()) w->RequestFrame();
    }
}

DCompWindow::~DCompWindow() {
    auto& all = Windows();
    all.erase(std::remove(all.begin(), all.end(), this), all.end());
    DropSurface();
    if (hwnd_) {
        DropUiTasks(hwnd_);
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

bool DCompWindow::Create(const wchar_t* title, int x, int y, int width, int height, UINT dpi, const WindowOptions& options) {
    dpi_ = dpi ? dpi : 96;
    width_px_ = std::max(1, width);
    height_px_ = std::max(1, height);

    if (!RegisterWindowClassOnce()) {
        loom::core::LogError(L"RegisterClassExW failed");
        return false;
    }

    DWORD ex_style = WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW;
    if (options.topmost) ex_style |= WS_EX_TOPMOST;
    if (options.no_activate) ex_style |= WS_EX_NOACTIVATE;
    if (options.click_through) ex_style |= WS_EX_TRANSPARENT | WS_EX_LAYERED;

    hwnd_ = CreateWindowExW(
        ex_style, kWindowClassName, title ? title : L"LoomDesktop", WS_POPUP,
        x, y, width_px_, height_px_,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd_) {
        loom::core::LogError(L"CreateWindowExW failed");
        return false;
    }
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    SetWindowLongPtrW(hwnd_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&DCompWindow::WndProcStatic));

    if (options.click_through) {
        // A layered window shows nothing until its attributes are set; DirectComposition
        // content is then composed normally while input falls through.
        SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);
    }

    Windows().push_back(this);

    if (!BuildSurface()) {
        return false;
    }
    {
        std::lock_guard lock(g_tasks_mutex);
        g_tasks.try_emplace(hwnd_);
    }
    OnCreated();
    return true;
}

bool DCompWindow::BuildSurface() {
    if (!hwnd_) return false;
    auto& gpu = GpuContext::Get();
    if (!gpu.EnsureCreated()) return false;

    if (gpu_generation_ != gpu.Generation()) {
        DropSurface();
    }

    if (!d2d_ctx_) {
        if (FAILED(gpu.D2DDevice()->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2d_ctx_))) {
            return false;
        }
        // Transparent surfaces cannot use ClearType: it needs an opaque background.
        d2d_ctx_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    }

    if (!dcomp_target_) {
        if (FAILED(gpu.DComp()->CreateTargetForHwnd(hwnd_, TRUE, &dcomp_target_)) ||
            FAILED(gpu.DComp()->CreateVisual(&dcomp_visual_)) ||
            FAILED(dcomp_target_->SetRoot(dcomp_visual_.Get()))) {
            loom::core::LogError(L"DirectComposition target creation failed");
            return false;
        }
    }

    if (!swap_chain_) {
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = static_cast<UINT>(width_px_);
        desc.Height = static_cast<UINT>(height_px_);
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        if (FAILED(gpu.DxgiFactory()->CreateSwapChainForComposition(gpu.D3D(), &desc, nullptr, &swap_chain_))) {
            loom::core::LogError(L"CreateSwapChainForComposition failed");
            return false;
        }
        if (FAILED(dcomp_visual_->SetContent(swap_chain_.Get()))) return false;
    }

    if (!target_bitmap_) {
        Microsoft::WRL::ComPtr<IDXGISurface> surface;
        if (FAILED(swap_chain_->GetBuffer(0, IID_PPV_ARGS(&surface)))) return false;
        const float dpi_f = static_cast<float>(dpi_);
        const D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            dpi_f, dpi_f);
        if (FAILED(d2d_ctx_->CreateBitmapFromDxgiSurface(surface.Get(), &props, &target_bitmap_))) return false;
        d2d_ctx_->SetDpi(dpi_f, dpi_f);
        d2d_ctx_->SetTarget(target_bitmap_.Get());
    }

    gpu_generation_ = gpu.Generation();
    gpu.DComp()->Commit();
    return true;
}

void DCompWindow::DropSurface() {
    if (d2d_ctx_) d2d_ctx_->SetTarget(nullptr);
    target_bitmap_.Reset();
    if (dcomp_visual_) dcomp_visual_->SetContent(nullptr);
    swap_chain_.Reset();
    dcomp_visual_.Reset();
    // An HWND takes a single live IDCompositionTarget: release it before any rebuild.
    dcomp_target_.Reset();
    d2d_ctx_.Reset();
}

void DCompWindow::ReleaseGpuSurface() {
    if (d2d_ctx_) d2d_ctx_->SetTarget(nullptr);
    target_bitmap_.Reset();
    if (dcomp_visual_) dcomp_visual_->SetContent(nullptr);
    swap_chain_.Reset();
    if (auto* dcomp = GpuContext::Get().DComp()) dcomp->Commit();
}

void DCompWindow::HandleDeviceLoss() {
    loom::core::LogWarn(L"GPU device lost; rebuilding every surface");
    for (auto* w : Windows()) w->DropSurface();
    GpuContext::Get().Recreate();
    for (auto* w : Windows()) w->RequestFrame();
}

void DCompWindow::ResizeSurface(int width_px, int height_px) {
    width_px = std::max(1, width_px);
    height_px = std::max(1, height_px);
    if (width_px == width_px_ && height_px == height_px_ && swap_chain_) return;
    width_px_ = width_px;
    height_px_ = height_px;
    if (!swap_chain_) return;  // built lazily at the next frame

    d2d_ctx_->SetTarget(nullptr);
    target_bitmap_.Reset();
    const HRESULT hr = swap_chain_->ResizeBuffers(
        2, static_cast<UINT>(width_px_), static_cast<UINT>(height_px_), DXGI_FORMAT_B8G8R8A8_UNORM, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        HandleDeviceLoss();
        return;
    }
    if (FAILED(hr)) {
        swap_chain_.Reset();
    }
}

void DCompWindow::SetBounds(int x, int y, int width, int height) {
    if (!hwnd_) return;
    SetWindowPos(hwnd_, nullptr, x, y, std::max(1, width), std::max(1, height), SWP_NOZORDER | SWP_NOACTIVATE);
    ResizeSurface(width, height);
    RequestFrame();
}

void DCompWindow::SetDpi(UINT dpi) {
    if (!dpi || dpi == dpi_) return;
    dpi_ = dpi;
    if (d2d_ctx_) d2d_ctx_->SetTarget(nullptr);
    target_bitmap_.Reset();  // rebuilt with the new DPI at the next frame
    RequestFrame();
}

void DCompWindow::Show() {
    if (!hwnd_) return;
    visible_ = true;
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    RequestFrame();
}

namespace {

bool IsRestorableFocusTarget(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd) || IsIconic(hwnd)) return false;
    BOOL cloaked = FALSE;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid) return false;
    if (pid == GetCurrentProcessId()) {
        // The settings window remains usable under transient panels. Other
        // Loom overlays dismiss on focus loss and must not be reactivated.
        return hwnd == FindWindowW(L"LoomDesktop.DCompWindow", L"LoomDesktop Settings");
    }
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (proc) {
        wchar_t path[MAX_PATH * 2]{};
        DWORD len = static_cast<DWORD>(std::size(path));
        const bool ok = QueryFullProcessImageNameW(proc, 0, path, &len) != FALSE;
        CloseHandle(proc);
        if (ok) {
            std::wstring exe = path;
            const size_t slash = exe.find_last_of(L'\\');
            if (slash != std::wstring::npos) exe = exe.substr(slash + 1);
            for (wchar_t& ch : exe) ch = static_cast<wchar_t>(towlower(ch));
            // Never return focus to Windows' own Start / Search / Shell overlays (which stay
            // visible in the Z-order and would pop Windows Start back onto screen when Loom hides).
            if (exe == L"startmenuexperiencehost.exe" || exe == L"searchhost.exe" ||
                exe == L"searchapp.exe" || exe == L"shellexperiencehost.exe") {
                return false;
            }
        }
    }
    return true;
}

} // namespace

void DCompWindow::ShowActivated() {
    if (!hwnd_) return;
    visible_ = true;
    const HWND previous = GetForegroundWindow();
    // Reopening during the hide animation must keep the original return target.
    if (previous != hwnd_) focus_return_ = IsRestorableFocusTarget(previous) ? previous : nullptr;
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);
    RequestFrame();
}

bool DCompWindow::PostUiTask(HWND hwnd, std::function<void()> task) {
    std::lock_guard lock(g_tasks_mutex);
    const auto it = g_tasks.find(hwnd);
    if (it == g_tasks.end() || !PostMessageW(hwnd, kWmUiTask, 0, 0)) return false;
    it->second.push_back(std::move(task));
    return true;
}

void DCompWindow::Hide() {
    visible_ = false;
    animating_ = false;
    if (!hwnd_) return;
    const HWND back = focus_return_;
    focus_return_ = nullptr;
    if (GetForegroundWindow() == hwnd_ && !loom::core::LaunchedRecently()) {
        if (IsRestorableFocusTarget(back)) {
            SetForegroundWindow(back);  // while still in front, so Windows allows it
        } else if (HWND desktop = GetShellWindow()) {
            // Prevent Windows' Z-order fallback from activating a background SearchHost / Start window.
            SetForegroundWindow(desktop);
        }
    }
    ShowWindow(hwnd_, SW_HIDE);
}

void DCompWindow::Close() {
    if (hwnd_) PostMessageW(hwnd_, WM_CLOSE, 0, 0);
}

void DCompWindow::RequestFrame() {
    animating_ = true;
}

bool DCompWindow::TickAndRender(float dt) {
    const bool more = OnTick(dt);
    RenderFrame();
    return more;
}

void DCompWindow::RenderFrame() {
    if (!visible_ || !hwnd_) return;
    if (gpu_generation_ != GpuContext::Get().Generation() || !swap_chain_ || !target_bitmap_) {
        if (!BuildSurface()) return;
    }

    d2d_ctx_->BeginDraw();
    d2d_ctx_->SetTransform(D2D1::Matrix3x2F::Identity());
    d2d_ctx_->Clear(D2D1::ColorF(0, 0, 0, 0));
    OnRender(d2d_ctx_.Get(), LogicalWidth(), LogicalHeight());
    HRESULT hr = d2d_ctx_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        HandleDeviceLoss();
        return;
    }

    // Interval 0: the compositor paces frames; the loop waits once per frame with DwmFlush.
    hr = swap_chain_->Present(0, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        HandleDeviceLoss();
    }
}

int DCompWindow::RunMessageLoop() {
    LARGE_INTEGER freq{}, last{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);

    MSG msg{};
    for (;;) {
        const auto& all = Windows();
        const bool any_animating = std::any_of(all.begin(), all.end(), [](const DCompWindow* w) { return w->animating_; });

        if (!any_animating) {
            // 0% CPU: sleep until input, a timer, or a service posts kWmStateDirty.
            const BOOL ret = GetMessageW(&msg, nullptr, 0, 0);
            if (ret <= 0) return static_cast<int>(msg.wParam);
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            QueryPerformanceCounter(&last);
            continue;
        }

        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) return static_cast<int>(msg.wParam);
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        const float dt = static_cast<float>(now.QuadPart - last.QuadPart) / static_cast<float>(freq.QuadPart);
        last = now;

        // Copy: a handler may create or destroy windows while we iterate.
        const std::vector<DCompWindow*> snapshot = Windows();
        for (auto* w : snapshot) {
            if (w->animating_) w->animating_ = w->TickAndRender(dt);
        }
        if (auto* dcomp = GpuContext::Get().DComp()) dcomp->Commit();
        DwmFlush();
    }
}

LRESULT CALLBACK DCompWindow::WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* self = reinterpret_cast<DCompWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleMessage(msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void DCompWindow::PointerEvent(UINT msg, WPARAM wp, LPARAM lp) {
    const float scale = DpiScale();
    const float x = static_cast<float>(GET_X_LPARAM(lp)) / scale;
    const float y = static_cast<float>(GET_Y_LPARAM(lp)) / scale;

    PointerButton button = PointerButton::Left;
    bool down = false;
    switch (msg) {
        case WM_LBUTTONDOWN: down = true; [[fallthrough]];
        case WM_LBUTTONUP: button = PointerButton::Left; break;
        case WM_RBUTTONDOWN: down = true; [[fallthrough]];
        case WM_RBUTTONUP: button = PointerButton::Right; break;
        case WM_MBUTTONDOWN: down = true; [[fallthrough]];
        case WM_MBUTTONUP: button = PointerButton::Middle; break;
        case WM_XBUTTONDOWN: down = true; [[fallthrough]];
        case WM_XBUTTONUP:
            button = GET_XBUTTON_WPARAM(wp) == XBUTTON1 ? PointerButton::Back : PointerButton::Forward;
            break;
        default: return;
    }

    if (down) {
        SetCapture(hwnd_);
        OnPointerDown(button, x, y);
    } else {
        const WPARAM held = wp & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2);
        if (!held && GetCapture() == hwnd_) ReleaseCapture();
        OnPointerUp(button, x, y);
    }
}

LRESULT DCompWindow::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    LRESULT custom = 0;
    if (OnMessage(msg, wp, lp, custom)) return custom;

    switch (msg) {
        case WM_MOUSEACTIVATE:
            return (GetWindowLongPtrW(hwnd_, GWL_EXSTYLE) & WS_EX_NOACTIVATE) ? MA_NOACTIVATE : MA_ACTIVATE;

        case WM_SIZE:
            ResizeSurface(LOWORD(lp), HIWORD(lp));
            RequestFrame();
            return 0;

        case WM_DPICHANGED: {
            SetDpi(HIWORD(wp));
            const auto* r = reinterpret_cast<const RECT*>(lp);
            SetBounds(r->left, r->top, r->right - r->left, r->bottom - r->top);
            return 0;
        }

        case WM_MOUSEMOVE: {
            if (!tracking_mouse_) {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
                TrackMouseEvent(&tme);
                tracking_mouse_ = true;
            }
            const float scale = DpiScale();
            OnPointerMove(static_cast<float>(GET_X_LPARAM(lp)) / scale, static_cast<float>(GET_Y_LPARAM(lp)) / scale);
            return 0;
        }

        case WM_MOUSELEAVE:
            tracking_mouse_ = false;
            OnPointerLeave();
            return 0;

        case WM_LBUTTONDOWN: case WM_LBUTTONUP:
        case WM_RBUTTONDOWN: case WM_RBUTTONUP:
        case WM_MBUTTONDOWN: case WM_MBUTTONUP:
            PointerEvent(msg, wp, lp);
            return 0;
        case WM_XBUTTONDOWN: case WM_XBUTTONUP:
            PointerEvent(msg, wp, lp);
            return TRUE;

        case WM_MOUSEWHEEL: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd_, &pt);
            const float scale = DpiScale();
            OnWheel(static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA,
                    static_cast<float>(pt.x) / scale, static_cast<float>(pt.y) / scale);
            return 0;
        }

        case WM_KEYDOWN:
            OnKeyDown(static_cast<UINT>(wp));
            return 0;

        case WM_CHAR:
            OnChar(static_cast<wchar_t>(wp));
            return 0;

        case WM_TIMER:
            OnTimer(static_cast<UINT_PTR>(wp));
            return 0;

        case loom::core::kWmStateDirty:
            OnSystemStateDirty();
            return 0;

        case kWmUiTask: {
            std::function<void()> task;
            {
                std::lock_guard lock(g_tasks_mutex);
                auto it = g_tasks.find(hwnd_);
                if (it == g_tasks.end() || it->second.empty()) return 0;
                task.swap(it->second.front());
                it->second.pop_front();
            }
            if (task) task();
            return 0;
        }

        case WM_CLOSE:
            DestroyWindow(hwnd_);
            return 0;

        case WM_DESTROY:
            DropSurface();
            visible_ = false;
            animating_ = false;
            return 0;

        case WM_NCDESTROY:
            DropUiTasks(hwnd_);
            SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
            hwnd_ = nullptr;
            return 0;

        default:
            return DefWindowProcW(hwnd_, msg, wp, lp);
    }
}

} // namespace loom::m3e
