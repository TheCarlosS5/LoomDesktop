#include "update_manager.h"

#include "loom/core/log.h"

#include <objbase.h>

namespace loom::shell {

namespace upd = sys::update;

namespace {

constexpr UINT kMsgRun = WM_APP + 1;
constexpr UINT kFirstCheckMs = 40 * 1000;           // let Loom settle after start
constexpr UINT kPeriodicMs = 4 * 60 * 60 * 1000;    // every 4 h (GitHub allows 60 calls/h)
constexpr UINT kIdlePollMs = 60 * 1000;
constexpr UINT kRetryMs = 10 * 60 * 1000;           // offline at boot, Wi-Fi late, GitHub hiccup
constexpr DWORD kIdleInstallMs = 20 * 60 * 1000;    // 20 min without keyboard/mouse
constexpr size_t kNotesChars = 900;

} // namespace

UpdateManager::~UpdateManager() {
    closing_ = true;
    cancel_ = true;
    if (worker_.joinable()) worker_.join();
    if (hwnd_) {
        MSG msg{};
        while (PeekMessageW(&msg, hwnd_, kMsgRun, kMsgRun, PM_REMOVE)) {
            delete reinterpret_cast<std::function<void()>*>(msg.lParam);
        }
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

bool UpdateManager::Init() {
    kind_ = upd::DetectInstallKind(upd::ExeDirectory());
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = &UpdateManager::WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"LoomDesktop.Updater";
    RegisterClassExW(&wc);
    hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    if (!hwnd_) return false;
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    // A verified update left from an earlier session (the host applies it at the next start).
    if (auto pending = upd::LoadPending()) {
        if (upd::CompareVersions(upd::ParseVersion(pending->version), upd::CurrentVersion()) > 0) {
            ready_file_ = pending->file;
            release_.version = pending->version;
            release_.sha256 = pending->sha256;
            announced_ = pending->version;
            status_.state = State::Ready;
            status_.latest = pending->version;
        }
    }
    SetTimer(hwnd_, kTimerFirst, kFirstCheckMs, nullptr);
    SetTimer(hwnd_, kTimerPeriodic, kPeriodicMs, nullptr);
    SetTimer(hwnd_, kTimerIdle, kIdlePollMs, nullptr);
    loom::core::LogInfo(std::wstring(L"Updater ready (") + upd::CurrentVersionText() + L", " +
                        (kind_ == upd::InstallKind::Installer ? L"installer" : L"portable") + L")");
    return true;
}

LRESULT CALLBACK UpdateManager::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* self = reinterpret_cast<UpdateManager*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == kMsgRun) {
        auto* fn = reinterpret_cast<std::function<void()>*>(lp);
        if (fn) {
            if (self) (*fn)();
            delete fn;
        }
        return 0;
    }
    if (msg == WM_TIMER && self) {
        if (wp == kTimerFirst || wp == kTimerRetry) KillTimer(hwnd, wp);
        if (wp == kTimerFirst || wp == kTimerPeriodic || wp == kTimerRetry) {
            const State s = self->status().state;
            if (self->auto_update_ && !self->busy_ && s != State::Ready && s != State::Applying && s != State::Downloading) {
                self->StartWork(false, false);
            }
        } else if (wp == kTimerIdle) {
            self->CheckIdleInstall();
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void UpdateManager::Post(std::function<void()> fn) {
    if (!hwnd_ || closing_) return;
    auto* heap = new std::function<void()>(std::move(fn));
    if (!PostMessageW(hwnd_, kMsgRun, 0, reinterpret_cast<LPARAM>(heap))) delete heap;
}

void UpdateManager::SetState(const std::function<void(Status&)>& edit) {
    {
        std::lock_guard lock(mutex_);
        edit(status_);
    }
    if (on_changed) on_changed();
}

UpdateManager::Status UpdateManager::status() const {
    std::lock_guard lock(mutex_);
    return status_;
}

void UpdateManager::Configure(bool auto_update, bool auto_install, bool beta, const std::wstring& skip) {
    const bool install_changed = auto_install != auto_install_;
    auto_update_ = auto_update;
    auto_install_ = auto_install;
    beta_ = beta;
    skip_ = skip;
    if (install_changed && status().state == State::Ready) {
        // Consent to install at the next start lives in pending.json.
        if (auto_install_) {
            upd::Pending p;
            p.version = release_.version;
            p.kind = kind_;
            p.file = ready_file_;
            p.sha256 = release_.sha256;
            upd::SavePending(p);
        } else {
            upd::ClearPending();
        }
    }
}

void UpdateManager::CheckNow() {
    const State s = status().state;
    if (busy_ || s == State::Applying) return;
    StartWork(true, false);
}

void UpdateManager::Download() {
    if (busy_ || status().state != State::Available || release_.asset_url.empty()) return;
    StartWork(true, true);
}

void UpdateManager::Cancel() {
    if (!busy_) return;
    cancel_ = true;
    SetState([](Status& s) {
        s.state = s.latest.empty() ? State::Idle : State::Available;
        s.done = 0;
    });
}

void UpdateManager::Skip() {
    const std::wstring v = status().latest;
    if (v.empty()) return;
    skip_ = v;
    if (on_skip) on_skip(v);
    SetState([](Status& s) { s.skipped = true; });
}

void UpdateManager::StartWork(bool user, bool download_only) {
    if (busy_.exchange(true)) return;
    if (worker_.joinable()) worker_.join();  // the previous run has finished (busy_ was false)
    cancel_ = false;
    SetState([&](Status& s) {
        s.state = download_only ? State::Downloading : State::Checking;
        s.error.clear();
        if (download_only) {
            s.done = 0;
            s.total = release_.asset_size;
        }
    });
    const bool auto_download = auto_update_;
    worker_ = std::thread([this, user, download_only, auto_download, beta = beta_, skip = skip_, known = release_] {
        const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        Work(user, download_only, auto_download, beta, skip, known);
        if (SUCCEEDED(co)) CoUninitialize();
        busy_ = false;
    });
}

void UpdateManager::Work(bool user, bool download_only, bool auto_download, bool beta, std::wstring skip,
                         upd::ReleaseInfo known) {
    upd::ReleaseInfo rel = std::move(known);
    if (!download_only) {
        upd::CheckResult r = upd::CheckForUpdate(beta, kind_, &cancel_);
        if (cancel_) return;
        if (!r.ok) {
            loom::core::LogWarn(L"Update check failed: " + r.error);
            Post([this, user, err = r.error] {
                // Not 4 h later: the PC may simply have started before its Wi-Fi.
                if (!user && hwnd_) SetTimer(hwnd_, kTimerRetry, kRetryMs, nullptr);
                SetState([&](Status& s) {
                    // Background checks fail quietly (offline, rate limit): keep what was known.
                    if (user || s.state == State::Checking) s.state = user ? State::Error : State::Idle;
                    s.error = err;
                });
            });
            return;
        }
        if (!r.newer) {
            Post([this] {
                SetState([](Status& s) {
                    s.state = State::UpToDate;
                    s.checked_at = GetTickCount64();
                    s.skipped = false;
                });
            });
            return;
        }
        rel = r.release;
        const bool skipped = !skip.empty() && rel.version == skip;
        loom::core::LogInfo(L"Update available: " + rel.version + (skipped ? L" (skipped by the user)" : L""));
        Post([this, rel, skipped] {
            release_ = rel;
            SetState([&](Status& s) {
                s.state = State::Available;
                s.latest = rel.version;
                s.title = rel.title;
                s.notes = upd::PlainNotes(rel.notes, kNotesChars);
                s.page_url = rel.page_url;
                s.prerelease = rel.prerelease;
                s.skipped = skipped;
                s.total = rel.asset_size;
                s.done = 0;
                s.checked_at = GetTickCount64();
            });
        });
        if (skipped || !auto_download) return;  // wait for the user to press "Download"
        Post([this, total = rel.asset_size] {
            SetState([&](Status& s) {
                s.state = State::Downloading;
                s.done = 0;
                s.total = total;
            });
        });
    }
    const upd::DownloadResult d = upd::DownloadRelease(rel, [this](uint64_t done, uint64_t total) {
        Post([this, done, total] {
            SetState([&](Status& s) {
                if (s.state != State::Downloading) return;
                s.done = done;
                if (total) s.total = total;
            });
        });
    }, &cancel_);
    if (cancel_) return;
    if (!d.ok) {
        loom::core::LogWarn(L"Update download failed: " + d.error);
        Post([this, err = d.error] {
            if (hwnd_) SetTimer(hwnd_, kTimerRetry, kRetryMs, nullptr);
            SetState([&](Status& s) {
                s.state = State::Error;
                s.error = err;
            });
        });
        return;
    }
    Post([this, path = d.path] { BecomeReady(path); });
}

void UpdateManager::BecomeReady(const std::wstring& file) {
    ready_file_ = file;
    if (auto_install_) {
        upd::Pending p;
        p.version = release_.version;
        p.kind = kind_;
        p.file = file;
        p.sha256 = release_.sha256;
        upd::SavePending(p);
    }
    SetState([&](Status& s) {
        s.state = State::Ready;
        s.done = s.total;
    });
    loom::core::LogInfo(L"Update " + release_.version + L" downloaded and verified");
    if (announced_ != release_.version) {
        announced_ = release_.version;
        if (on_ready) on_ready(release_.version, auto_install_);
    }
}

void UpdateManager::InstallNow() {
    if (status().state != State::Ready || ready_file_.empty()) return;
    upd::Pending p;
    p.version = release_.version;
    p.kind = kind_;
    p.file = ready_file_;
    p.sha256 = release_.sha256;
    if (!upd::SavePending(p)) {
        SetState([](Status& s) {
            s.state = State::Error;
            s.error = L"cannot write updates\\pending.json";
        });
        return;
    }
    loom::core::LogInfo(L"Installing update " + p.version);
    SetState([](Status& s) { s.state = State::Applying; });
    if (on_apply) on_apply();
}

void UpdateManager::CheckIdleInstall() {
    if (!auto_install_ || status().state != State::Ready) return;
    LASTINPUTINFO lii{sizeof(lii)};
    if (!GetLastInputInfo(&lii)) return;
    const DWORD idle = GetTickCount() - lii.dwTime;
    if (idle < kIdleInstallMs) return;
    if (quiet_now && !quiet_now()) return;
    loom::core::LogInfo(L"PC idle: installing the downloaded update");
    InstallNow();
}

} // namespace loom::shell
