#pragma once

#include <windows.h>

#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace loom::sys {

/// A COM MTA worker that sleeps in WaitForMultipleObjects until a task is posted or a
/// watched handle (registry change, event) is signaled. Keeps blocking and cross-process
/// COM work off the UI thread.
class ServiceThread {
public:
    ServiceThread() = default;
    ~ServiceThread();

    ServiceThread(const ServiceThread&) = delete;
    ServiceThread& operator=(const ServiceThread&) = delete;

    void Start();
    void Stop();

    /// Runs `task` on the worker thread, in posting order.
    void Post(std::function<void()> task);

    /// Calls `on_signal` on the worker each time `handle` is signaled (auto-reset events
    /// or handles the callback re-arms). Call from the worker thread (e.g. inside Post).
    void Watch(HANDLE handle, std::function<void()> on_signal);

private:
    void Run();

    std::thread thread_;
    HANDLE wake_ = nullptr;
    bool stop_ = false;
    std::mutex mutex_;
    std::vector<std::function<void()>> tasks_;
    std::vector<HANDLE> handles_;
    std::vector<std::function<void()>> handlers_;
};

} // namespace loom::sys
