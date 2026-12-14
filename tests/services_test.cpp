#include "loom/core/event_bus.h"
#include "loom/sys/service_thread.h"

#include <atomic>
#include <cstdio>
#include <thread>
#include <vector>

using namespace loom;

int main() {
    HWND target = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    if (!target) return 1;
    core::StateMailbox<int> box;
    for (int i = 1; i <= 50000; ++i) box.Publish(i, target);
    MSG msg{};
    int messages = 0;
    while (PeekMessageW(&msg, target, core::kWmStateDirty, core::kWmStateDirty, PM_REMOVE)) ++messages;
    if (messages != 1 || box.Consume() != 50000 || box.Consume()) return 2;
    box.Publish(42, target);
    if (!PeekMessageW(&msg, target, core::kWmStateDirty, core::kWmStateDirty, PM_REMOVE) || box.Consume() != 42) return 3;
    DestroyWindow(target);

    HANDLE ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE signal = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE received = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!ready || !signal || !received) return 4;
    sys::ServiceThread service;
    int total = 0;
    for (int pass = 0; pass < 25; ++pass) {
        int order = 0;
        service.Start();
        service.Post([&] {
            service.AtStop([&] { order = order * 10 + 1; });
            service.AtStop([&] { order = order * 10 + 2; });
            service.Watch(nullptr, [] {});
            service.Watch(signal, [&] { SetEvent(received); });
            SetEvent(ready);
        });
        if (WaitForSingleObject(ready, 3000) != WAIT_OBJECT_0) return 5;
        SetEvent(signal);
        if (WaitForSingleObject(received, 3000) != WAIT_OBJECT_0) return 6;
        std::vector<std::thread> producers;
        for (int i = 0; i < 4; ++i) producers.emplace_back([&] {
            for (int n = 0; n < 1000; ++n) service.Post([&] { ++total; });
        });
        for (auto& t : producers) t.join();
        service.Post([&] { SetEvent(ready); });
        if (WaitForSingleObject(ready, 3000) != WAIT_OBJECT_0) return 7;
        service.Stop();
        service.Stop();
        service.Post([&] { ++total; });  // stale callback after Stop
        if (order != 21 || total != 4000 * (pass + 1)) return 8;
    }
    CloseHandle(ready);
    CloseHandle(received);
    CloseHandle(signal);
    std::printf("25 worker cycles, %d tasks and 50000 coalesced updates passed\n", total);
}
