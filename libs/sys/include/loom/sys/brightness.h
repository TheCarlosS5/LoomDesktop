#pragma once

#include "loom/core/event_bus.h"

#include <windows.h>

#include <condition_variable>
#include <mutex>
#include <memory>
#include <thread>

namespace loom::sys {

struct BrightnessState {
    bool available = false;
    float value = 0.0f;  // 0..1
};

/// Brightness of the primary display: WMI (WmiMonitorBrightness) for built-in panels,
/// DDC/CI (Monitor Configuration API) for external monitors. Driver calls can take long or
/// hang, so they run on this service's own thread, and only the newest requested value is
/// applied (a dragged slider never queues up writes).
class BrightnessService {
public:
    BrightnessService() = default;
    ~BrightnessService();
    BrightnessService(const BrightnessService&) = delete;
    BrightnessService& operator=(const BrightnessService&) = delete;

    void Start(HWND notify);
    void Stop();
    /// Re-reads the current level (e.g. when a panel opens; Fn keys change it behind us).
    void Refresh();
    void Set(float value);
    void Step(float delta);

    std::optional<BrightnessState> Consume();

private:
    struct Worker;
    std::shared_ptr<Worker> worker_;
    std::thread thread_;
};

} // namespace loom::sys
