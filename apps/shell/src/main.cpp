#include "dock.h"
#include "ii_bar.h"

#include "loom/core/crash.h"
#include "loom/core/log.h"
#include "loom/m3e/render/gpu.h"
#include "loom/m3e/text/type_engine.h"
#include "loom/sys/wallpaper.h"

#include <windows.h>
#include <objbase.h>

#include <filesystem>
#include <string>

namespace {

std::wstring ExeDirectory() {
    wchar_t path[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    return std::filesystem::path(path).parent_path().wstring();
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // One shell per session.
    HANDLE single = CreateMutexW(nullptr, TRUE, L"Local\\LoomDesktop.Shell");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        return 0;
    }

    loom::core::InitLogger(L"loom-shell");
    loom::core::InstallCrashHandler(L"loom-shell");
    loom::core::LogInfo(L"loom-shell starting (ii bar)");

    if (!loom::m3e::GpuContext::Get().EnsureCreated()) {
        loom::core::LogError(L"No GPU device; exiting");
        return 1;
    }
    loom::m3e::TypeEngine::Get().LoadFontsFrom(ExeDirectory() + L"\\assets\\fonts");

    const uint32_t seed = loom::sys::ExtractWallpaperSeedArgb(loom::sys::GetCurrentWallpaperPath(), 0xFF6750A4);

    loom::shell::Services services;
    services.thread.Start();

    int code = 1;
    {
        loom::shell::IiBar bar(services, seed);
        if (bar.Init()) {
            // The dock follows the bar's theme, focus and full-screen state.
            loom::sys::WindowTracker tracker;
            loom::shell::Dock dock(tracker, services.thread);
            if (dock.Init(bar.CurrentColors())) {
                bar.on_theme = [&dock](const loom::m3e::ii::Colors& c) { dock.SetColors(c); };
                bar.on_fullscreen = [&dock](bool hidden) { dock.SetFullscreenHidden(hidden); };
                bar.on_foreground = [&dock](const loom::sys::ActiveWindowInfo& info) { dock.SetForeground(info); };
                dock.SetForeground(bar.ActiveWindow());
            } else {
                loom::core::LogError(L"Dock creation failed; continuing with the bar only");
            }
            code = loom::m3e::DCompWindow::RunMessageLoop();
            // Service tasks point into the tracker: stop them before it goes out of scope.
            bar.on_theme = nullptr;
            bar.on_fullscreen = nullptr;
            bar.on_foreground = nullptr;
            services.thread.Stop();
        } else {
            loom::core::LogError(L"Failed to create the bar");
        }
    }

    services.thread.Stop();
    loom::core::LogInfo(L"loom-shell exiting");
    if (single) CloseHandle(single);
    CoUninitialize();
    return code;
}
