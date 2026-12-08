#include "loom/sys/start_blocker.h"

#include "loom/core/log.h"

#include <condition_variable>
#include <deque>
#include <mutex>

namespace loom::sys {
namespace {

constexpr ULONG_PTR kTag = 0x4C4F4F4D;  // 'LOOM': our own injected keys pass untouched

enum class EmitKind { StartTrigger, PowerTrigger, ComboStart, SingleKey };

struct EmitTask {
    EmitKind kind = EmitKind::StartTrigger;
    WORD win_vk = 0;
    WORD key_vk = 0;
    WORD scan = 0;
    bool extended = false;
    bool key_up = false;
};

struct HookState {
    HHOOK hook = nullptr;
    bool win_down = false;
    ULONGLONG win_down_at = 0;
    DWORD win_vk = 0;
    bool win_forwarded = false;   // true once Win-down has been sent to Windows (combo in progress)
    bool combo_queuing = false;   // true when combo started via emit_q: keep FIFO order until Win-up
    bool esc_swallowed = false;   // Ctrl+Esc was taken: swallow its key-up too
    bool f4_swallowed = false;    // Desktop Alt+F4 was taken: swallow its key-up too
    std::atomic<ULONGLONG> last_combo{0};

    // Dedicated emitter queue so the WH_KEYBOARD_LL hook thread NEVER calls SendInput() itself
    // and never hits Windows' LowLevelHooksTimeout, while keeping Win+key combos in strict FIFO order.
    std::mutex emit_mu;
    std::condition_variable emit_cv;
    std::deque<EmitTask> emit_q;
    bool emit_stop = false;
};
HookState g_state;

INPUT Key(WORD vk, bool up, WORD scan = 0, bool extended = false) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.wScan = scan;
    in.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0);
    if (extended || vk == VK_LWIN || vk == VK_RWIN) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    in.ki.dwExtraInfo = kTag;
    return in;
}

bool Down(WPARAM wp) { return wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN; }
bool Up(WPARAM wp) { return wp == WM_KEYUP || wp == WM_SYSKEYUP; }
bool Held(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

void EmitStartTrigger() {
    // Modifier-free unassigned VK 0x97: fires Loom's registered hotkey (with foreground rights)
    // without ever sending VK_LWIN to Windows, so Windows Start / SearchHost can never trigger.
    INPUT in[] = {
        Key(StartBlocker::kTriggerVk, false),
        Key(StartBlocker::kTriggerVk, true),
    };
    SendInput(ARRAYSIZE(in), in, sizeof(INPUT));
}

void EmitPowerTrigger() {
    INPUT in[] = {
        Key(StartBlocker::kPowerTriggerVk, false),
        Key(StartBlocker::kPowerTriggerVk, true),
    };
    SendInput(ARRAYSIZE(in), in, sizeof(INPUT));
}

bool IsDesktopForeground() {
    HWND fg = GetForegroundWindow();
    if (!fg) return true;
    HWND root = GetAncestor(fg, GA_ROOT);
    if (root) fg = root;
    wchar_t cls[64]{};
    if (GetClassNameW(fg, cls, ARRAYSIZE(cls)) == 0) return false;
    return wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0;
}

void QueueEmit(EmitTask task) {
    {
        std::lock_guard lock(g_state.emit_mu);
        if (g_state.emit_stop) return;
        g_state.emit_q.push_back(task);
    }
    g_state.emit_cv.notify_one();
}

} // namespace

StartBlocker::~StartBlocker() {
    Stop();
}

bool StartBlocker::Start() {
    if (thread_.joinable()) return true;
    {
        std::lock_guard lock(g_state.emit_mu);
        g_state.emit_q.clear();
        g_state.emit_stop = false;
    }
    emitter_ = std::thread([this] { EmitLoop(); });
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
    if (thread_.joinable()) {
        if (const DWORD id = thread_id_.load()) PostThreadMessageW(id, WM_QUIT, 0, 0);
        thread_.join();
        thread_id_ = 0;
        loom::core::LogInfo(L"Windows Start available again");
    }
    if (emitter_.joinable()) {
        {
            std::lock_guard lock(g_state.emit_mu);
            g_state.emit_stop = true;
            g_state.emit_q.clear();
        }
        g_state.emit_cv.notify_all();
        emitter_.join();
    }
}

void StartBlocker::EmitLoop() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    for (;;) {
        EmitTask task;
        {
            std::unique_lock lock(g_state.emit_mu);
            g_state.emit_cv.wait(lock, [] { return g_state.emit_stop || !g_state.emit_q.empty(); });
            if (g_state.emit_stop) break;
            task = g_state.emit_q.front();
            g_state.emit_q.pop_front();
        }
        if (task.kind == EmitKind::StartTrigger) {
            EmitStartTrigger();
        } else if (task.kind == EmitKind::PowerTrigger) {
            EmitPowerTrigger();
        } else if (task.kind == EmitKind::ComboStart) {
            INPUT in[] = {
                Key(task.win_vk, false),
                Key(task.key_vk, false, task.scan, task.extended),
            };
            SendInput(ARRAYSIZE(in), in, sizeof(INPUT));
        } else {
            INPUT in = Key(task.key_vk, task.key_up, task.scan, task.extended);
            SendInput(1, &in, sizeof(INPUT));
        }
    }
}

void StartBlocker::Run(HANDLE ready) {
    // Dedicated hook thread: never calls SendInput or blocks on I/O, always returns in < 10 us.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    MSG msg{};
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);  // create the queue
    thread_id_ = GetCurrentThreadId();
    g_state.win_down = g_state.win_forwarded = g_state.combo_queuing = g_state.esc_swallowed = g_state.f4_swallowed = false;
    g_state.win_down_at = 0;
    g_state.win_vk = 0;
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
    QueueEmit(EmitTask{EmitKind::StartTrigger});
}

void StartBlocker::DismissWindowsStart() {
    INPUT in[] = {Key(VK_ESCAPE, false), Key(VK_ESCAPE, true)};
    SendInput(ARRAYSIZE(in), in, sizeof(INPUT));
}

LRESULT CALLBACK StartBlocker::Proc(int code, WPARAM wp, LPARAM lp) {
    if (code != HC_ACTION) return CallNextHookEx(nullptr, code, wp, lp);
    const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
    if (k->dwExtraInfo == kTag) return CallNextHookEx(nullptr, code, wp, lp);

    HookState& s = g_state;
    const DWORD vk = k->vkCode;
    const bool ext = (k->flags & LLKHF_EXTENDED) != 0;

    // While a promoted Win+key combo is being emitted via the FIFO queue, route all events
    // through the same queue until Win is released so Win-up can never overtake Win-down.
    if (s.combo_queuing) {
        const bool is_up = Up(wp);
        QueueEmit(EmitTask{EmitKind::SingleKey, 0, static_cast<WORD>(vk), static_cast<WORD>(k->scanCode), ext, is_up});
        if (is_up && (vk == VK_LWIN || vk == VK_RWIN)) {
            s.win_down = false;
            s.win_forwarded = false;
            s.combo_queuing = false;
        }
        return 1;
    }

    if (vk == VK_LWIN || vk == VK_RWIN) {
        if (Down(wp)) {
            if (s.win_down && !s.win_forwarded && GetTickCount64() - s.win_down_at > 3000) {
                // Recovery if an elevated/UIPI window swallowed a prior Win key-up.
                s.win_down = false;
            }
            if (!s.win_down) {
                s.win_down = true;
                s.win_down_at = GetTickCount64();
                s.win_vk = vk;
                if (Held(VK_CONTROL) || Held(VK_MENU) || Held(VK_SHIFT)) {
                    s.win_forwarded = true;
                    s.last_combo = GetTickCount64();
                    if (vk == VK_F4) {
        if (Down(wp) && s.f4_swallowed) return 1;
        if (Down(wp) && !s.win_down && Held(VK_MENU) && !Held(VK_CONTROL) && !Held(VK_SHIFT) && IsDesktopForeground()) {
            QueueEmit(EmitTask{EmitKind::PowerTrigger});
            s.f4_swallowed = true;
            return 1;
        } else if (Up(wp) && s.f4_swallowed) {
            s.f4_swallowed = false;
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
                }
                s.win_forwarded = false;
                return 1;
            }
            return s.win_forwarded ? CallNextHookEx(nullptr, code, wp, lp) : 1;
        }
        if (Up(wp)) {
            const bool was_down = s.win_down;
            const bool forwarded = s.win_forwarded;
            s.win_down = false;
            s.win_forwarded = false;
            if (was_down && !forwarded) {
                QueueEmit(EmitTask{EmitKind::StartTrigger});
                return 1;
            }
            if (vk == VK_F4) {
        if (Down(wp) && s.f4_swallowed) return 1;
        if (Down(wp) && !s.win_down && Held(VK_MENU) && !Held(VK_CONTROL) && !Held(VK_SHIFT) && IsDesktopForeground()) {
            QueueEmit(EmitTask{EmitKind::PowerTrigger});
            s.f4_swallowed = true;
            return 1;
        } else if (Up(wp) && s.f4_swallowed) {
            s.f4_swallowed = false;
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
        }
        if (vk == VK_F4) {
        if (Down(wp) && s.f4_swallowed) return 1;
        if (Down(wp) && !s.win_down && Held(VK_MENU) && !Held(VK_CONTROL) && !Held(VK_SHIFT) && IsDesktopForeground()) {
            QueueEmit(EmitTask{EmitKind::PowerTrigger});
            s.f4_swallowed = true;
            return 1;
        } else if (Up(wp) && s.f4_swallowed) {
            s.f4_swallowed = false;
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
    }

    if (s.win_down && Down(wp)) {
        s.last_combo = GetTickCount64();
        if (!s.win_forwarded) {
            s.win_forwarded = true;
            s.combo_queuing = true;
            QueueEmit(EmitTask{EmitKind::ComboStart, static_cast<WORD>(s.win_vk), static_cast<WORD>(vk),
                               static_cast<WORD>(k->scanCode), ext, false});
            return 1;
        }
        if (vk == VK_F4) {
        if (Down(wp) && s.f4_swallowed) return 1;
        if (Down(wp) && !s.win_down && Held(VK_MENU) && !Held(VK_CONTROL) && !Held(VK_SHIFT) && IsDesktopForeground()) {
            QueueEmit(EmitTask{EmitKind::PowerTrigger});
            s.f4_swallowed = true;
            return 1;
        } else if (Up(wp) && s.f4_swallowed) {
            s.f4_swallowed = false;
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
    }

    if (vk == VK_ESCAPE) {
        if (Down(wp) && s.esc_swallowed) return 1;
        if (Down(wp) && !s.win_down && Held(VK_CONTROL) && !Held(VK_SHIFT) && !Held(VK_MENU)) {
            QueueEmit(EmitTask{EmitKind::StartTrigger});
            s.esc_swallowed = true;
            return 1;
        } else if (Up(wp) && s.esc_swallowed) {
            s.esc_swallowed = false;
            return 1;
        }
    }
    if (vk == VK_F4) {
        if (Down(wp) && s.f4_swallowed) return 1;
        if (Down(wp) && !s.win_down && Held(VK_MENU) && !Held(VK_CONTROL) && !Held(VK_SHIFT) && IsDesktopForeground()) {
            QueueEmit(EmitTask{EmitKind::PowerTrigger});
            s.f4_swallowed = true;
            return 1;
        } else if (Up(wp) && s.f4_swallowed) {
            s.f4_swallowed = false;
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

} // namespace loom::sys
