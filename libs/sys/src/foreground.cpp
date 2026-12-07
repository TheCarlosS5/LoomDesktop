#include "loom/sys/foreground.h"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <vector>

namespace loom::sys {
namespace {

ForegroundWatcher* g_watcher = nullptr;  // WinEvent callbacks carry no context pointer

std::wstring ClassOf(HWND hwnd) {
    wchar_t buf[128]{};
    GetClassNameW(hwnd, buf, 128);
    return buf;
}

bool IsShellSurface(HWND hwnd) {
    if (!hwnd) return true;
    const std::wstring cls = ClassOf(hwnd);
    return cls == L"Progman" || cls == L"WorkerW" || cls == L"Shell_TrayWnd" ||
           cls == L"Shell_SecondaryTrayWnd";
}

std::wstring TitleOf(HWND hwnd) {
    // For another process's window GetWindowText reads the stored caption without
    // sending WM_GETTEXT, so a hung app cannot block us.
    const int len = GetWindowTextLengthW(hwnd);
    if (len <= 0) return {};
    std::wstring text(static_cast<size_t>(len) + 1, L'\0');
    const int got = GetWindowTextW(hwnd, text.data(), len + 1);
    text.resize(static_cast<size_t>(std::max(0, got)));
    return text;
}

// UWP apps live in ApplicationFrameHost; the real process owns the CoreWindow child.
DWORD RealPidOf(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (ClassOf(hwnd) != L"ApplicationFrameWindow") return pid;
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

} // namespace

ForegroundWatcher::~ForegroundWatcher() {
    Stop();
}

bool ForegroundWatcher::Start(Callback on_change) {
    callback_ = std::move(on_change);
    g_watcher = this;
    constexpr DWORD flags = WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS;
    focus_hook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, WinEventProc, 0, 0, flags);
    restore_hook_ = SetWinEventHook(EVENT_SYSTEM_MINIMIZEEND, EVENT_SYSTEM_MINIMIZEEND, nullptr, WinEventProc, 0, 0, flags);
    OnForeground(GetForegroundWindow());
    return focus_hook_ != nullptr;
}

void ForegroundWatcher::Stop() {
    for (HWINEVENTHOOK* hook : {&focus_hook_, &restore_hook_, &title_hook_}) {
        if (*hook) UnhookWinEvent(*hook);
        *hook = nullptr;
    }
    if (g_watcher == this) g_watcher = nullptr;
}

void CALLBACK ForegroundWatcher::WinEventProc(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG id_object,
                                              LONG id_child, DWORD, DWORD) {
    if (!g_watcher || id_object != OBJID_WINDOW || id_child != CHILDID_SELF) return;
    if (event == EVENT_OBJECT_NAMECHANGE) {
        g_watcher->OnNameChange(hwnd);
    } else {
        g_watcher->OnForeground(event == EVENT_SYSTEM_FOREGROUND ? hwnd : GetForegroundWindow());
    }
}

void ForegroundWatcher::HookTitleOf(DWORD pid) {
    if (pid == title_hook_pid_ && title_hook_) return;
    if (title_hook_) UnhookWinEvent(title_hook_);
    // Scoped to the focused process so we are not woken by every caption in the system.
    title_hook_ = SetWinEventHook(EVENT_OBJECT_NAMECHANGE, EVENT_OBJECT_NAMECHANGE, nullptr, WinEventProc,
                                  pid, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    title_hook_pid_ = pid;
}

std::wstring ForegroundWatcher::AppNameFor(DWORD pid) {
    const std::wstring path = ImagePathOf(pid);
    if (path.empty()) return {};
    if (auto it = name_cache_.find(path); it != name_cache_.end()) return it->second;
    std::wstring name = FileDescriptionOf(path);
    if (name.empty()) name = std::filesystem::path(path).stem().wstring();
    name_cache_.emplace(path, name);
    return name;
}

void ForegroundWatcher::OnForeground(HWND hwnd) {
    if (hwnd) hwnd = GetAncestor(hwnd, GA_ROOT);
    ActiveWindowInfo info;
    if (IsShellSurface(hwnd)) {
        info.is_desktop = true;
    } else {
        info.hwnd = hwnd;
        info.title = TitleOf(hwnd);
        if (info.title.empty()) return;  // transient shell UI (Alt+Tab, flyouts): keep the last one
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid == GetCurrentProcessId()) return;
        info.pid = pid;
        info.app_name = AppNameFor(RealPidOf(hwnd));
        info.is_desktop = false;
        HookTitleOf(pid);
    }
    current_ = std::move(info);
    if (callback_) callback_(current_);
}

void ForegroundWatcher::OnNameChange(HWND hwnd) {
    if (!hwnd || hwnd != current_.hwnd) return;
    std::wstring title = TitleOf(hwnd);
    if (title.empty() || title == current_.title) return;
    current_.title = std::move(title);
    if (callback_) callback_(current_);
}

} // namespace loom::sys
