#include "loom/sys/start_blocker.h"

#include "loom/core/log.h"

namespace loom::sys {
namespace {

constexpr ULONG_PTR kTag = 0x4C4F4F4D;  // 'LOOM': our own injected keys pass untouched

struct HookState {
    HHOOK hook = nullptr;
    bool win_down = false;
    DWORD win_vk = 0;
    bool combo = false;          // another key went down while Win was held
    bool esc_swallowed = false;  // Ctrl+Esc was taken: swallow its key-up too
    std::atomic<ULONGLONG> last_combo{0};
};
HookState g_state;

INPUT Key(WORD vk, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
    if (vk == VK_LWIN || vk == VK_RWIN) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    in.ki.dwExtraInfo = kTag;
    return in;
}

bool Down(WPARAM wp) { return wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN; }
bool Up(WPARAM wp) { return wp == WM_KEYUP || wp == WM_SYSKEYUP; }
bool Held(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

} // namespace

StartBlocker::~StartBlocker() {
    Stop();
}

bool StartBlocker::Start() {
    if (thread_.joinable()) return true;
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    thread_ = std::thread([this, ready] { Run(ready); });
    WaitForSingleObject(ready, 3000);
    CloseHandle(ready);
    if (!g_state.hook) {
        Stop();
        loom::core::LogError(L"Start blocker: keyboard hook failed; Windows' Start stays available");
        return false;
    }
    loom::core::LogInfo(L"Windows Start replaced by Loom's (Win, Ctrl+Esc)");
    return true;
}

void StartBlocker::Stop() {
    if (!thread_.joinable()) return;
    if (const DWORD id = thread_id_.load()) PostThreadMessageW(id, WM_QUIT, 0, 0);
    thread_.join();
    thread_id_ = 0;
    loom::core::LogInfo(L"Windows Start available again");
}

void StartBlocker::Run(HANDLE ready) {
    // Input must never wait on Loom: Windows drops hooks that answer too slowly.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    MSG msg{};
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);  // create the queue
    thread_id_ = GetCurrentThreadId();
    g_state.win_down = g_state.combo = g_state.esc_swallowed = false;
    g_state.last_combo = 0;
    g_state.hook = SetWindowsHookExW(WH_KEYBOARD_LL, &StartBlocker::Proc, GetModuleHandleW(nullptr), 0);
    SetEvent(ready);
    if (!g_state.hook) return;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    UnhookWindowsHookEx(g_state.hook);
    g_state.hook = nullptr;
}

bool StartBlocker::RecentWinCombo() const noexcept {
    const ULONGLONG t = g_state.last_combo.load();
    return t != 0 && GetTickCount64() - t < 2000;
}

void StartBlocker::Trigger() {
    INPUT in[] = {Key(VK_LWIN, false), Key(kTriggerVk, false), Key(kTriggerVk, true), Key(VK_LWIN, true)};
    SendInput(ARRAYSIZE(in), in, sizeof(INPUT));
}

LRESULT CALLBACK StartBlocker::Proc(int code, WPARAM wp, LPARAM lp) {
    if (code != HC_ACTION) return CallNextHookEx(nullptr, code, wp, lp);
    const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
    if (k->dwExtraInfo == kTag) return CallNextHookEx(nullptr, code, wp, lp);
    HookState& s = g_state;
    const DWORD vk = k->vkCode;

    if (vk == VK_LWIN || vk == VK_RWIN) {
        if (Down(wp)) {
            if (!s.win_down) {  // ignore auto-repeat
                s.win_down = true;
                s.win_vk = vk;
                s.combo = false;
            }
        } else if (Up(wp)) {
            const bool lone = s.win_down && !s.combo;
            s.win_down = false;
            if (lone) {
                // Start opens on a lone Win release. Hand Windows Win+0x97 instead: a combination
                // (no Start) that is also Loom's hotkey for its own Start.
                INPUT in[] = {Key(kTriggerVk, false), Key(kTriggerVk, true), Key(static_cast<WORD>(vk), true)};
                if (SendInput(ARRAYSIZE(in), in, sizeof(INPUT)) == ARRAYSIZE(in)) return 1;
                // Injection refused (secure desktop...): let the key through rather than leave Win stuck.
            }
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }

    if (s.win_down && Down(wp)) {
        s.combo = true;
        s.last_combo = GetTickCount64();
    }

    if (vk == VK_ESCAPE) {
        // Ctrl+Esc opens Start; Ctrl+Shift+Esc (Task Manager) and Alt combinations are left alone.
        if (Down(wp) && s.esc_swallowed) return 1;  // auto-repeat of a taken Ctrl+Esc
        if (Down(wp) && !s.win_down && Held(VK_CONTROL) && !Held(VK_SHIFT) && !Held(VK_MENU)) {
            INPUT in[] = {Key(kTriggerVk, false), Key(kTriggerVk, true)};  // Ctrl is still held: Ctrl+0x97
            if (SendInput(ARRAYSIZE(in), in, sizeof(INPUT)) == ARRAYSIZE(in)) {
                s.esc_swallowed = true;
                return 1;
            }
        } else if (Up(wp) && s.esc_swallowed) {
            s.esc_swallowed = false;
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

} // namespace loom::sys
