#include "hotkeys.h"

#include "loom/core/log.h"

namespace loom::shell {
namespace {

constexpr wchar_t kClass[] = L"LoomDesktop.Hotkeys";

} // namespace

Hotkeys::~Hotkeys() {
    Clear();
    if (hwnd_) DestroyWindow(hwnd_);
}

bool Hotkeys::Init() {
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = &Hotkeys::WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);  // fails harmlessly if already registered
    // Message-only window: receives WM_HOTKEY, never shown.
    hwnd_ = CreateWindowExW(0, kClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, this);
    if (!hwnd_) loom::core::LogError(L"Hotkeys: could not create the message window");
    return hwnd_ != nullptr;
}

void Hotkeys::Add(int id, UINT mods, UINT vk, std::wstring keys, std::wstring action, std::function<void()> run, bool enabled,
                  bool always) {
    Binding b;
    b.id = id;
    b.mods = mods;
    b.vk = vk;
    b.keys = std::move(keys);
    b.action = std::move(action);
    b.run = std::move(run);
    b.enabled = enabled;
    b.always = always;
    bindings_.push_back(std::move(b));
    Apply(bindings_.back());
}

void Hotkeys::SetEnabled(int id, bool enabled) {
    for (Binding& b : bindings_) {
        if (b.id != id || b.enabled == enabled) continue;
        b.enabled = enabled;
        if (!enabled) b.taken = false;
        Apply(b);
    }
}

void Hotkeys::SetSuspended(bool suspended) {
    if (suspended == suspended_) return;
    suspended_ = suspended;
    loom::core::LogInfo(suspended ? L"Full-screen app in front: shortcuts released" : L"Shortcuts active again");
    for (Binding& b : bindings_) Apply(b);
}

void Hotkeys::Clear() {
    for (Binding& b : bindings_) {
        if (b.registered && hwnd_) UnregisterHotKey(hwnd_, b.id);
        b.registered = false;
    }
    bindings_.clear();
}

bool Hotkeys::Taken(int id) const {
    for (const Binding& b : bindings_) {
        if (b.id == id) return b.taken;
    }
    return false;
}

bool Hotkeys::Registered(int id) const {
    for (const Binding& b : bindings_) {
        if (b.id == id) return b.registered;
    }
    return false;
}

void Hotkeys::Apply(Binding& b) {
    if (!hwnd_) return;
    const bool want = b.enabled && (b.always || !suspended_);
    if (want && !b.registered) {
        // StartBlocker already filters Win/Ctrl+Esc key-hold auto-repeat; omitting MOD_NOREPEAT on
        // `always` bindings keeps rapid double-taps of Win responsive.
        const UINT flags = b.always ? b.mods : (b.mods | MOD_NOREPEAT);
        b.registered = RegisterHotKey(hwnd_, b.id, flags, b.vk) != FALSE;
        if (!b.registered && !b.taken) {
            loom::core::LogWarn(L"Shortcut " + b.keys + L" is taken by another app or by Windows");
        }
        b.taken = !b.registered;
    } else if (!want && b.registered) {
        UnregisterHotKey(hwnd_, b.id);
        b.registered = false;
    }
}

LRESULT CALLBACK Hotkeys::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    } else if (msg == WM_HOTKEY) {
        auto* self = reinterpret_cast<Hotkeys*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self) {
            for (const Binding& b : self->bindings_) {
                if (b.id != static_cast<int>(wp) || !b.registered || !b.run || (self->suspended_ && !b.always)) continue;
                const auto run = b.run;  // the action may change the bindings
                run();
                break;
            }
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace loom::shell
