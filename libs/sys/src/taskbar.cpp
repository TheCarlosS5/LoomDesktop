#include "loom/sys/taskbar.h"
#include "loom/sys/tray_host.h"
#include "loom/sys/window_utils.h"
#include "loom/core/log.h"

#include <shellapi.h>
#include <shlobj_core.h>
#include <shobjidl_core.h>
#include <propkey.h>
#include <propvarutil.h>
#include <wrl/client.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <string>

namespace loom::sys {

using Microsoft::WRL::ComPtr;

namespace {

TaskbarHider* g_active = nullptr;  // one hider per process (UI thread)
constexpr UINT_PTR kWatchTimer = 1;
constexpr UINT kCheckMessage = WM_APP + 41;
constexpr int kWatchTicks = 60;  // 2 s ticks for the first 2 minutes (login settles); then WM_SETTINGCHANGE alone

std::wstring LocalDataDir() {
    PWSTR base = nullptr;
    std::wstring path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base))) {
        path = std::wstring(base) + L"\\LoomDesktop";
        CoTaskMemFree(base);
        CreateDirectoryW(path.c_str(), nullptr);
    }
    return path;
}

std::wstring RestoreFile() {
    return LocalDataDir() + L"\\taskbar-restore";
}

/// -1 when no restore is pending, else the auto-hide setting to put back (0/1).
int ReadPendingAutoHide() {
    std::ifstream in{std::filesystem::path(RestoreFile())};
    int value = -1;
    if (in) in >> value;
    return (value == 0 || value == 1) ? value : -1;
}

bool IsTaskbarClass(HWND hwnd) {
    const std::wstring cls = ClassNameOf(hwnd);
    return cls == L"Shell_TrayWnd" || cls == L"Shell_SecondaryTrayWnd";
}

bool IsOwnWindow(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    return pid == GetCurrentProcessId();
}

/// Explorer's taskbars (Loom's tray host shares the class name; it is skipped).
std::vector<HWND> TaskbarWindows() {
    std::vector<HWND> out;
    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        if (IsTaskbarClass(hwnd) && !IsOwnWindow(hwnd)) reinterpret_cast<std::vector<HWND>*>(lp)->push_back(hwnd);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&out));
    return out;
}

bool GetAutoHide() {
    TrayHost::ScopedYield yield;
    APPBARDATA abd{sizeof(abd)};
    return (SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) != 0;
}

void SetAutoHide(bool on) {
    TrayHost::ScopedYield yield;
    APPBARDATA abd{sizeof(abd)};
    abd.hWnd = FindExplorerTrayWindow();
    const UINT state = static_cast<UINT>(SHAppBarMessage(ABM_GETSTATE, &abd));
    abd.lParam = on ? (state | ABS_AUTOHIDE) : (state & ~static_cast<UINT>(ABS_AUTOHIDE));
    SHAppBarMessage(ABM_SETSTATE, &abd);
}

/// Only the primary taskbar is hidden: Loom's bar and dock live on the primary monitor, so a
/// secondary monitor keeps its own taskbar (auto-hidden: it slides up at the bottom edge).
bool IsPrimaryTaskbar(HWND hwnd) {
    return ClassNameOf(hwnd) == L"Shell_TrayWnd";
}

void ShowTaskbars() {
    for (HWND hwnd : TaskbarWindows()) ShowWindow(hwnd, SW_SHOWNA);
}

std::wstring Lower(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return s;
}

} // namespace

HWND FindExplorerTrayWindow() {
    HWND found = nullptr;
    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        if (ClassNameOf(hwnd) == L"Shell_TrayWnd" && !IsOwnWindow(hwnd)) {
            *reinterpret_cast<HWND*>(lp) = hwnd;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}

// ---------------------------------------------------------------------------- hider

TaskbarHider::~TaskbarHider() {
    Restore();
}

void TaskbarHider::RestorePending() {
    const int original = ReadPendingAutoHide();
    if (original < 0) return;
    SetAutoHide(original == 1);
    ShowTaskbars();
    DeleteFileW(RestoreFile().c_str());
}

bool TaskbarHider::Hide() {
    if (hiding_) return true;
    static const UINT taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    (void)taskbar_created;
    WNDCLASSW wc{};
    wc.lpfnWndProc = HelperProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"LoomDesktop.TaskbarHider";
    RegisterClassW(&wc);
    // Top-level (not message-only) so HWND_BROADCAST ("TaskbarCreated", WM_SETTINGCHANGE)
    // reaches it; never shown.
    helper_ = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                              wc.hInstance, nullptr);
    g_active = this;
    hiding_ = true;
    started_ = false;
    watch_ticks_ = 0;
    if (helper_) SetTimer(helper_, kWatchTimer, 2000, nullptr);
    if (!TryStart()) {
        // At login Loom can be faster than Explorer: start as soon as its taskbar exists.
        if (!hiding_) return false;
        loom::core::LogInfo(L"Windows taskbar not there yet; hiding it as soon as Explorer starts");
    }
    return true;
}

bool TaskbarHider::TryStart() {
    if (started_) return true;
    if (!FindExplorerTrayWindow()) return false;  // Explorer is not (yet) the shell

    // A pending file means the last run did not restore: its value is the user's real setting.
    if (ReadPendingAutoHide() < 0) {
        std::ofstream out{std::filesystem::path(RestoreFile()), std::ios::trunc};
        out << (GetAutoHide() ? 1 : 0);
        if (!out) {
            loom::core::LogWarn(L"Cannot save the taskbar state; keeping the taskbar visible");
            Restore();
            return false;
        }
    }
    started_ = true;
    Apply();
    loom::core::LogInfo(L"Windows taskbar hidden (restored on exit)");
    return true;
}

void TaskbarHider::Check() {
    if (!hiding_) return;
    if (!started_) {
        TryStart();
        return;
    }
    if (!FindExplorerTrayWindow()) return;  // Explorer restarting: "TaskbarCreated" follows
    if (!GetAutoHide()) {
        // Explorer (re-applying its saved state at login) or the user turned auto-hide off:
        // without it the hidden taskbar still reserves its strip and everything floats above
        // it. That value is now the one to give back on exit.
        std::ofstream out{std::filesystem::path(RestoreFile()), std::ios::trunc};
        out << 0;
        loom::core::LogInfo(L"Taskbar auto-hide was switched off while Loom runs; applying it again");
        Apply();
        return;
    }
    for (HWND hwnd : TaskbarWindows()) {
        if (IsPrimaryTaskbar(hwnd) && IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_HIDE);
    }
}

void TaskbarHider::Apply() {
    SetAutoHide(true);  // frees the work area the taskbar reserves
    for (HWND hwnd : TaskbarWindows()) {
        if (IsPrimaryTaskbar(hwnd)) ShowWindow(hwnd, SW_HIDE);
        else ShowWindow(hwnd, SW_SHOWNA);  // older Loom versions hid these too
    }
    Hook();
}

void TaskbarHider::Hook() {
    Unhook();
    DWORD pid = 0;
    GetWindowThreadProcessId(FindExplorerTrayWindow(), &pid);
    if (!pid) return;
    // Explorer re-shows its taskbar now and then (Start, display changes): hide it again.
    show_hook_ = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, OnShow, pid, 0,
                                 WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
}

void TaskbarHider::Unhook() {
    if (show_hook_) UnhookWinEvent(show_hook_);
    show_hook_ = nullptr;
}

void CALLBACK TaskbarHider::OnShow(HWINEVENTHOOK, DWORD, HWND hwnd, LONG id_object, LONG, DWORD, DWORD) {
    if (!g_active || !g_active->hiding_ || id_object != OBJID_WINDOW || !hwnd) return;
    if (IsPrimaryTaskbar(hwnd) && !IsOwnWindow(hwnd)) ShowWindow(hwnd, SW_HIDE);
}

LRESULT CALLBACK TaskbarHider::HelperProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    static const UINT taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    if (msg == taskbar_created && g_active && g_active->hiding_) {
        // Explorer (re)started: new windows, new process.
        if (g_active->started_) g_active->Apply();
        else g_active->TryStart();
        return 0;
    }
    if (msg == WM_SETTINGCHANGE && (wp == SPI_SETWORKAREA || wp == 0) && g_active && g_active->hiding_) {
        // The work area changed (auto-hide toggled?). Check after this broadcast returns: it
        // may be Explorer's own, and asking Explorer from inside it would wait on it.
        PostMessageW(hwnd, kCheckMessage, 0, 0);
        return 0;
    }
    if (msg == kCheckMessage && g_active) {
        g_active->Check();
        return 0;
    }
    if (msg == WM_TIMER && wp == kWatchTimer && g_active) {
        // Only while login settles; afterwards the work-area broadcast is enough (0% idle).
        if (++g_active->watch_ticks_ >= kWatchTicks) KillTimer(hwnd, kWatchTimer);
        g_active->Check();
        return 0;
    }
    if (msg == WM_ENDSESSION && wp && g_active) g_active->Restore();
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void TaskbarHider::Restore() {
    if (!hiding_) return;
    hiding_ = false;
    started_ = false;
    Unhook();
    RestorePending();
    if (helper_) KillTimer(helper_, kWatchTimer);
    if (helper_) DestroyWindow(helper_);
    helper_ = nullptr;
    if (g_active == this) g_active = nullptr;
    loom::core::LogInfo(L"Windows taskbar restored");
}

// ---------------------------------------------------------------------------- pins

std::vector<PinnedApp> ReadTaskbarPins() {
    std::vector<PinnedApp> pins;
    PWSTR roaming = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming))) return pins;
    const std::filesystem::path dir =
        std::filesystem::path(roaming) / L"Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar";
    CoTaskMemFree(roaming);

    // Pin order: the Favorites blob names each shortcut file (undocumented layout, so it
    // is only searched for those names; anything not found keeps directory order).
    std::vector<BYTE> favorites;
    DWORD size = 0;
    constexpr wchar_t kTaskband[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Taskband";
    if (RegGetValueW(HKEY_CURRENT_USER, kTaskband, L"Favorites", RRF_RT_REG_BINARY, nullptr, nullptr, &size) ==
            ERROR_SUCCESS && size) {
        favorites.resize(size);
        if (RegGetValueW(HKEY_CURRENT_USER, kTaskband, L"Favorites", RRF_RT_REG_BINARY, nullptr, favorites.data(),
                         &size) != ERROR_SUCCESS) {
            favorites.clear();
        }
    }
    auto order_of = [&](const std::wstring& file_name) -> size_t {
        const auto* needle = reinterpret_cast<const BYTE*>(file_name.data());
        const size_t bytes = file_name.size() * sizeof(wchar_t);
        const auto it = std::search(favorites.begin(), favorites.end(), needle, needle + bytes);
        return it == favorites.end() ? SIZE_MAX : static_cast<size_t>(it - favorites.begin());
    };

    struct Found { size_t order; PinnedApp app; };
    std::vector<Found> found;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (Lower(entry.path().extension().wstring()) != L".lnk") continue;
        ComPtr<IShellLinkW> link;
        ComPtr<IPersistFile> file;
        if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) ||
            FAILED(link.As(&file)) || FAILED(file->Load(entry.path().c_str(), STGM_READ))) {
            continue;
        }
        PinnedApp app;
        app.launch = entry.path().wstring();  // launching the shortcut keeps its args and AUMID
        app.name = entry.path().stem().wstring();
        wchar_t target[MAX_PATH]{};
        if (SUCCEEDED(link->GetPath(target, MAX_PATH, nullptr, SLGP_RAWPATH)) && target[0]) {
            wchar_t expanded[MAX_PATH]{};
            ExpandEnvironmentStringsW(target, expanded, MAX_PATH);
            app.exe = expanded;
        }
        ComPtr<IPropertyStore> props;
        if (SUCCEEDED(link.As(&props))) {
            PROPVARIANT pv;
            PropVariantInit(&pv);
            if (SUCCEEDED(props->GetValue(PKEY_AppUserModel_ID, &pv)) && pv.vt == VT_LPWSTR && pv.pwszVal) {
                app.id = pv.pwszVal;
            }
            PropVariantClear(&pv);
        }
        if (app.id == L"Microsoft.Windows.Explorer" || Lower(app.exe).ends_with(L"\\explorer.exe")) {
            app.id = L"Microsoft.Windows.Explorer";
            wchar_t windir[MAX_PATH]{};
            GetWindowsDirectoryW(windir, MAX_PATH);
            app.exe = std::wstring(windir) + L"\\explorer.exe";
        }
        if (app.id.empty()) app.id = Lower(app.exe);
        if (app.id.empty()) continue;
        found.push_back({order_of(entry.path().filename().wstring()), std::move(app)});
    }
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.order < b.order; });
    for (auto& f : found) pins.push_back(std::move(f.app));
    return pins;
}

} // namespace loom::sys
