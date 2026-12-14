// Feed synthetic records directly into the router. No keyboard hook, emitter or SendInput.
#include "loom/sys/start_blocker.h"

#include <cstdio>
#include <string>

namespace loom::sys {
struct AltTabHookTest {
    static bool Key(DWORD vk, bool up = false) {
        KBDLLHOOKSTRUCT key{};
        key.vkCode = vk;
        key.flags = (vk == VK_LMENU ? 0 : LLKHF_ALTDOWN) | (up ? LLKHF_UP : 0);
        return StartBlocker::HandleAltTab(up ? WM_SYSKEYUP : WM_SYSKEYDOWN, key);
    }

    static int Run(HWND target) {
        using Hook = StartBlocker;
        Hook hook;
        if (Key(VK_TAB)) return 1;  // disabled
        hook.SetAltTabTarget(target);
        hook.thread_id_ = GetCurrentThreadId();  // emulate a running hook, without installing it
        hook.SetReplaceStart(false, false, false, false);
        if (hook.ReplacesStart()) return 10;
        hook.SetReplaceStart(true, true, true, true);
        if (!hook.ReplacesStart()) return 11;
        const auto route = [](DWORD vk, bool up = false) {
            KBDLLHOOKSTRUCT key{};
            key.vkCode = vk;
            key.flags = LLKHF_EXTENDED | (up ? LLKHF_UP : 0);
            return Hook::Proc(HC_ACTION, up ? WM_KEYUP : WM_KEYDOWN, reinterpret_cast<LPARAM>(&key)) != 0;
        };
        unsigned taps = 0;
        for (int i = 0; i < 10000; ++i) {
            const auto win = i % 2 ? VK_LWIN : VK_RWIN;
            if (!route(win) || !route(win) || !route(win, true) || Hook::TapSequence() != ++taps) return 12;
        }
        if (!route(VK_LWIN) || !route(VK_RWIN) || !route(VK_LWIN, true) ||
            Hook::TapSequence() != taps || !route(VK_RWIN, true) || Hook::TapSequence() != ++taps) return 13;
        for (auto key : {int('S'), int('Q'), VK_SPACE, int('E'), int('D')}) {
            if (!route(VK_LWIN) || !route(key) || !route(key, true) || !route(VK_LWIN, true) ||
                Hook::TapSequence() != taps) return 14;
        }
        if (!route(VK_LWIN) || route(VK_LSHIFT) || route(VK_LSHIFT, true) || !route(VK_LWIN, true) ||
            Hook::TapSequence() != taps) return 15;
        if (!route(VK_LWIN)) return 16;
        hook.SetReplaceStart(false, false, false, false);
        if (!route(VK_LWIN, true) || route(VK_RWIN) || route(VK_RWIN, true) || Hook::TapSequence() != taps) return 17;
        // Passive lock-key forwarding to OSD must never swallow Caps/Num/Scroll Lock.
        hook.SetLockKeyTarget(target);
        for (DWORD lk : {DWORD(VK_CAPITAL), DWORD(VK_NUMLOCK), DWORD(VK_SCROLL)}) {
            if (route(lk) || route(lk, true)) return 18;
            MSG lm{};
            if (!PeekMessageW(&lm, target, Hook::kWmLockKey, Hook::kWmLockKey, PM_REMOVE) || lm.wParam != lk) return 19;
        }
        hook.SetLockKeyTarget(nullptr);
        hook.thread_id_ = 0;
        auto next = [&](UINT msg, unsigned seq, bool reverse = false) {
            MSG m{};
            return PeekMessageW(&m, target, Hook::kWmAltTabOpen, Hook::kWmAltTabCancel, PM_REMOVE) &&
                   m.message == msg && m.wParam == seq && m.lParam == reverse;
        };

        for (unsigned seq = 1; seq <= 1000; ++seq) {
            if (Key(VK_LMENU) || !Key(VK_TAB) || !Key(VK_TAB, true) || !next(Hook::kWmAltTabOpen, seq)) return 2;
            // The UI completes the previous session while Alt is still down in this one.
            Hook::ResetAltTab(seq - 1);
            for (int i = 0; i < 32; ++i) {
                if (!Key(VK_TAB) || !Key(VK_TAB, true) || !next(Hook::kWmAltTabStep, seq)) return 3;
            }
            if (!Key(VK_LEFT) || !next(Hook::kWmAltTabStep, seq, true)) return 4;
            if (seq % 2 == 0) {
                if (!Key(VK_ESCAPE) || !next(Hook::kWmAltTabCancel, seq) || Key(VK_LMENU, true)) return 5;
            } else {
                if (Key(VK_LMENU, true) || !next(Hook::kWmAltTabCommit, seq)) return 6;
            }
            MSG m{};
            if (PeekMessageW(&m, target, Hook::kWmAltTabOpen, Hook::kWmAltTabCancel, PM_REMOVE)) return 7;
        }
        hook.SetAltTabTarget(nullptr);
        return 0;
    }
};
} // namespace loom::sys

int main() {
    // Isolate GetAsyncKeyState from any modifiers the user is physically holding.
    const auto name = L"LoomHookTest-" + std::to_wstring(GetCurrentProcessId());
    HDESK desk = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desk || !SetThreadDesktop(desk)) return 8;
    HWND target = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    if (!target) return 9;
    const int result = loom::sys::AltTabHookTest::Run(target);
    DestroyWindow(target);
    if (result) std::fprintf(stderr, "Keyboard hook failed at check %d\n", result);
    return result;
}
