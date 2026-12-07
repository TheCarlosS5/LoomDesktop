#include "loom/sys/vdesk.h"
#include "loom/core/log.h"

#include <dwmapi.h>
#include <shobjidl_core.h>
#include <wrl/client.h>

#include <algorithm>
#include <cwchar>
#include <string>

namespace loom::sys {
namespace {

// CLSID_VirtualDesktopManager (documented; declared in ShObjIdl.h, not ShObjIdl_core.h).
constexpr CLSID kClsidVirtualDesktopManager = {0xAA509086, 0x5CA9, 0x4C25, {0x8F, 0x95, 0x58, 0x9D, 0x3C, 0x07, 0xB4, 0x8A}};

constexpr wchar_t kDesktopsKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\VirtualDesktops";

std::vector<BYTE> ReadBinary(HKEY root, const std::wstring& subkey, const wchar_t* value) {
    DWORD size = 0;
    if (RegGetValueW(root, subkey.c_str(), value, RRF_RT_REG_BINARY, nullptr, nullptr, &size) != ERROR_SUCCESS || !size) {
        return {};
    }
    std::vector<BYTE> data(size);
    if (RegGetValueW(root, subkey.c_str(), value, RRF_RT_REG_BINARY, nullptr, data.data(), &size) != ERROR_SUCCESS) {
        return {};
    }
    data.resize(size);
    return data;
}

std::vector<GUID> ReadDesktopIds() {
    const auto raw = ReadBinary(HKEY_CURRENT_USER, kDesktopsKey, L"VirtualDesktopIDs");
    std::vector<GUID> ids(raw.size() / sizeof(GUID));
    if (!ids.empty()) memcpy(ids.data(), raw.data(), ids.size() * sizeof(GUID));
    return ids;
}

GUID ReadCurrentId() {
    GUID id{};
    // Windows 11 keeps it next to the list; Windows 10 under the logon session.
    auto raw = ReadBinary(HKEY_CURRENT_USER, kDesktopsKey, L"CurrentVirtualDesktop");
    if (raw.size() < sizeof(GUID)) {
        DWORD session = 0;
        ProcessIdToSessionId(GetCurrentProcessId(), &session);
        const std::wstring legacy = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\SessionInfo\\" +
                                    std::to_wstring(session) + L"\\VirtualDesktops";
        raw = ReadBinary(HKEY_CURRENT_USER, legacy, L"CurrentVirtualDesktop");
    }
    if (raw.size() >= sizeof(GUID)) memcpy(&id, raw.data(), sizeof(GUID));
    return id;
}

bool IsAppWindow(HWND hwnd) {
    if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER)) return false;
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((ex & WS_EX_TOOLWINDOW) && !(ex & WS_EX_APPWINDOW)) return false;
    if (GetWindowTextLengthW(hwnd) == 0) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId()) return false;
    // Windows on other desktops are cloaked by the shell; anything else cloaked
    // (suspended UWP frames, hidden helpers) is not a real window.
    DWORD cloaked = 0;
    DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked != 0 && cloaked != DWM_CLOAKED_SHELL) return false;
    wchar_t cls[64]{};
    GetClassNameW(hwnd, cls, 64);
    return wcscmp(cls, L"Progman") != 0 && wcscmp(cls, L"WorkerW") != 0 && wcscmp(cls, L"Shell_TrayWnd") != 0;
}

void SendChord(WORD arrow_or_key, int times) {
    if (times <= 0) return;
    std::vector<INPUT> inputs;
    auto key = [&](WORD vk, bool up) {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = vk;
        in.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
        if (vk == VK_LEFT || vk == VK_RIGHT) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        inputs.push_back(in);
    };
    key(VK_CONTROL, false);
    key(VK_LWIN, false);
    for (int i = 0; i < times; ++i) {
        key(arrow_or_key, false);
        key(arrow_or_key, true);
    }
    key(VK_LWIN, true);
    key(VK_CONTROL, true);
    SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
}

} // namespace

void VirtualDesktopService::Start(ServiceThread& thread, HWND notify) {
    thread_ = &thread;
    notify_ = notify;
    thread.Post([this] {
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kDesktopsKey, 0, nullptr, 0, KEY_READ | KEY_NOTIFY, nullptr, &key_, nullptr) == ERROR_SUCCESS) {
            reg_event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            ArmRegistryWatch();
            thread_->Watch(reg_event_, [this] {
                ArmRegistryWatch();  // notifications are one-shot
                Refresh();
            });
        } else {
            loom::core::LogWarn(L"Virtual desktop registry key unavailable");
        }
        Refresh();
    });
}

void VirtualDesktopService::ArmRegistryWatch() {
    if (!key_ || !reg_event_) return;
    RegNotifyChangeKeyValue(key_, TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET, reg_event_, TRUE);
}

void VirtualDesktopService::RequestRefresh() {
    if (!thread_ || refresh_pending_.exchange(true)) return;
    thread_->Post([this] {
        refresh_pending_ = false;
        Refresh();
    });
}

void VirtualDesktopService::Refresh() {
    ids_ = ReadDesktopIds();
    DesktopsState s;
    s.count = std::max<int>(1, static_cast<int>(ids_.size()));
    if (!ids_.empty()) {
        const GUID current = ReadCurrentId();
        for (size_t i = 0; i < ids_.size(); ++i) {
            if (IsEqualGUID(ids_[i], current)) s.current = static_cast<int>(i);
        }
    }

    if (!manager_) {
        // Lives as long as the process; never released after the worker's CoUninitialize.
        CoCreateInstance(kClsidVirtualDesktopManager, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&manager_));
    }
    struct Ctx { IVirtualDesktopManager* manager; const std::vector<GUID>* ids; uint64_t mask; } ctx{manager_, &ids_, 0};
    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<Ctx*>(lp);
        if (!IsAppWindow(hwnd)) return TRUE;
        if (c->ids->empty()) {
            c->mask |= 1;  // a single desktop: any app window occupies it
            return TRUE;
        }
        GUID id{};
        if (!c->manager || FAILED(c->manager->GetWindowDesktopId(hwnd, &id))) return TRUE;
        for (size_t i = 0; i < c->ids->size() && i < 64; ++i) {
            if (IsEqualGUID((*c->ids)[i], id)) c->mask |= (1ull << i);
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    s.occupied = ctx.mask;

    if (published_ && s.count == last_.count && s.current == last_.current && s.occupied == last_.occupied) return;
    last_ = s;
    published_ = true;
    state.Publish(s, notify_);
}

void VirtualDesktopService::SwitchTo(int from, int to, int count) {
    if (to == from || to < 0) return;
    if (to >= count) {
        // Ctrl+Win+D adds a desktop at the end and switches to it.
        SendChord('D', to - count + 1);
        return;
    }
    if (to > from) SendChord(VK_RIGHT, to - from);
    else SendChord(VK_LEFT, from - to);
}

void VirtualDesktopService::Step(int direction) {
    SendChord(direction > 0 ? VK_RIGHT : VK_LEFT, 1);
}

} // namespace loom::sys
