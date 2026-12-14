// Opt-in, read-only desktop test. No input injection, radio toggles or personal data in output.
#include "loom/sys/app_catalog.h"
#include "loom/sys/audio.h"
#include "loom/sys/brightness.h"
#include "loom/sys/media.h"
#include "loom/sys/network.h"
#include "loom/sys/system_info.h"
#include "loom/sys/vdesk.h"
#include "loom/sys/window_tracker.h"

#include <atomic>
#include <cstdio>
#include <future>

using namespace loom::sys;
using namespace std::chrono_literals;

static bool Cycle() {
    ServiceThread worker;
    AudioService audio;
    MediaService media;
    NetworkService network;
    ResourceService resources;
    VirtualDesktopService desktops;
    WindowTracker tracker;
    AppCatalog catalog;
    BrightnessService brightness;
    std::atomic<bool> listed = false;
    std::promise<void> barrier;
    worker.Start();
    audio.Start(worker, nullptr);
    media.Start(worker, nullptr);
    network.Start(worker, nullptr);
    resources.Start(worker, nullptr, 200);
    desktops.Start(worker, nullptr);
    tracker.Start(worker, nullptr, {}, 32);
    catalog.Start([](auto task) { task(); });
    catalog.Refresh([&](const auto& apps) { listed = !apps.empty(); });
    brightness.Start(nullptr);
    for (int i = 0; i < 1000; ++i) {
        tracker.RequestRefresh();
        desktops.RequestRefresh();
    }
    worker.Post([&] { barrier.set_value(); });
    bool ok = barrier.get_future().wait_for(15s) == std::future_status::ready;
    bool brightness_ready = false;
    for (int i = 0; i < 100 && !(listed && brightness_ready); ++i) {
        if (brightness.Consume()) brightness_ready = true;
        std::this_thread::sleep_for(50ms);
    }
    worker.Stop();
    catalog.Stop();
    brightness.Stop();
    const auto desk = desktops.state.Consume();
    const auto res = resources.state.Consume();
    const auto apps = tracker.state.Consume();
    const bool sound = audio.state.Consume().has_value();
    const bool player = media.state.Consume().has_value();
    const bool net = network.state.Consume().has_value();
    std::printf("ready=%d audio=%d media=%d network=%d resources=%d desktops=%d dock=%d catalog=%d brightness=%d\n",
                ok, sound, player, net, !!res, !!desk, !!apps, listed.load(), brightness_ready);
    return ok && sound && player && net && listed && brightness_ready && desk && desk->count > 0 && apps &&
           res && res->cpu >= 0 && res->cpu <= 1 && res->memory >= 0 && res->memory <= 1;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    for (int i = 0; i < 5; ++i) {
        if (!Cycle()) return 1;
        DWORD count = 0;
        GetProcessHandleCount(GetCurrentProcess(), &count);
        std::printf("Cycle %d, handles after cleanup: %lu\n", i + 1, count);
    }
}
