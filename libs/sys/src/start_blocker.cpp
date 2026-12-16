#include "loom/sys/start_blocker.h"

#include "loom/core/log.h"

#include <condition_variable>
#include <deque>
#include <mutex>

namespace loom::sys {
namespace {

constexpr ULONG_PTR kTag = 0x4C4F4F4D;  // 'LOOM': our own injected keys pass untouched

constexpr UINT kRenewHook = WM_APP + 64;

enum class EmitKind { StartTrigger, RecoverStart, PowerTrigger, SearchTrigger, AltTabTrigger, LangTrigger, ShellTap, ComboStart, SingleKey };

// Bits of HookState::shell_keys.
constexpr uint32_t kShellPanel = 1, kShellWidgets = 2, kShellAi = 4, kShellRun = 8, kShellQuickLink = 16, kShellClipboard = 32;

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
    unsigned win_mask = 0;             // physical Win keys down, including overlaps
    bool combo_queuing = false;          // true when combo started via emit_q: keep FIFO order until Win-up
    bool win_consumed_by_loom = false;   // Win+Q / Win+S handled by Loom: don't open Start on Win-up
    DWORD search_swallowed_vk = 0;       // Q or S swallowed on down: swallow its key-up too
    bool esc_swallowed = false;          // Ctrl+Esc was taken: swallow its key-up too
    bool f4_swallowed = false;           // Desktop Alt+F4 was taken: swallow its key-up too
    bool alt_held = false;               // explicit Alt state tracked in hook (never lags behind GetAsyncKeyState)
    ULONGLONG alt_held_at = 0;
    bool tab_swallowed = false;          // Tab down was swallowed for Alt+Tab: swallow its key-up too
    std::atomic<uint32_t> alt_tab_active{0};  // active session, zero while closed
    uint32_t alt_tab_seq = 0;            // monotonic Alt+Tab session id (prevents stale Commit/Step races)
    std::atomic<bool> replace_start{false};
    std::atomic<bool> ctrl_esc{false};
    std::atomic<bool> search{false};
    std::atomic<bool> language{false};
    std::atomic<uint32_t> shell_keys{0};
    std::atomic<HWND> alt_tab_hwnd{nullptr};
    std::atomic<HWND> lock_key_hwnd{nullptr};
    std::atomic<ULONGLONG> last_combo{0};
    std::atomic<uint32_t> tap_sequence{0};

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

bool StartBlocker::ReplacesStart() const noexcept {
    return running() && g_state.replace_start.load();
}

void StartBlocker::SetReplaceStart(bool on, bool ctrl_esc, bool search, bool language) noexcept {
    g_state.ctrl_esc.store(on && ctrl_esc);
    g_state.search.store(on && search);
    g_state.language.store(on && language);
    g_state.replace_start.store(on);
}

void StartBlocker::SetShellKeys(bool panel, bool widgets, bool ai, bool run, bool quick_link, bool clipboard) noexcept {
    g_state.shell_keys.store((panel ? kShellPanel : 0u) | (widgets ? kShellWidgets : 0u) | (ai ? kShellAi : 0u) |
                             (run ? kShellRun : 0u) | (quick_link ? kShellQuickLink : 0u) | (clipboard ? kShellClipboard : 0u));
}

void StartBlocker::SetAltTabTarget(HWND hwnd) noexcept {
    g_state.alt_tab_hwnd.store(hwnd);
    if (!hwnd) g_state.alt_tab_active.store(0);
}

void StartBlocker::SetLockKeyTarget(HWND hwnd) noexcept {
    g_state.lock_key_hwnd.store(hwnd);
}

void StartBlocker::ResetAltTab(uint32_t seq) noexcept {
    g_state.alt_tab_active.compare_exchange_strong(seq, 0);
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
        } else if (task.kind == EmitKind::RecoverStart) {
            if (g_state.replace_start.load()) EmitTap(StartBlocker::kRecoverVk);
        } else if (task.kind == EmitKind::PowerTrigger) {
            EmitTap(StartBlocker::kPowerTriggerVk);
        } else if (task.kind == EmitKind::SearchTrigger) {
            EmitTap(StartBlocker::kSearchTriggerVk);
        } else if (task.kind == EmitKind::AltTabTrigger) {
            EmitTap(StartBlocker::kAltTabTriggerVk);
        } else if (task.kind == EmitKind::LangTrigger) {
            EmitTap(StartBlocker::kLangTriggerVk);
        } else if (task.kind == EmitKind::ShellTap) {
            EmitTap(task.key_vk);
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
    g_state.win_mask = 0;
    g_state.win_down = g_state.combo_queuing = g_state.win_consumed_by_loom = false;
    g_state.esc_swallowed = g_state.f4_swallowed = false;
    g_state.alt_tab_active.store(0);
    g_state.alt_held = g_state.tab_swallowed = false;
    g_state.alt_held_at = 0;
    g_state.search_swallowed_vk = 0;
    g_state.win_down_at = 0;
    g_state.win_vk = 0;
    g_state.last_combo = 0;
    g_state.hook = SetWindowsHookExW(WH_KEYBOARD_LL, &StartBlocker::Proc, nullptr, 0);
    SetEvent(ready);
    if (!g_state.hook) return;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == kRenewHook) {
            // A low-level hook can silently time out. Install first so a failure
            // never removes a working hook. Both callbacks run on this thread.
            if (HHOOK next = SetWindowsHookExW(WH_KEYBOARD_LL, &StartBlocker::Proc, nullptr, 0)) {
                UnhookWindowsHookEx(g_state.hook);
                g_state.hook = next;
            }
            continue;
        }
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

uint32_t StartBlocker::TapSequence() noexcept {
    return g_state.tap_sequence.load();
}

void StartBlocker::RecoverStart() {
    if (!ReplacesStart()) return;
    PostThreadMessageW(thread_id_.load(), kRenewHook, 0, 0);
    QueueEmit(EmitTask{EmitKind::RecoverStart});
}

bool StartBlocker::HandleAltTab(WPARAM wp, const KBDLLHOOKSTRUCT& key) {
    HookState& s = g_state;
    const DWORD vk = key.vkCode;
    // Track Alt explicitly so multi-Tab holds never miss Alt-held due to GetAsyncKeyState lag.
    if (vk == VK_LMENU || vk == VK_RMENU || vk == VK_MENU) {
        if (Down(wp)) {
            s.alt_held = true;
            s.alt_held_at = GetTickCount64();
        } else if (Up(wp)) {
            if ((vk == VK_LMENU && Held(VK_RMENU)) || (vk == VK_RMENU && Held(VK_LMENU)))
                return false;
            s.alt_held = false;
            if (s.alt_tab_active.exchange(0)) {
                if (HWND at_hwnd = s.alt_tab_hwnd.load()) {
                    PostMessageW(at_hwnd, kWmAltTabCommit, static_cast<WPARAM>(s.alt_tab_seq), 0);
                    QueueEmit(EmitTask{EmitKind::AltTabTrigger});
                }
            }
        }
    } else if (s.alt_held && !s.alt_tab_active.load() && GetTickCount64() - s.alt_held_at > 200 &&
               !Held(VK_MENU) && !Held(VK_LMENU) && !Held(VK_RMENU)) {
        s.alt_held = false;
    }

    // Native Loom Alt+Tab switcher: single ordered message channel (Open/Step/Commit/Cancel tagged with session seq).
    //    AltTabTrigger (0x9A) ONLY grants WM_HOTKEY kernel foreground rights and never double-steps.
    if (HWND at_hwnd = s.alt_tab_hwnd.load()) {
        const bool active = s.alt_tab_active.load();
        const bool alt_down = ((key.flags & LLKHF_ALTDOWN) != 0) || s.alt_held || Held(VK_LMENU) || Held(VK_RMENU) || Held(VK_MENU);
        const bool ctrl_down = Held(VK_LCONTROL) || Held(VK_RCONTROL);
        if (vk == VK_TAB) {
            if (Down(wp) && !s.win_down && (active || (alt_down && !ctrl_down))) {
                // If Windows' own Alt+Tab already opened (e.g. triggered while an elevated admin window had focus),
                // let Tab pass through cleanly instead of freezing Windows' switcher on screen!
                if (IsWindowsAltTabForeground()) {
                    if (active) {
                        s.alt_tab_active.store(0);
                        PostMessageW(at_hwnd, kWmAltTabCancel, static_cast<WPARAM>(s.alt_tab_seq), 0);
                    }
                    return false;
                }
                s.tab_swallowed = true;
                s.alt_held = true;
                s.alt_held_at = GetTickCount64();
                const LPARAM rev = (Held(VK_LSHIFT) || Held(VK_RSHIFT)) ? 1 : 0;
                if (!active) {
                    if (++s.alt_tab_seq == 0) ++s.alt_tab_seq;
                    s.alt_tab_active.store(s.alt_tab_seq);
                    // Never inject SendInput(0x9A) while Alt is held (triggers Windows 11 DWM focus race);
                    // AltTabSwitcher stays WS_EX_NOACTIVATE while browsing and AltTabTrigger fires on Alt-up commit.
                    PostMessageW(at_hwnd, kWmAltTabOpen, static_cast<WPARAM>(s.alt_tab_seq), rev);
                } else {
                    PostMessageW(at_hwnd, kWmAltTabStep, static_cast<WPARAM>(s.alt_tab_seq), rev);
                }
                return true;
            }
            // Tab auto-repeat may outlast Alt. Never send an unmatched repeat to the new app.
            if (Down(wp) && s.tab_swallowed) return true;
            if (Up(wp) && (active || s.tab_swallowed)) {
                s.tab_swallowed = false;
                return true;
            }
        }
        if (active) {
            if (vk == VK_ESCAPE && Down(wp)) {
                s.alt_tab_active.store(0);
                PostMessageW(at_hwnd, kWmAltTabCancel, static_cast<WPARAM>(s.alt_tab_seq), 0);
                return true;
            }
            if ((vk == VK_LEFT || vk == VK_RIGHT) && Down(wp)) {
                s.alt_held_at = GetTickCount64();
                PostMessageW(at_hwnd, kWmAltTabStep, static_cast<WPARAM>(s.alt_tab_seq), vk == VK_LEFT ? 1 : 0);
                return true;
            }
        }
    }

    return false;
}

LRESULT CALLBACK StartBlocker::Proc(int code, WPARAM wp, LPARAM lp) {
    if (code != HC_ACTION) return CallNextHookEx(nullptr, code, wp, lp);
    const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
    if (k->dwExtraInfo == kTag) return CallNextHookEx(nullptr, code, wp, lp);

    HookState& s = g_state;
    const DWORD vk = k->vkCode;
    const bool ext = (k->flags & LLKHF_EXTENDED) != 0;

    const unsigned win = vk == VK_LWIN ? 1u : vk == VK_RWIN ? 2u : 0u;
    // A swallowed Win-down is invisible to GetAsyncKeyState, even after a
    // long hold. Only use that test for keys actually forwarded to Windows.
    if (s.combo_queuing && GetTickCount64() - s.win_down_at > 1500 &&
        !Held(VK_LWIN) && !Held(VK_RWIN)) {
        s.win_down = s.combo_queuing = false;
        s.win_mask = 0;
    }

    if (s.combo_queuing) {
        // Replay exactly one matching release for the Win key sent in ComboStart.
        if (win) {
            if (Down(wp)) s.win_mask |= win;
            else s.win_mask &= ~win;
            if (s.win_mask) return 1;
            QueueEmit(EmitTask{EmitKind::SingleKey, 0, static_cast<WORD>(s.win_vk), 0, true, true});
            s.win_down = s.combo_queuing = false;
        } else {
            QueueEmit(EmitTask{EmitKind::SingleKey, 0, static_cast<WORD>(vk), static_cast<WORD>(k->scanCode), ext, Up(wp)});
        }
        return 1;
    }

    // Passive OSD notification for Caps/Num/Scroll Lock (never swallows the key).
    if (Down(wp) && (vk == VK_CAPITAL || vk == VK_NUMLOCK || vk == VK_SCROLL)) {
        if (HWND lock_hwnd = s.lock_key_hwnd.load()) {
            PostMessageW(lock_hwnd, kWmLockKey, static_cast<WPARAM>(vk), 0);
        }
    }

    if (HandleAltTab(wp, *k)) return 1;

    // 3. Swallow key-up of Win+Q / Win+S intercepted by Loom Search.
    if (s.search_swallowed_vk != 0 && vk == s.search_swallowed_vk) {
        if (Up(wp)) s.search_swallowed_vk = 0;
        return 1;
    }

    const bool replace_start = s.replace_start.load();

    // Keep Win private through repeats and modifier-only chords. Forwarding
    // either Win edge before a real shortcut lets Explorer open Start.
    const auto modified = [] { return Held(VK_CONTROL) || Held(VK_MENU) || Held(VK_SHIFT); };
    if ((replace_start || s.win_down) && win) {
        if (Down(wp)) {
            if (!s.win_down) {
                s.win_down = true;
                s.win_consumed_by_loom = modified();
                s.win_down_at = GetTickCount64();
                s.win_vk = vk;
            }
            s.win_mask |= win;
            return 1;
        }
        if (Up(wp) && (s.win_mask & win)) {
            s.win_mask &= ~win;
            if (!s.win_mask) {
                s.win_down = false;
                if (replace_start && !s.win_consumed_by_loom && !modified()) {
                    s.last_combo = 0;
                    ++s.tap_sequence;
                    QueueEmit(EmitTask{EmitKind::StartTrigger});
                }
            }
            return 1;
        }
        // An unmatched release may belong to a key held before Loom started.
        return CallNextHookEx(nullptr, code, wp, lp);
    }

    if (s.win_down && Down(wp)) {
        if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
            vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
            vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) {
            s.win_consumed_by_loom = true;
            return CallNextHookEx(nullptr, code, wp, lp);
        }
        if (s.search.load() && (vk == 'Q' || vk == 'S') && !modified()) {
            s.win_consumed_by_loom = true;
            s.search_swallowed_vk = vk;
            QueueEmit(EmitTask{EmitKind::SearchTrigger});
            return 1;
        }
        // Win+A / Win+N / Win+W / Win+C / Win+R / Win+X: Loom's panels instead of Windows' flyouts.
        if (s.replace_start.load() && !modified()) {
            const uint32_t keys = s.shell_keys.load();
            UINT tap = 0;
            if ((vk == 'A' || vk == 'N') && (keys & kShellPanel)) tap = StartBlocker::kPanelTriggerVk;
            else if (vk == 'W' && (keys & kShellWidgets)) tap = StartBlocker::kWidgetsTriggerVk;
            else if (vk == 'C' && (keys & kShellAi)) tap = StartBlocker::kAiTriggerVk;
            else if (vk == 'R' && (keys & kShellRun)) tap = StartBlocker::kRunTriggerVk;
            else if (vk == 'X' && (keys & kShellQuickLink)) tap = StartBlocker::kQuickLinkTriggerVk;
            else if (vk == 'V' && (keys & kShellClipboard)) tap = StartBlocker::kClipboardTriggerVk;
            if (tap) {
                s.win_consumed_by_loom = true;
                s.search_swallowed_vk = vk;
                EmitTask task{EmitKind::ShellTap};
                task.key_vk = static_cast<WORD>(tap);
                QueueEmit(task);
                return 1;
            }
        }
        if (s.language.load() && vk == VK_SPACE && !modified()) {
            s.win_consumed_by_loom = true;
            s.search_swallowed_vk = vk;
            QueueEmit(EmitTask{EmitKind::LangTrigger});
            return 1;
        }
        s.last_combo = GetTickCount64();
        s.win_down_at = GetTickCount64();
        s.combo_queuing = true;
        QueueEmit(EmitTask{EmitKind::ComboStart, static_cast<WORD>(s.win_vk), static_cast<WORD>(vk),
                           static_cast<WORD>(k->scanCode), ext, false});
        return 1;
    }

    // 5. Ctrl+Esc -> Loom Start.
    if ((s.ctrl_esc.load() || s.esc_swallowed) && vk == VK_ESCAPE) {
        if (Down(wp) && s.esc_swallowed) return 1;
        if (Down(wp) && !s.win_down && Held(VK_CONTROL) && !Held(VK_SHIFT) && !Held(VK_MENU)) {
            s.last_combo = 0;
            ++s.tap_sequence;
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
