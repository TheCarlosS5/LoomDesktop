#include "loom/sys/start_blocker.h"

#include "loom/core/log.h"

#include <condition_variable>
#include <deque>
#include <mutex>

namespace loom::sys {
namespace {

constexpr ULONG_PTR kTag = 0x4C4F4F4D;  // 'LOOM': our own injected keys pass untouched

enum class EmitKind { StartTrigger, PowerTrigger, SearchTrigger, AltTabTrigger, LangTrigger, ComboStart, SingleKey };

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
    bool win_forwarded = false;          // true once Win-down has been sent to Windows (combo in progress)
    bool combo_queuing = false;          // true when combo started via emit_q: keep FIFO order until Win-up
    bool win_consumed_by_loom = false;   // Win+Q / Win+S handled by Loom: don't open Start on Win-up
    DWORD search_swallowed_vk = 0;       // Q or S swallowed on down: swallow its key-up too
    bool esc_swallowed = false;          // Ctrl+Esc was taken: swallow its key-up too
    bool f4_swallowed = false;           // Desktop Alt+F4 was taken: swallow its key-up too
    bool alt_held = false;               // explicit Alt state tracked in hook (never lags behind GetAsyncKeyState)
    ULONGLONG alt_held_at = 0;
    bool tab_swallowed = false;          // Tab down was swallowed for Alt+Tab: swallow its key-up too
    std::atomic<bool> alt_tab_active{false};  // Loom Alt+Tab switcher is held open
    uint32_t alt_tab_seq = 0;            // monotonic Alt+Tab session id (prevents stale Commit/Step races)
    std::atomic<bool> replace_start{true};
    std::atomic<HWND> alt_tab_hwnd{nullptr};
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

void EmitTap(UINT vk) {
    INPUT in[] = {
        Key(static_cast<WORD>(vk), false),
        Key(static_cast<WORD>(vk), true),
    };
    SendInput(ARRAYSIZE(in), in, sizeof(INPUT));
}

bool IsWindowsAltTabForeground() {
    // NEVER call GetWindowTextW() inside WH_KEYBOARD_LL (cross-process SendMessage risks hook timeout!).
    // Only match the dedicated Windows Alt+Tab switcher classes; never match generic XamlExplorerHostIslandWindow
    // which can hold focus with an empty title on Windows 11 and would falsely leak Alt+Tab to Windows.
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    wchar_t cls[64]{};
    if (GetClassNameW(fg, cls, ARRAYSIZE(cls)) == 0) return false;
    return wcscmp(cls, L"MultitaskingViewFrame") == 0 || wcscmp(cls, L"TaskSwitcherWnd") == 0;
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
    loom::core::LogInfo(L"Keyboard hook active (Win, Ctrl+Esc, Win+Q/S, Desktop Alt+F4, Alt+Tab)");
    return true;
}

void StartBlocker::Stop() {
    if (thread_.joinable()) {
        if (const DWORD id = thread_id_.load()) PostThreadMessageW(id, WM_QUIT, 0, 0);
        thread_.join();
        thread_id_ = 0;
        loom::core::LogInfo(L"Keyboard hook stopped");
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

void StartBlocker::SetReplaceStart(bool on) noexcept {
    g_state.replace_start.store(on);
}

void StartBlocker::SetAltTabTarget(HWND hwnd) noexcept {
    g_state.alt_tab_hwnd.store(hwnd);
}

void StartBlocker::ResetAltTab() noexcept {
    g_state.alt_tab_active.store(false);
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
            EmitTap(StartBlocker::kTriggerVk);
        } else if (task.kind == EmitKind::PowerTrigger) {
            EmitTap(StartBlocker::kPowerTriggerVk);
        } else if (task.kind == EmitKind::SearchTrigger) {
            EmitTap(StartBlocker::kSearchTriggerVk);
        } else if (task.kind == EmitKind::AltTabTrigger) {
            EmitTap(StartBlocker::kAltTabTriggerVk);
        } else if (task.kind == EmitKind::LangTrigger) {
            EmitTap(StartBlocker::kLangTriggerVk);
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
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    MSG msg{};
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    thread_id_ = GetCurrentThreadId();
    g_state.win_down = g_state.win_forwarded = g_state.combo_queuing = g_state.win_consumed_by_loom = false;
    g_state.esc_swallowed = g_state.f4_swallowed = false;
    g_state.alt_tab_active.store(false);
    g_state.alt_held = g_state.tab_swallowed = false;
    g_state.alt_held_at = 0;
    g_state.alt_tab_seq = 0;
    g_state.search_swallowed_vk = 0;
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

    // Auto-recover Win combo state if a Win-up was lost (e.g. across an elevated window),
    // so combo_queuing can never stay stuck forwarding Alt+Tab to Windows.
    if ((s.win_down || s.combo_queuing) && GetTickCount64() - s.win_down_at > 1500 &&
        !Held(VK_LWIN) && !Held(VK_RWIN)) {
        s.win_down = false;
        s.win_forwarded = false;
        s.combo_queuing = false;
        s.win_consumed_by_loom = false;
    }

    // 1. FIFO routing while a promoted Win+key combo is being emitted.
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

    // Track Alt explicitly so multi-Tab holds never miss Alt-held due to GetAsyncKeyState lag.
    if (vk == VK_LMENU || vk == VK_RMENU || vk == VK_MENU) {
        if (Down(wp)) {
            s.alt_held = true;
            s.alt_held_at = GetTickCount64();
        } else if (Up(wp)) {
            s.alt_held = false;
            if (s.alt_tab_active.exchange(false)) {
                if (HWND at_hwnd = s.alt_tab_hwnd.load()) {
                    PostMessageW(at_hwnd, kWmAltTabCommit, static_cast<WPARAM>(s.alt_tab_seq), 0);
                    QueueEmit(EmitTask{EmitKind::AltTabTrigger});
                }
            }
        }
    } else if (s.alt_held && !s.alt_tab_active.load() && GetTickCount64() - s.alt_held_at > 6000 &&
               !Held(VK_MENU) && !Held(VK_LMENU) && !Held(VK_RMENU)) {
        s.alt_held = false;
    }

    // 2. Native Loom Alt+Tab switcher: single ordered message channel (Open/Step/Commit/Cancel tagged with session seq).
    //    AltTabTrigger (0x9A) ONLY grants WM_HOTKEY kernel foreground rights and never double-steps.
    if (HWND at_hwnd = s.alt_tab_hwnd.load()) {
        const bool active = s.alt_tab_active.load();
        const bool alt_down = ((k->flags & LLKHF_ALTDOWN) != 0) || s.alt_held || Held(VK_LMENU) || Held(VK_RMENU) || Held(VK_MENU);
        const bool ctrl_down = Held(VK_LCONTROL) || Held(VK_RCONTROL);
        if (vk == VK_TAB) {
            if (Down(wp) && !s.win_down && (active || (alt_down && !ctrl_down))) {
                // If Windows' own Alt+Tab already opened (e.g. triggered while an elevated admin window had focus),
                // let Tab pass through cleanly instead of freezing Windows' switcher on screen!
                if (IsWindowsAltTabForeground()) {
                    if (active) {
                        s.alt_tab_active.store(false);
                        PostMessageW(at_hwnd, kWmAltTabCancel, static_cast<WPARAM>(s.alt_tab_seq), 0);
                    }
                    return CallNextHookEx(nullptr, code, wp, lp);
                }
                s.tab_swallowed = true;
                s.alt_held = true;
                s.alt_held_at = GetTickCount64();
                const LPARAM rev = (Held(VK_LSHIFT) || Held(VK_RSHIFT)) ? 1 : 0;
                if (!active) {
                    s.alt_tab_active.store(true);
                    ++s.alt_tab_seq;
                    // Never inject SendInput(0x9A) while Alt is held (triggers Windows 11 DWM focus race);
                    // AltTabSwitcher stays WS_EX_NOACTIVATE while browsing and AltTabTrigger fires on Alt-up commit.
                    PostMessageW(at_hwnd, kWmAltTabOpen, static_cast<WPARAM>(s.alt_tab_seq), rev);
                } else {
                    PostMessageW(at_hwnd, kWmAltTabStep, static_cast<WPARAM>(s.alt_tab_seq), rev);
                }
                return 1;
            }
            if (Up(wp) && (active || s.tab_swallowed)) {
                s.tab_swallowed = false;
                return 1;
            }
        }
        if (active) {
            if (vk == VK_ESCAPE && Down(wp)) {
                s.alt_tab_active.store(false);
                PostMessageW(at_hwnd, kWmAltTabCancel, static_cast<WPARAM>(s.alt_tab_seq), 0);
                return 1;
            }
            if ((vk == VK_LEFT || vk == VK_RIGHT) && Down(wp)) {
                s.alt_held_at = GetTickCount64();
                PostMessageW(at_hwnd, kWmAltTabStep, static_cast<WPARAM>(s.alt_tab_seq), vk == VK_LEFT ? 1 : 0);
                return 1;
            }
        }
    }

    // 3. Swallow key-up of Win+Q / Win+S intercepted by Loom Search.
    if (s.search_swallowed_vk != 0 && vk == s.search_swallowed_vk) {
        if (Up(wp)) s.search_swallowed_vk = 0;
        return 1;
    }

    const bool replace_start = s.replace_start.load();

    // 4. Win key: lone tap opens Loom Start; Win+Q / Win+S opens Loom Search; other Win+keys promote in FIFO order.
    if (replace_start && (vk == VK_LWIN || vk == VK_RWIN)) {
        if (Down(wp)) {
            if (s.win_down && !s.win_forwarded && GetTickCount64() - s.win_down_at > 3000) {
                s.win_down = false;
                s.win_consumed_by_loom = false;
            }
            if (!s.win_down) {
                s.win_down = true;
                s.win_consumed_by_loom = false;
                s.win_down_at = GetTickCount64();
                s.win_vk = vk;
                if (Held(VK_CONTROL) || Held(VK_MENU) || Held(VK_SHIFT)) {
                    s.win_forwarded = true;
                    s.last_combo = GetTickCount64();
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
            const bool consumed = s.win_consumed_by_loom;
            s.win_down = false;
            s.win_forwarded = false;
            s.win_consumed_by_loom = false;
            if (was_down && !forwarded) {
                if (!consumed) QueueEmit(EmitTask{EmitKind::StartTrigger});
                return 1;
            }
            return CallNextHookEx(nullptr, code, wp, lp);
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }

    if (s.win_down && Down(wp)) {
        if (!s.win_forwarded && (vk == 'Q' || vk == 'S') && !Held(VK_CONTROL) && !Held(VK_MENU) && !Held(VK_SHIFT)) {
            s.win_consumed_by_loom = true;
            s.search_swallowed_vk = vk;
            QueueEmit(EmitTask{EmitKind::SearchTrigger});
            return 1;
        }
        if (!s.win_forwarded && vk == VK_SPACE && !Held(VK_CONTROL) && !Held(VK_MENU) && !Held(VK_SHIFT)) {
            s.win_consumed_by_loom = true;
            s.search_swallowed_vk = vk;
            QueueEmit(EmitTask{EmitKind::LangTrigger});
            return 1;
        }
        s.last_combo = GetTickCount64();
        if (!s.win_forwarded) {
            s.win_forwarded = true;
            s.combo_queuing = true;
            QueueEmit(EmitTask{EmitKind::ComboStart, static_cast<WORD>(s.win_vk), static_cast<WORD>(vk),
                               static_cast<WORD>(k->scanCode), ext, false});
            return 1;
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }

    // 5. Ctrl+Esc -> Loom Start.
    if (replace_start && vk == VK_ESCAPE) {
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

    // 6. Desktop Alt+F4 -> Loom PowerOverlay (normal app windows close untouched).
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
