#include "loom/sys/window_utils.h"
#include "loom/sys/secrets.h"

#include <appmodel.h>
#include <dwmapi.h>
#include <propkey.h>
#include <propvarutil.h>
#include <shellapi.h>
#include <shobjidl_core.h>
#include <wrl/client.h>

#include <algorithm>
#include <cwctype>
#include <iterator>
#include <vector>

namespace loom::sys {

std::wstring ClassNameOf(HWND hwnd) {
    wchar_t buf[128]{};
    GetClassNameW(hwnd, buf, 128);
    return buf;
}

std::wstring TitleOf(HWND hwnd) {
    const int len = GetWindowTextLengthW(hwnd);
    if (len <= 0) return {};
    std::wstring text(static_cast<size_t>(len) + 1, L'\0');
    const int got = GetWindowTextW(hwnd, text.data(), len + 1);
    text.resize(static_cast<size_t>(std::max(0, got)));
    return text;
}

bool IsAppWindow(HWND hwnd, bool include_owned_apps) {
    if (!IsWindowVisible(hwnd)) return false;
    if (GetWindow(hwnd, GW_OWNER) && !(include_owned_apps && (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_APPWINDOW))) return false;
    // Child windows have no owner either: Chromium's per-tab "Chrome Legacy Window"
    // (Chrome_RenderWidgetHostHWND) is one, shown each time a tab opens.
    if ((GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CHILD) || GetAncestor(hwnd, GA_ROOT) != hwnd) return false;
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((ex & WS_EX_TOOLWINDOW) && !(ex & WS_EX_APPWINDOW)) return false;
    if ((ex & WS_EX_NOACTIVATE) && !(ex & WS_EX_APPWINDOW)) return false;
    if (GetWindowTextLengthW(hwnd) == 0) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId()) return false;
    DWORD cloaked = 0;
    DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked != 0 && cloaked != DWM_CLOAKED_SHELL) return false;
    const std::wstring cls = ClassNameOf(hwnd);
    // Top-level CoreWindows are shell experiences (input, search, Start): real UWP apps
    // live inside an ApplicationFrameWindow instead.
    return cls != L"Progman" && cls != L"WorkerW" && cls != L"Shell_TrayWnd" && cls != L"Shell_SecondaryTrayWnd" &&
           cls != L"Windows.UI.Core.CoreWindow";
}

DWORD RealPidOf(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (ClassNameOf(hwnd) != L"ApplicationFrameWindow") return pid;
    struct Search { DWORD host; DWORD found; } search{pid, 0};
    EnumChildWindows(hwnd, [](HWND child, LPARAM lp) -> BOOL {
        auto* s = reinterpret_cast<Search*>(lp);
        DWORD child_pid = 0;
        GetWindowThreadProcessId(child, &child_pid);
        if (child_pid != s->host) {
            s->found = child_pid;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&search));
    return search.found ? search.found : pid;
}

std::wstring ImagePathOf(DWORD pid) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    wchar_t path[MAX_PATH * 2]{};
    DWORD size = static_cast<DWORD>(std::size(path));
    std::wstring out;
    if (QueryFullProcessImageNameW(process, 0, path, &size)) out.assign(path, size);
    CloseHandle(process);
    return out;
}

std::wstring FileDescriptionOf(const std::wstring& path) {
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeExW(FILE_VER_GET_NEUTRAL, path.c_str(), &ignored);
    if (!size) return {};
    std::vector<BYTE> data(size);
    if (!GetFileVersionInfoExW(FILE_VER_GET_NEUTRAL, path.c_str(), 0, size, data.data())) return {};
    struct LangCodepage { WORD lang; WORD codepage; };
    LangCodepage* langs = nullptr;
    UINT langs_size = 0;
    if (!VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&langs), &langs_size) ||
        langs_size < sizeof(LangCodepage)) {
        return {};
    }
    wchar_t key[64]{};
    swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\FileDescription", langs[0].lang, langs[0].codepage);
    wchar_t* value = nullptr;
    UINT value_len = 0;
    if (VerQueryValueW(data.data(), key, reinterpret_cast<void**>(&value), &value_len) && value && value_len > 1) {
        return std::wstring(value);
    }
    return {};
}

namespace {

std::wstring ExplicitAumidOf(HWND hwnd) {
    Microsoft::WRL::ComPtr<IPropertyStore> store;
    if (FAILED(SHGetPropertyStoreForWindow(hwnd, IID_PPV_ARGS(&store)))) return {};
    PROPVARIANT pv;
    PropVariantInit(&pv);
    std::wstring out;
    if (SUCCEEDED(store->GetValue(PKEY_AppUserModel_ID, &pv)) && pv.vt == VT_LPWSTR && pv.pwszVal) out = pv.pwszVal;
    PropVariantClear(&pv);
    return out;
}

std::wstring PackagedAumidOf(DWORD pid) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    UINT32 len = 0;
    std::wstring out;
    if (GetApplicationUserModelId(process, &len, nullptr) == ERROR_INSUFFICIENT_BUFFER && len) {
        out.resize(len);
        if (GetApplicationUserModelId(process, &len, out.data()) == ERROR_SUCCESS) {
            out.resize(len ? len - 1 : 0);
        } else {
            out.clear();
        }
    }
    CloseHandle(process);
    return out;
}

std::wstring Lower(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return s;
}

} // namespace

AppIdentity IdentityOf(HWND hwnd) {
    AppIdentity out;
    const DWORD pid = RealPidOf(hwnd);
    out.exe_path = ImagePathOf(pid);
    const std::wstring packaged = PackagedAumidOf(pid);
    const std::wstring explicit_id = ExplicitAumidOf(hwnd);
    out.packaged = !packaged.empty();

    if (!explicit_id.empty()) {
        out.id = explicit_id;
    } else if (!packaged.empty()) {
        out.id = packaged;
    } else {
        out.id = Lower(out.exe_path);
    }
    // Packaged apps start through their AUMID; Win32 apps through their executable
    // (an explicit AUMID only launches when a Start shortcut carries it).
    out.launch = out.packaged ? L"shell:AppsFolder\\" + (packaged.empty() ? out.id : packaged) : out.exe_path;
    if (out.id == L"Microsoft.Windows.Explorer") out.launch = L"explorer.exe";
    return out;
}

void ActivateWindow(HWND hwnd) {
    if (!IsWindow(hwnd)) return;
    // ShowWindow(Async) on a window of an elevated app (Task Manager, an admin terminal)
    // is refused by UIPI; SwitchToThisWindow restores and activates it like the taskbar does.
    bool restored = true;
    if (IsIconic(hwnd)) restored = ShowWindowAsync(hwnd, SW_RESTORE) != FALSE;
    const bool front = restored && SetForegroundWindow(hwnd) != FALSE;
    if (!restored || !front) SwitchToThisWindow(hwnd, TRUE);
}

void MinimizeWindow(HWND hwnd) {
    if (!IsWindow(hwnd) || IsIconic(hwnd)) return;
    // WM_SYSCOMMAND passes UIPI, so this also minimizes elevated apps' windows.
    if (!ShowWindowAsync(hwnd, SW_MINIMIZE)) PostMessageW(hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
}

void SaveFxGuard(const std::vector<std::pair<HWND, bool>>& cloaked, int min_animate) {
    const std::wstring path = LoomDataPath(L"fx-guard.txt");
    if (cloaked.empty() && min_animate < 0) {
        DeleteFileW(path.c_str());
        return;
    }
    constexpr wchar_t kNewline = 0x0A;
    std::wstring text = std::to_wstring(min_animate);
    text += kNewline;
    for (const auto& [hwnd, added] : cloaked) {
        text += std::to_wstring(reinterpret_cast<uintptr_t>(hwnd)) + L" " + (added ? L"1" : L"0");
        text += kNewline;
    }
    WriteTextFile(path, text);
}

void RestoreFxGuard() {
    const std::wstring path = LoomDataPath(L"fx-guard.txt");
    const std::wstring text = ReadTextFile(path);
    if (text.empty()) return;
    size_t pos = 0;
    bool first = true;
    while (pos < text.size()) {
        size_t end = text.find(wchar_t{0x0A}, pos);
        if (end == std::wstring::npos) end = text.size();
        const std::wstring line = text.substr(pos, end - pos);
        pos = end + 1;
        if (line.empty()) continue;
        if (first) {
            first = false;
            const int min_animate = _wtoi(line.c_str());
            if (min_animate >= 0) {
                ANIMATIONINFO ai{sizeof(ai), min_animate};
                SystemParametersInfoW(SPI_SETANIMATION, sizeof(ai), &ai, 0);
            }
            continue;
        }
        const HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(_wcstoui64(line.c_str(), nullptr, 10)));
        const bool added = line.size() > 2 && line.back() == L'1';
        if (!IsWindow(hwnd)) continue;
        const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (!(ex & WS_EX_LAYERED)) continue;
        BYTE alpha = 255;
        DWORD flags = 0;
        COLORREF key = 0;
        if (!GetLayeredWindowAttributes(hwnd, &key, &alpha, &flags) || !(flags & LWA_ALPHA) || alpha != 0) continue;
        SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
        if (added) {
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex & ~static_cast<LONG_PTR>(WS_EX_LAYERED));
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
        RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
    DeleteFileW(path.c_str());
}

void RequestClose(HWND hwnd) {
    if (IsWindow(hwnd)) PostMessageW(hwnd, WM_SYSCOMMAND, SC_CLOSE, 0);
}

} // namespace loom::sys
