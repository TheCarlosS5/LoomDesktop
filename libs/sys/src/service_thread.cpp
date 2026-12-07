#include "loom/sys/service_thread.h"
#include "loom/core/log.h"

#include <objbase.h>

namespace loom::sys {

ServiceThread::~ServiceThread() {
    Stop();
}

void ServiceThread::Start() {
    if (thread_.joinable()) return;
    wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    stop_ = false;
    thread_ = std::thread([this] { Run(); });
}

void ServiceThread::Stop() {
    if (!thread_.joinable()) return;
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
    }
    SetEvent(wake_);
    thread_.join();
    CloseHandle(wake_);
    wake_ = nullptr;
}

void ServiceThread::Post(std::function<void()> task) {
    {
        std::lock_guard lock(mutex_);
        if (stop_) return;  // late callbacks during shutdown are dropped
        tasks_.push_back(std::move(task));
    }
    if (wake_) SetEvent(wake_);
}

void ServiceThread::Watch(HANDLE handle, std::function<void()> on_signal) {
    // Worker-thread only: handles_/handlers_ are touched by Run() alone.
    handles_.push_back(handle);
    handlers_.push_back(std::move(on_signal));
}

void ServiceThread::AtStop(std::function<void()> cleanup) {
    stop_hooks_.push_back(std::move(cleanup));
}

void ServiceThread::Run() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    SetThreadDescription(GetCurrentThread(), L"loom-services");

    for (;;) {
        std::vector<HANDLE> waits;
        waits.reserve(handles_.size() + 1);
        waits.push_back(wake_);
        waits.insert(waits.end(), handles_.begin(), handles_.end());

        const DWORD r = WaitForMultipleObjects(static_cast<DWORD>(waits.size()), waits.data(), FALSE, INFINITE);

        if (r == WAIT_OBJECT_0) {
            std::vector<std::function<void()>> batch;
            bool stop = false;
            {
                std::lock_guard lock(mutex_);
                batch.swap(tasks_);
                stop = stop_;
            }
            if (stop) break;
            for (auto& task : batch) {
                try {
                    task();
                } catch (...) {
                    loom::core::LogError(L"Service task threw; continuing");
                }
            }
        } else if (r > WAIT_OBJECT_0 && r < WAIT_OBJECT_0 + waits.size()) {
            const size_t index = r - WAIT_OBJECT_0 - 1;
            try {
                handlers_[index]();
            } catch (...) {
                loom::core::LogError(L"Service watcher threw; continuing");
            }
        } else if (r == WAIT_FAILED) {
            loom::core::LogError(L"Service thread wait failed");
            Sleep(100);
        }
    }

    for (auto it = stop_hooks_.rbegin(); it != stop_hooks_.rend(); ++it) {
        try {
            (*it)();
        } catch (...) {
            loom::core::LogError(L"Service cleanup threw; continuing");
        }
    }
    stop_hooks_.clear();
    CoUninitialize();
}

} // namespace loom::sys
