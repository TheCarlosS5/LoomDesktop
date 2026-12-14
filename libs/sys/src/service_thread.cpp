#include "loom/sys/service_thread.h"
#include "loom/core/log.h"

#include <objbase.h>

namespace loom::sys {

ServiceThread::~ServiceThread() {
    Stop();
}

void ServiceThread::Start() {
    if (thread_.joinable()) return;
    std::lock_guard lock(mutex_);
    wake_ = CreateEventW(nullptr, FALSE, !tasks_.empty(), nullptr);
    if (!wake_) {
        loom::core::LogError(L"Service wake event unavailable");
        return;
    }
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
    std::lock_guard lock(mutex_);
    CloseHandle(wake_);
    wake_ = nullptr;
}

void ServiceThread::Post(std::function<void()> task) {
    std::lock_guard lock(mutex_);
    if (stop_) return;  // late callbacks during shutdown are dropped
    tasks_.push_back(std::move(task));
    if (wake_ && tasks_.size() == 1) SetEvent(wake_);
}

void ServiceThread::Watch(HANDLE handle, std::function<void()> on_signal) {
    // Worker-thread only: handles_/handlers_ are touched by Run() alone.
    if (!handle || handle == INVALID_HANDLE_VALUE || handles_.size() >= MAXIMUM_WAIT_OBJECTS - 1) {
        loom::core::LogWarn(L"Skipped invalid or excess service watcher");
        return;
    }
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
            // A failed watcher must not strand all other services or block Stop forever.
            for (size_t i = handles_.size(); i-- > 0;) {
                DWORD flags = 0;
                if (GetHandleInformation(handles_[i], &flags)) continue;
                handles_.erase(handles_.begin() + i);
                handlers_.erase(handlers_.begin() + i);
            }
            if (WaitForSingleObject(wake_, 100) == WAIT_OBJECT_0) {
                std::lock_guard lock(mutex_);
                if (stop_) break;
                SetEvent(wake_);
            }
        }
    }

    handlers_.clear();
    handles_.clear();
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
