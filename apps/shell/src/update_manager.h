#pragma once

#include "loom/sys/updater.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace loom::shell {

/// Loom's automatic updates, on the shell side: checks GitHub's releases a little after start
/// and every few hours, downloads and verifies the new version in the background, and asks
/// loom-host to apply it (now, while the PC is idle, or at Loom's next start).
/// All network and disk work runs on one worker thread; callbacks run on the UI thread.
class UpdateManager {
public:
    enum class State { Idle, Checking, UpToDate, Available, Downloading, Ready, Applying, Error };

    struct Status {
        State state = State::Idle;
        std::wstring latest;      // newest version found
        std::wstring title;
        std::wstring notes;       // plain text
        std::wstring page_url;
        bool prerelease = false;
        bool skipped = false;     // `latest` is the version the user skipped
        uint64_t done = 0;        // download progress
        uint64_t total = 0;
        std::wstring error;
        ULONGLONG checked_at = 0; // GetTickCount64 of the last successful check (0: never)
    };

    UpdateManager() = default;
    ~UpdateManager();
    UpdateManager(const UpdateManager&) = delete;
    UpdateManager& operator=(const UpdateManager&) = delete;

    bool Init();
    void Configure(bool auto_update, bool auto_install, bool beta, const std::wstring& skip);

    void CheckNow();     // from the UI: shows errors and skipped versions too
    void Download();     // Available -> Downloading -> Ready
    void InstallNow();   // Ready -> loom-host applies it (Loom restarts in a few seconds)
    void Skip();         // stop offering `latest`
    void Cancel();

    [[nodiscard]] Status status() const;
    [[nodiscard]] sys::update::InstallKind kind() const noexcept { return kind_; }

    std::function<void()> on_changed;
    /// A verified update is ready (shown once per version as a notification).
    std::function<void(const std::wstring& version, bool installs_by_itself)> on_ready;
    /// The shell must exit with sys::update::kApplyExitCode now.
    std::function<void()> on_apply;
    /// The user skipped a version (save it in the settings).
    std::function<void(const std::wstring& version)> on_skip;
    /// Nothing on screen would be interrupted by a 3-second restart (no full-screen app, no media).
    std::function<bool()> quiet_now;

private:
    static constexpr UINT_PTR kTimerFirst = 1;
    static constexpr UINT_PTR kTimerPeriodic = 2;
    static constexpr UINT_PTR kTimerIdle = 3;
    static constexpr UINT_PTR kTimerRetry = 4;  // one-shot, after a failed automatic check or download

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void Post(std::function<void()> fn);
    void StartWork(bool user, bool download_only);
    void Work(bool user, bool download_only, bool auto_download, bool beta, std::wstring skip, sys::update::ReleaseInfo known);
    void SetState(const std::function<void(Status&)>& edit);
    void BecomeReady(const std::wstring& file);
    void CheckIdleInstall();

    HWND hwnd_ = nullptr;
    sys::update::InstallKind kind_ = sys::update::InstallKind::Installer;
    bool auto_update_ = true;
    bool auto_install_ = true;
    bool beta_ = false;
    std::wstring skip_;

    mutable std::mutex mutex_;
    Status status_;
    sys::update::ReleaseInfo release_;  // UI thread only
    std::wstring ready_file_;           // UI thread only
    std::wstring announced_;            // version already announced with on_ready
    std::thread worker_;
    std::atomic<bool> cancel_{false};
    std::atomic<bool> closing_{false};
    std::atomic<bool> busy_{false};
};

} // namespace loom::shell
