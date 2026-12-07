#include "loom/sys/foreground.h"
#include "loom/sys/window_utils.h"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <vector>

namespace loom::sys {
namespace {

ForegroundWatcher* g_watcher = nullptr;  // WinEvent callbacks carry no context pointer

bool IsShellSurface(HWND hwnd) {
    if (!hwnd) return true;
    const std::wstring cls = ClassNameOf(hwnd);
    return cls == L"Progman" || cls == L"WorkerW" || cls == L"Shell_TrayWnd" ||
           cls == L"Shell_SecondaryTrayWnd";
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
