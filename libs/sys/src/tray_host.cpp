#include "loom/sys/tray_host.h"
#include "loom/core/activity.h"

#include "loom/core/log.h"
#include "loom/sys/taskbar.h"
#include "loom/sys/window_utils.h"

#include <shellapi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>
#include <cwctype>

namespace loom::sys {
namespace {

using Microsoft::WRL::ComPtr;

constexpr wchar_t kClass[] = L"Shell_TrayWnd";
constexpr DWORD kTraySignature = 0x34753423;
constexpr UINT kWmChanged = WM_APP + 0x51;
constexpr UINT_PTR kTimerCheck = 1;
constexpr UINT kCheckMs = 1000;  // Explorer's tray window gets in front now and then
constexpr UINT_PTR kTimerRebroadcast = 2;

// What Shell_NotifyIcon sends in WM_COPYDATA (dwData 1). Handles are 32-bit so 32- and 64-bit
// processes share the layout.
struct NotifyIconData32 {
    DWORD cbSize;
    DWORD hWnd;
    UINT uID;
    UINT uFlags;
    UINT uCallbackMessage;
    DWORD hIcon;
    WCHAR szTip[128];
    DWORD dwState;
    DWORD dwStateMask;
    WCHAR szInfo[256];
    UINT uVersion;  // union with uTimeout
    WCHAR szInfoTitle[64];
    DWORD dwInfoFlags;
    GUID guidItem;
    DWORD hBalloonIcon;
};

// Shell_NotifyIconGetRect (dwData 3).
struct IconIdentifier32 {
    DWORD dwMagic;
    DWORD dwMessage;  // 1: top-left, 2: bottom-right
    DWORD cbSize;
    DWORD hWnd;
    UINT uID;
    GUID guidItem;
};

std::wstring GuidText(const GUID& g) {
    wchar_t buf[64]{};
    StringFromGUID2(g, buf, 64);
    return buf;
}

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

std::shared_ptr<const IconPixels> PixelsFromIcon(HICON icon, int px) {
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return nullptr;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(wic->CreateBitmapFromHICON(icon, &bitmap)) || FAILED(wic->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(bitmap.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom))) {
        return nullptr;
    }
    UINT w = 0, h = 0;
    converter->GetSize(&w, &h);
    if (w == 0 || h == 0) return nullptr;
    ComPtr<IWICBitmapSource> source = converter;
    ComPtr<IWICBitmapScaler> scaler;
    const UINT target = static_cast<UINT>(std::max(1, px));
    if (w != target || h != target) {
        if (SUCCEEDED(wic->CreateBitmapScaler(&scaler)) &&
            SUCCEEDED(scaler->Initialize(converter.Get(), target, target, WICBitmapInterpolationModeHighQualityCubic))) {
            source = scaler;
            w = h = target;
        }
    }
    auto out = std::make_shared<IconPixels>();
    out->width = static_cast<int>(w);
    out->height = static_cast<int>(h);
    out->color.resize(static_cast<size_t>(w) * h * 4);
    if (FAILED(source->CopyPixels(nullptr, w * 4, static_cast<UINT>(out->color.size()), out->color.data()))) return nullptr;
    // ii's tray: Desaturate { desaturation: 0.8 } (premultiplied values stay valid).
    out->mono = out->color;
    for (size_t i = 0; i + 3 < out->mono.size(); i += 4) {
        const float b = out->mono[i], g = out->mono[i + 1], r = out->mono[i + 2];
        const float lum = 0.299f * r + 0.587f * g + 0.114f * b;
        out->mono[i] = static_cast<uint8_t>(b * 0.2f + lum * 0.8f);
        out->mono[i + 1] = static_cast<uint8_t>(g * 0.2f + lum * 0.8f);
        out->mono[i + 2] = static_cast<uint8_t>(r * 0.2f + lum * 0.8f);
    }
    return out;
}

/// Explorer's own volume, network and power icons: Loom's bar already shows those.
bool IsDuplicateSystemIcon(const std::wstring& ident) {
    static const wchar_t* const kGuids[] = {L"{7820AE73-23E3-4229-82C1-E41CB67D5B9C}", L"{7820AE74-23E3-4229-82C1-E41CB67D5B9C}",
                                            L"{7820AE75-23E3-4229-82C1-E41CB67D5B9C}"};
    if (!ident.starts_with(L"explorer.exe")) return false;
    for (const wchar_t* g : kGuids) {
        if (ident.size() > 12 && _wcsicmp(ident.c_str() + 12, g) == 0) return true;
    }
    return false;
}

TrayHost* g_tray = nullptr;  // the one live notification area (for the WinEvent callback)
int g_yield_depth = 0;       // > 0 while Loom is calling SHAppBarMessage directly against Explorer

UINT TaskbarCreatedMessage() {
    static const UINT msg = RegisterWindowMessageW(L"TaskbarCreated");
    return msg;
}

} // namespace

TrayHost::~TrayHost() {
    Stop();
}

bool TrayHost::Start(int icon_px, std::function<void()> on_change) {
    if (hwnd_) return true;
    icon_px_ = icon_px;
    on_change_ = std::move(on_change);
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = &TrayHost::WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    // Same place as Explorer's (hidden) taskbar: some apps read the tray window's rectangle.
    RECT r{0, 0, 0, 0};
    if (HWND explorer = FindExplorerTrayWindow()) GetWindowRect(explorer, &r);
    hwnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kClass, L"", WS_POPUP, r.left, r.top, r.right - r.left, r.bottom - r.top,
                            nullptr, nullptr, wc.hInstance, this);
    if (!hwnd_) {
        loom::core::LogError(L"Tray: could not create the notification-area window");
        return false;
    }
    // As Explorer's: apps at a lower integrity level can still reach the notification area.
    ChangeWindowMessageFilterEx(hwnd_, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
    g_tray = this;
    KeepOnTop();
    HookExplorer();
    SetTimer(hwnd_, kTimerCheck, kCheckMs, nullptr);
    // Ask every app to add its icons again, now to Loom (as after an Explorer restart). Once
    // more a little later: Explorer reshuffles its windows as Loom starts, and an answer sent in
    // that moment goes to Explorer.
    Broadcast();
    SetTimer(hwnd_, kTimerRebroadcast, 3000, nullptr);
    loom::core::LogInfo(L"Tray: Loom's notification area is active");
    return true;
}

void TrayHost::Stop() {
    if (!hwnd_) return;
    UnhookExplorer();
    if (g_tray == this) g_tray = nullptr;
    KillTimer(hwnd_, kTimerCheck);
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
    for (Entry& e : entries_) {
        if (e.hicon) DestroyIcon(e.hicon);
    }
    entries_.clear();
    // Explorer already has every icon (all was forwarded); the broadcast is a safety net.
    SendNotifyMessageW(HWND_BROADCAST, TaskbarCreatedMessage(), 0, 0);
    loom::core::LogInfo(L"Tray: notification area handed back to Explorer");
}

std::vector<TrayItem> TrayHost::Items() const {
    std::vector<TrayItem> out;
    for (const Entry& e : entries_) {
        if (e.hidden || !e.icon || IsDuplicateSystemIcon(e.ident)) continue;
        out.push_back({e.key, e.ident, e.tip, e.exe, e.icon, e.hidden});
    }
    return out;
}

TrayHost::Entry* TrayHost::Find(const std::wstring& key) {
    for (Entry& e : entries_) {
        if (e.key == key) return &e;
    }
    return nullptr;
}

void TrayHost::SetIconRect(const std::wstring& key, RECT screen) {
    if (Entry* e = Find(key)) e->rect = screen;
}

void TrayHost::Send(const std::wstring& key, Click click, POINT anchor) {
    Entry* e = Find(key);
    if (!e) return;
    if (e->owner && !IsWindow(e->owner)) {
        Prune();
        return;
    }
    if (!e->callback) {
        // Adopted from an update that never said how to reach the app. Windows Security is the
        // common one: open it as its own icon does.
        const std::wstring exe = Lower(e->exe);
        if ((click == Click::Left || click == Click::Double) && exe.ends_with(L"securityhealthsystray.exe")) {
            ShellExecuteW(nullptr, L"open", L"windowsdefender:", nullptr, nullptr, SW_SHOWNORMAL);
        }
        return;
    }
    if (!e->owner) return;
    // Let the app bring its menu or window to the front.
    if (click != Click::Hover) {
        AllowSetForegroundWindow(e->pid);
        loom::core::NoteLaunch();  // the app opens its menu or window: Loom's panels keep their hands off the focus
    }
    const HWND owner = e->owner;
    const UINT callback = e->callback, version = e->version, uid = e->uid;
    const auto post = [&](UINT mouse) {
        if (version >= 4) {
            SendNotifyMessageW(owner, callback, MAKEWPARAM(anchor.x, anchor.y), MAKELPARAM(mouse, uid));
        } else {
            SendNotifyMessageW(owner, callback, uid, mouse);
        }
    };
    switch (click) {
        case Click::Left:
            post(WM_LBUTTONDOWN);
            post(WM_LBUTTONUP);
            if (version >= 3) post(NIN_SELECT);
            break;
        case Click::Right:
            post(WM_RBUTTONDOWN);
            post(WM_RBUTTONUP);
            if (version >= 3) post(WM_CONTEXTMENU);
            break;
        case Click::Double:
            post(WM_LBUTTONDBLCLK);
            post(WM_LBUTTONUP);
            break;
        case Click::Hover:
            post(WM_MOUSEMOVE);
            break;
    }
}

TrayHost::ScopedYield::ScopedYield() {
    if (++g_yield_depth != 1 || !g_tray || !g_tray->hwnd_) return;
    const HWND explorer = FindExplorerTrayWindow();
    if (!explorer || FindWindowW(kClass, nullptr) != g_tray->hwnd_) return;
    SetWindowPos(g_tray->hwnd_, explorer, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (FindWindowW(kClass, nullptr) == g_tray->hwnd_) {
        SetWindowPos(g_tray->hwnd_, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SetWindowPos(g_tray->hwnd_, explorer, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

TrayHost::ScopedYield::~ScopedYield() {
    if (g_yield_depth > 0 && --g_yield_depth == 0 && g_tray && g_tray->hwnd_) {
        g_tray->KeepOnTop();
    }
}

bool TrayHost::KeepOnTop() {
    if (g_yield_depth > 0) return false;
    // Shell_NotifyIcon talks to the first "Shell_TrayWnd" in z-order: stay above Explorer's.
    if (hwnd_ && FindWindowW(kClass, nullptr) != hwnd_) {
        SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return true;
    }
    return false;
}

void TrayHost::HookExplorer() {
    UnhookExplorer();
    DWORD pid = 0;
    GetWindowThreadProcessId(FindExplorerTrayWindow(), &pid);
    if (!pid) return;
    explorer_hook_ = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_REORDER, nullptr, &TrayHost::OnExplorerEvent, pid, 0,
                                     WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
}

void TrayHost::UnhookExplorer() {
    if (explorer_hook_) UnhookWinEvent(explorer_hook_);
    explorer_hook_ = nullptr;
}

void CALLBACK TrayHost::OnExplorerEvent(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG id_object, LONG, DWORD, DWORD) {
    if (!g_tray || id_object != OBJID_WINDOW || !hwnd) return;
    if (event != EVENT_OBJECT_REORDER && GetAncestor(hwnd, GA_ROOT) != hwnd) return;  // top-level windows only
    g_tray->KeepOnTop();
}

void TrayHost::Broadcast() {
    own_broadcast_at_ = GetTickCount64();
    SendNotifyMessageW(HWND_BROADCAST, TaskbarCreatedMessage(), 0, 0);
}

void TrayHost::Prune() {
    const size_t before = entries_.size();
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [](Entry& e) {
                                      const bool dead = e.owner && !IsWindow(e.owner);
                                      if (dead && e.hicon) DestroyIcon(e.hicon);
                                      return dead;
                                  }),
                   entries_.end());
    if (entries_.size() != before) Changed();
}

void TrayHost::Changed() {
    if (change_posted_ || !hwnd_) return;
    change_posted_ = true;
    PostMessageW(hwnd_, kWmChanged, 0, 0);
}

LRESULT TrayHost::Forward(UINT msg, WPARAM wp, LPARAM lp) {
    const HWND explorer = FindExplorerTrayWindow();
    if (!explorer) return 0;
    // WM_COPYDATA is strictly synchronous (Win32 rejects PostMessage for it), and same-thread
    // SendMessage calls (like Loom's own SHAppBarMessage) have InSendMessage() == FALSE.
    if (msg != WM_COPYDATA && !InSendMessage()) {
        PostMessageW(explorer, msg, wp, lp);
        return 0;
    }
    DWORD_PTR result = 0;
    SendMessageTimeoutW(explorer, msg, wp, lp, SMTO_ABORTIFHUNG, 2000, &result);
    return static_cast<LRESULT>(result);
}

BOOL TrayHost::OnNotifyIcon(DWORD message, const void* data, size_t size) {
    NotifyIconData32 nid{};
    std::memcpy(&nid, data, std::min(size, sizeof(nid)));
    const size_t valid = std::min<size_t>(size, nid.cbSize ? nid.cbSize : size);
    const bool has_guid = (nid.uFlags & NIF_GUID) && valid >= offsetof(NotifyIconData32, guidItem) + sizeof(GUID);
    const HWND owner = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(nid.hWnd));
    const std::wstring key = has_guid ? GuidText(nid.guidItem)
                                      : std::to_wstring(static_cast<ULONG_PTR>(nid.hWnd)) + L":" + std::to_wstring(nid.uID);
    Entry* e = Find(key);

    const auto apply = [&](Entry& t) {
        if (nid.uFlags & NIF_MESSAGE) t.callback = nid.uCallbackMessage;
        if ((nid.uFlags & NIF_ICON) && nid.hIcon) {
            if (HICON copy = CopyIcon(reinterpret_cast<HICON>(static_cast<ULONG_PTR>(nid.hIcon)))) {
                if (t.hicon) DestroyIcon(t.hicon);
                t.hicon = copy;
                t.icon = PixelsFromIcon(copy, icon_px_);
            }
        }
        if (nid.uFlags & NIF_TIP) t.tip.assign(nid.szTip, wcsnlen(nid.szTip, 128));
        if ((nid.uFlags & NIF_STATE) && (nid.dwStateMask & NIS_HIDDEN)) t.hidden = (nid.dwState & NIS_HIDDEN) != 0;
    };

    const auto adopt = [&]() {
        Entry fresh;
        fresh.key = key;
        fresh.owner = owner;
        fresh.uid = nid.uID;
        fresh.has_guid = has_guid;
        fresh.guid = nid.guidItem;
        if (owner) GetWindowThreadProcessId(owner, &fresh.pid);
        fresh.exe = fresh.pid ? ImagePathOf(fresh.pid) : std::wstring();
        const size_t slash = fresh.exe.find_last_of(L"\\/");
        const std::wstring exe_name = Lower(slash == std::wstring::npos ? fresh.exe : fresh.exe.substr(slash + 1));
        fresh.ident = exe_name + (has_guid ? GuidText(nid.guidItem) : L"#" + std::to_wstring(nid.uID));
        apply(fresh);
        loom::core::LogInfo(L"Tray: icon " + fresh.ident + (fresh.hidden ? L" (hidden)" : L"") + (fresh.icon ? L"" : L" (no image yet)"));
        entries_.push_back(std::move(fresh));
        Changed();
    };

    switch (message) {
        case NIM_ADD:
            if (e) apply(*e);
            else adopt();
            Changed();
            return TRUE;
        case NIM_MODIFY:
            if (e) {
                apply(*e);
                Changed();
                return TRUE;
            }
            // An icon added before Loom started whose app ignored "TaskbarCreated" (Windows
            // Security, some Rust/Electron apps): take it from its next update. The version was
            // never announced to Loom; NIF_SHOWTIP and GUIDs only exist in version 4.
            if ((nid.uFlags & NIF_ICON) && nid.hIcon && owner && IsWindow(owner)) {
                adopt();
                entries_.back().version = (nid.uFlags & (NIF_SHOWTIP | NIF_GUID)) ? NOTIFYICON_VERSION_4 : 0;
                return TRUE;
            }
            return FALSE;
        case NIM_DELETE: {
            if (!e) return FALSE;
            if (e->hicon) DestroyIcon(e->hicon);
            entries_.erase(entries_.begin() + (e - entries_.data()));
            Changed();
            return TRUE;
        }
        case NIM_SETVERSION:
            if (e) e->version = nid.uVersion;
            return TRUE;
        case NIM_SETFOCUS:
            return TRUE;
        default:
            return FALSE;
    }
}

LRESULT TrayHost::OnCopyData(WPARAM wp, const COPYDATASTRUCT* cds) {
    if (cds && cds->dwData == 1 && cds->cbData >= 8 && cds->lpData) {
        const auto* header = static_cast<const DWORD*>(cds->lpData);
        if (header[0] == kTraySignature) {
            const BOOL ours = OnNotifyIcon(header[1], static_cast<const BYTE*>(cds->lpData) + 8, cds->cbData - 8);
            Forward(WM_COPYDATA, wp, reinterpret_cast<LPARAM>(cds));  // keep Explorer's area complete
            return ours;
        }
    }
    if (cds && cds->dwData == 3 && cds->cbData >= sizeof(IconIdentifier32) && cds->lpData) {
        IconIdentifier32 id{};
        std::memcpy(&id, cds->lpData, sizeof(id));
        if (id.dwMagic == kTraySignature) {
            const bool by_guid = id.guidItem != GUID{};
            for (const Entry& e : entries_) {
                const bool match = by_guid ? (e.has_guid && e.guid == id.guidItem)
                                           : (e.owner == reinterpret_cast<HWND>(static_cast<ULONG_PTR>(id.hWnd)) && e.uid == id.uID);
                if (!match || e.rect.right <= e.rect.left) continue;
                return id.dwMessage == 1 ? MAKELONG(e.rect.left, e.rect.top) : MAKELONG(e.rect.right, e.rect.bottom);
            }
        }
    }
    // App-bar messages (dwData 0) and anything else: Explorer answers.
    return Forward(WM_COPYDATA, wp, reinterpret_cast<LPARAM>(cds));
}

LRESULT CALLBACK TrayHost::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    auto* self = reinterpret_cast<TrayHost*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    if (msg == TaskbarCreatedMessage()) {
        // Explorer restarted (not Loom's own broadcast): its new tray window may sit above
        // Loom's and apps re-add their icons there. Move back in front and ask again.
        if (GetTickCount64() - self->own_broadcast_at_ > 3000) {
            self->KeepOnTop();
            self->HookExplorer();  // a new Explorer process
            SetTimer(hwnd, kTimerRebroadcast, 2000, nullptr);
        }
        return 0;
    }
    switch (msg) {
        case WM_COPYDATA:
            return self->OnCopyData(wp, reinterpret_cast<const COPYDATASTRUCT*>(lp));
        case kWmChanged:
            self->change_posted_ = false;
            if (self->on_change_) self->on_change_();
            return 0;
        case WM_TIMER:
            if (wp == kTimerCheck) {
                // The hook missed a change and Explorer's window was in front for a while: apps
                // that added an icon meanwhile sent it there. Ask them all again (at most once a
                // minute).
                if (self->KeepOnTop()) self->rebroadcast_due_ = true;
                if (self->rebroadcast_due_ && GetTickCount64() - self->own_broadcast_at_ > 60000) {
                    self->rebroadcast_due_ = false;
                    self->Broadcast();
                }
                if (++self->check_ticks_ % 10 == 0) self->Prune();
            } else if (wp == kTimerRebroadcast) {
                KillTimer(hwnd, kTimerRebroadcast);
                self->KeepOnTop();
                self->Broadcast();
            }
            return 0;
        case WM_CLOSE:
        case WM_ENDSESSION:
        case WM_QUERYENDSESSION:
            return msg == WM_QUERYENDSESSION ? TRUE : 0;  // not ours to close
        default:
            break;
    }
    // Private taskbar messages and commands that apps send to "Shell_TrayWnd": Explorer's.
    if ((msg >= WM_USER && msg < WM_APP) || msg == WM_COMMAND) return self->Forward(msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace loom::sys
