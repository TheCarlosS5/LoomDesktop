// Real Win32 windows on a private, non-input desktop. Never switch the user's desktop,
// inject keys or activate a user application. The second process supplies foreign HWNDs.
#include "alt_tab.h"
#include "loom/sys/start_blocker.h"

#include <cstdio>
#include <set>
#include <memory>
#include <string>

using namespace loom;
using Hook = sys::StartBlocker;

namespace {
constexpr int kCount = 24;

int Fixtures(const wchar_t* ready_name) {
    HWND first = nullptr;
    for (int i = 0; i < kCount; ++i) {
        const bool owned = i == kCount - 1;
        HWND w = CreateWindowExW(owned ? WS_EX_APPWINDOW : 0, L"STATIC", L"Loom fixture",
                                 WS_OVERLAPPEDWINDOW, 0, 0, 200, 100, owned ? first : nullptr,
                                 nullptr, nullptr, nullptr);
        if (!w) return 2;
        if (!i) first = w;
        ShowWindow(w, i == 3 ? SW_SHOWMINNOACTIVE : SW_SHOWNOACTIVATE);
    }
    HWND tool = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"Tool", WS_POPUP, 0, 0, 50, 50,
                                nullptr, nullptr, nullptr, nullptr);
    if (!tool) return 2;
    ShowWindow(tool, SW_SHOWNOACTIVATE);
    HANDLE ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, ready_name);
    const auto watchdog = SetTimer(nullptr, 0, 120000, nullptr);
    if (!ready || !watchdog) return 2;
    SetEvent(ready);
    CloseHandle(ready);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_TIMER && !msg.hwnd && msg.wParam == watchdog) break;
        DispatchMessageW(&msg);
    }
    return 0;
}
} // namespace

namespace loom::shell {
struct AltTabStress {
    static int Run() {
        using Window = m3e::DCompWindow;
        std::weak_ptr<int> captured;
        HWND stale = nullptr;
        {
            AltTabSwitcher temporary;
            if (!temporary.Init({})) return 3;
            stale = temporary.Hwnd();
            auto payload = std::make_shared<int>(0);
            captured = payload;
            for (int i = 0; i < 1000; ++i)
                if (!Window::PostUiTask(stale, [payload] { ++*payload; })) return 21;
        }
        if (!captured.expired() || Window::PostUiTask(stale, [] {})) return 22;
        AltTabSwitcher sw;
        if (!sw.Init({})) return 3;
        auto send = [&](UINT msg, unsigned seq, bool reverse = false) {
            SendMessageW(sw.Hwnd(), msg, seq, reverse);
        };
        send(Hook::kWmAltTabOpen, 1);
        std::printf("Windows: %zu of %d\n", sw.entries_.size(), kCount);
        if (sw.entries_.size() != kCount) return 4;
        send(Hook::kWmAltTabCancel, 1);
        send(Hook::kWmAltTabStep, 1);
        if (sw.IsOpen()) return 5;

        DWORD baseline = 0;
        int steps = 0;
        int thumbnails = 0;
        for (unsigned seq = 2; seq <= 201; ++seq) {
            const bool reverse = seq % 2 == 0;
            m3e::SetUiScale(seq % 3 == 0 ? 2.5f : 1.0f);
            send(Hook::kWmAltTabOpen, seq, reverse);
            send(Hook::kWmAltTabStep, seq - 1);
            send(Hook::kWmAltTabCancel, seq - 1);
            send(Hook::kWmAltTabCommit, seq - 1);
            if (!sw.IsOpen() || sw.active_seq_ != seq || sw.entries_.size() != kCount) return 6;
            std::set<HWND> visited;
            const int start = sw.selected_;
            for (int i = 0; i < kCount; ++i) {
                const int index = (start + (reverse ? -i : i) + kCount) % kCount;
                if (sw.selected_ != index) return 7;
                const auto& e = sw.entries_[index];
                if (!visited.insert(e.hwnd).second || e.title != L"Loom fixture") return 8;
                if (sw.HitCard((e.card.left + e.card.right) / 2, (e.card.top + e.card.bottom) / 2) != index) return 9;
                if (sw.end_ - sw.first_ > 10 || index < sw.first_ || index >= sw.end_) return 13;
                for (int j = 0; j < kCount; ++j) {
                    if (sw.entries_[j].thumb && (j < sw.first_ || j >= sw.end_)) return 14;
                }
                if (e.thumb) ++thumbnails;
                const auto& other = sw.entries_[index == sw.first_ ? sw.end_ - 1 : sw.first_].card;
                sw.OnPointerMove(other.left + 1, other.top + 1);
                if (sw.selected_ != index) return 15;
                send(Hook::kWmAltTabStep, seq, reverse);
                ++steps;
            }
            if (sw.selected_ != start) return 10;
            send(Hook::kWmAltTabCancel, seq);
            if (sw.IsOpen() || sw.IsVisible() || !sw.entries_.empty()) return 11;
            if (seq == 21) GetProcessHandleCount(GetCurrentProcess(), &baseline);
        }
        DWORD end = 0;
        GetProcessHandleCount(GetCurrentProcess(), &end);
        std::printf("200 sessions, %d steps, handles after warmup: %lu -> %lu\n", steps, baseline, end);
        std::printf("Steps with registered DWM thumbnail: %d\n", thumbnails);
        if (!baseline || end > baseline + 16) return 12;

        // Exercise the shared frame loop and recover a missing Alt-up after the spring settles.
        // On this non-input desktop GetAsyncKeyState always reports Alt released.
        m3e::SetUiScale(1.0f);
        send(Hook::kWmAltTabOpen, 202, true);
        if (!sw.IsOpen() || sw.entries_.size() != kCount) return 19;
        HWND expected = sw.entries_.back().hwnd;
        const auto timer = SetTimer(nullptr, 0, 850, [](HWND, UINT, UINT_PTR, DWORD) { PostQuitMessage(0); });
        if (!timer) return 16;
        int order = 0;
        for (int i = 1; i <= 100; ++i) {
            if (!Window::PostUiTask(sw.Hwnd(), [&, i] { order = order == i - 1 ? i : -1; })) return 23;
        }
        Window::RunMessageLoop();
        if (order != 100) return 24;
        KillTimer(nullptr, timer);
        if (sw.IsOpen() || sw.pending_activate_ != expected) return 17;

        send(Hook::kWmAltTabOpen, 203);
        for (int i = 0; i < 13; ++i) send(Hook::kWmAltTabStep, 203);
        if (!sw.IsOpen() || sw.entries_.size() != kCount) return 20;
        expected = sw.entries_.at(sw.selected_).hwnd;
        send(Hook::kWmAltTabCommit, 203);
        if (sw.IsOpen() || sw.pending_activate_ != expected) return 18;
        return 0;
    }
};
} // namespace loom::shell

int wmain(int argc, wchar_t** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc == 3 && std::wstring(argv[1]) == L"--fixtures") return Fixtures(argv[2]);
    std::wstring name = L"LoomStress-" + std::to_wstring(GetCurrentProcessId());
    HDESK desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desktop || !SetThreadDesktop(desktop)) return 1;
    STARTUPINFOW si{sizeof(si)};
    si.lpDesktop = name.data();
    PROCESS_INFORMATION child{};
    std::wstring ready_name = name + L"-ready";
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, ready_name.c_str());
    if (!ready) return 1;
    std::wstring cmd = L"\"" + std::wstring(argv[0]) + L"\" --fixtures " + ready_name;
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &child)) return 1;
    const HANDLE wait[] = {ready, child.hProcess};
    const bool started = WaitForMultipleObjects(2, wait, FALSE, 5000) == WAIT_OBJECT_0;
    CloseHandle(ready);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const int code = started ? shell::AltTabStress::Run() : 2;
    CoUninitialize();
    PostThreadMessageW(child.dwThreadId, WM_QUIT, 0, 0);
    WaitForSingleObject(child.hProcess, 3000);
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    if (code) std::fprintf(stderr, "Alt+Tab stress failed at check %d\n", code);
    return code;
}
