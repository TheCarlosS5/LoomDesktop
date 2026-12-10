#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace loom::sys::update {

/// loom-shell exits with this code to ask loom-host to apply the downloaded update now.
constexpr int kApplyExitCode = 0x4C55;  // "LU"
/// loom-shell exits with this code to be started again by loom-host (new interface scale).
constexpr int kRestartExitCode = 0x4C52;  // "LR"

/// Semantic version ("1.7.0", "v1.7.0", "1.8.0-beta.2"). Pre-releases sort before the release.
struct Version {
    int major = 0;
    int minor = 0;
    int patch = 0;
    std::wstring pre;  // text after '-', empty for a release
    bool valid = false;
};

Version ParseVersion(std::wstring_view text);
/// <0 when a < b, 0 when equal, >0 when a > b.
int CompareVersions(const Version& a, const Version& b);
/// This build's version (CMake project version).
const wchar_t* CurrentVersionText();
Version CurrentVersion();

/// How this copy of Loom was installed: by the Inno Setup installer (unins000.exe next to the
/// exe; updated by running the new installer silently) or unzipped (files swapped in place).
enum class InstallKind { Installer, Portable };
InstallKind DetectInstallKind(const std::wstring& exe_dir);
std::wstring ExeDirectory();

struct ReleaseInfo {
    std::wstring version;     // without the leading 'v'
    std::wstring title;
    std::wstring notes;       // release body (Markdown)
    std::wstring page_url;    // html_url of the release
    bool prerelease = false;
    std::wstring asset_name;  // LoomDesktop-Setup-x.y.z.exe or LoomDesktop-Portable-x.y.z.zip
    std::wstring asset_url;
    uint64_t asset_size = 0;
    std::string sha256;       // lowercase hex: GitHub's asset digest and/or SHA256SUMS.txt
};

struct CheckResult {
    bool ok = false;      // the request worked (even if there is nothing new)
    bool newer = false;   // `release` is newer than this build
    ReleaseInfo release;
    std::wstring error;
};

/// Asks GitHub's releases API for the newest release (pre-releases too when `beta`) and picks
/// the asset this install needs. Blocking: call from a worker thread, never the UI thread.
CheckResult CheckForUpdate(bool beta, InstallKind kind, const std::atomic<bool>* cancel = nullptr);

struct DownloadResult {
    bool ok = false;
    std::wstring path;
    std::wstring error;
};

/// Streams the asset to %LOCALAPPDATA%\LoomDesktop\updates and verifies its SHA-256 (a file
/// without a published checksum is refused). Blocking; `progress` runs on the calling thread.
DownloadResult DownloadRelease(const ReleaseInfo& release, const std::function<void(uint64_t done, uint64_t total)>& progress,
                               const std::atomic<bool>* cancel = nullptr);

/// A verified download waiting to be applied (updates\pending.json).
struct Pending {
    std::wstring version;
    InstallKind kind = InstallKind::Installer;
    std::wstring file;
    std::string sha256;
    std::wstring from;  // version that downloaded it
    int attempts = 0;   // applies tried so far; given up after 3
};
bool SavePending(const Pending& pending);
std::optional<Pending> LoadPending();
void ClearPending();

/// What loom-host did with the last pending update, for the shell to tell the user once.
struct LastResult {
    std::wstring from;
    std::wstring to;
    bool ok = false;
    std::wstring error;
};
void SaveLastResult(const LastResult& result);
std::optional<LastResult> TakeLastResult();  // reads and deletes

bool FileSha256(const std::wstring& path, std::string& hex_out);
bool VerifySha256(const std::wstring& path, const std::string& expected_hex);

/// Host side. Starts the verified installer silently (per-user, no UAC); it stops Loom,
/// installs over the same folder and starts loom-host again. The caller must exit right away.
bool LaunchInstaller(const Pending& pending, std::wstring& error);
/// Host side. Unzips the verified portable package and swaps the files in `exe_dir` (running
/// executables are renamed to *.old first), rolling back on any failure.
bool ApplyPortable(const Pending& pending, const std::wstring& exe_dir, std::wstring& error);
/// Removes *.old leftovers of a portable swap and downloads that are no longer needed.
void CleanupAfterUpdate(const std::wstring& exe_dir);

/// Markdown release notes as plain text for Loom's own UI (headings, bold, links stripped).
std::wstring PlainNotes(std::wstring_view markdown, size_t max_chars);

} // namespace loom::sys::update
