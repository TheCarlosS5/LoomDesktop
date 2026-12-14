#include "loom/sys/updater.h"

#include "loom/core/json.h"
#include "loom/core/log.h"
#include "loom/sys/http.h"
#include "loom/sys/secrets.h"

#include "loom_version.h"

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cwctype>
#include <filesystem>
#include <mutex>
#include <limits>
#include <vector>

namespace loom::sys::update {

namespace fs = std::filesystem;
using loom::core::FromUtf8;
using loom::core::Json;
using loom::core::JsonQuote;
using loom::core::ToUtf8;

namespace {

constexpr uint64_t kMaxAssetBytes = 256ull * 1024 * 1024;

std::wstring UpdatesDir() {
    // LoomDataPath creates the parent folder of the path it returns.
    return fs::path(LoomDataPath(L"updates\\.keep")).parent_path().wstring();
}

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

bool StartsWith(std::wstring_view s, std::wstring_view prefix) { return s.substr(0, prefix.size()) == prefix; }
bool EndsWith(std::wstring_view s, std::wstring_view suffix) {
    return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}

bool IsHex64(const std::string& s) {
    return s.size() == 64 && std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

std::string LowerAscii(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// Runs one HTTP request to completion on the calling (worker) thread.
HttpResult Fetch(const std::wstring& url, const std::wstring& headers, std::function<void(std::string_view)> on_chunk,
                 const std::atomic<bool>* cancel) {
    std::mutex m;
    std::condition_variable cv;
    bool done = false;
    HttpResult result;
    HttpRequest req;
    req.url = url;
    req.headers = headers;
    auto call = HttpStart(std::move(req), std::move(on_chunk), [&](HttpResult r) {
        std::lock_guard lock(m);
        result = std::move(r);
        done = true;
        cv.notify_all();  // under the lock: the waiter cannot return before this call ends
    });
    std::unique_lock lock(m);
    bool cancel_sent = false;
    while (!done) {
        cv.wait_for(lock, std::chrono::milliseconds(200));
        if (!cancel_sent && cancel && cancel->load()) {
            call->Cancel();
            cancel_sent = true;
        }
    }
    return result;
}

const wchar_t* kApiHeaders = L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n";

class Sha256 {
public:
    Sha256() {
        if (BCryptOpenAlgorithmProvider(&alg_, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0) {
            if (BCryptCreateHash(alg_, &hash_, nullptr, 0, nullptr, 0, 0) != 0) hash_ = nullptr;
        }
    }
    ~Sha256() {
        if (hash_) BCryptDestroyHash(hash_);
        if (alg_) BCryptCloseAlgorithmProvider(alg_, 0);
    }
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;
    bool ok() const { return hash_ != nullptr; }
    void Add(const void* data, size_t size) {
        if (hash_ && size) BCryptHashData(hash_, static_cast<PUCHAR>(const_cast<void*>(data)), static_cast<ULONG>(size), 0);
    }
    std::string Hex() {
        unsigned char digest[32]{};
        if (!hash_ || BCryptFinishHash(hash_, digest, sizeof(digest), 0) != 0) return {};
        static constexpr char kHex[] = "0123456789abcdef";
        std::string out;
        for (unsigned char b : digest) {
            out += kHex[b >> 4];
            out += kHex[b & 15];
        }
        return out;
    }

private:
    BCRYPT_ALG_HANDLE alg_ = nullptr;
    BCRYPT_HASH_HANDLE hash_ = nullptr;
};

std::wstring KindName(InstallKind kind) { return kind == InstallKind::Portable ? L"portable" : L"installer"; }

bool RunAndWait(const std::wstring& exe, std::wstring command, DWORD timeout_ms, DWORD& exit_code) {
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    const DWORD wait = WaitForSingleObject(pi.hProcess, timeout_ms);
    if (wait != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 1);
    exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return wait == WAIT_OBJECT_0;
}

/// Finds the folder in an unzipped package that holds both executables.
std::optional<fs::path> PackageRoot(const fs::path& stage) {
    auto has = [](const fs::path& dir) {
        std::error_code ec;
        return fs::exists(dir / L"loom-shell.exe", ec) && fs::exists(dir / L"loom-host.exe", ec);
    };
    if (has(stage)) return stage;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(stage, ec)) {
        if (entry.is_directory(ec) && has(entry.path())) return entry.path();
    }
    return std::nullopt;
}

} // namespace

// ---------------------------------------------------------------------------- versions

Version ParseVersion(std::wstring_view text) {
    Version v;
    while (!text.empty() && std::iswspace(text.front())) text.remove_prefix(1);
    while (!text.empty() && std::iswspace(text.back())) text.remove_suffix(1);
    if (text.starts_with(L'v') || text.starts_with(L'V')) text.remove_prefix(1);
    auto digit = [](wchar_t c) { return c >= L'0' && c <= L'9'; };
    auto identifiers = [digit](std::wstring_view value) {
        bool empty = true;
        for (wchar_t c : value) {
            if (c == L'.') {
                if (empty) return false;
                empty = true;
            } else {
                if (!(digit(c) || (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'-')) return false;
                empty = false;
            }
        }
        return !empty;
    };
    if (const auto plus = text.find(L'+'); plus != text.npos) {
        if (!identifiers(text.substr(plus + 1))) return {};
        text = text.substr(0, plus);
    }
    if (const auto dash = text.find(L'-'); dash != text.npos) {
        if (!identifiers(text.substr(dash + 1))) return {};
        v.pre = text.substr(dash + 1);
        text = text.substr(0, dash);
    }
    // Preserve short versions such as 2.0, but never accept a partial parse.
    int* parts[] = {&v.major, &v.minor, &v.patch};
    for (int* part : parts) {
        if (text.empty() || !digit(text.front())) return {};
        while (!text.empty() && digit(text.front())) {
            const int n = text.front() - L'0';
            if (*part > (std::numeric_limits<int>::max() - n) / 10) return {};
            *part = *part * 10 + n;
            text.remove_prefix(1);
        }
        if (text.empty()) break;
        if (part == &v.patch || text.front() != L'.') return {};
        text.remove_prefix(1);
    }
    v.valid = true;
    return v;
}

int CompareVersions(const Version& a, const Version& b) {
    if (a.major != b.major) return a.major < b.major ? -1 : 1;
    if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
    if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;
    if (a.pre.empty() != b.pre.empty()) return a.pre.empty() ? 1 : -1;  // 1.7.0 > 1.7.0-beta
    // Dot-separated identifiers; numeric ones compare as numbers (beta.10 > beta.9).
    size_t ia = 0, ib = 0;
    while (ia < a.pre.size() || ib < b.pre.size()) {
        if (ia >= a.pre.size()) return -1;
        if (ib >= b.pre.size()) return 1;
        const size_t ea = std::min(a.pre.find(L'.', ia), a.pre.size());
        const size_t eb = std::min(b.pre.find(L'.', ib), b.pre.size());
        const std::wstring pa = a.pre.substr(ia, ea - ia), pb = b.pre.substr(ib, eb - ib);
        const bool na = !pa.empty() && std::all_of(pa.begin(), pa.end(), [](wchar_t c) { return std::iswdigit(c); });
        const bool nb = !pb.empty() && std::all_of(pb.begin(), pb.end(), [](wchar_t c) { return std::iswdigit(c); });
        if (na && nb) {
            const auto x = std::wstring_view(pa).substr(std::min(pa.find_first_not_of(L'0'), pa.size()));
            const auto y = std::wstring_view(pb).substr(std::min(pb.find_first_not_of(L'0'), pb.size()));
            if (x.size() != y.size()) return x.size() < y.size() ? -1 : 1;
            if (x != y) return x < y ? -1 : 1;
        } else if (na != nb) {
            return na ? -1 : 1;  // numeric identifiers sort first (semver)
        } else if (pa != pb) {
            return pa < pb ? -1 : 1;
        }
        ia = ea + 1;
        ib = eb + 1;
    }
    return 0;
}

const wchar_t* CurrentVersionText() { return LOOM_VERSION_WSTRING; }
Version CurrentVersion() { return ParseVersion(LOOM_VERSION_WSTRING); }

std::wstring ExeDirectory() {
    wchar_t path[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    return fs::path(path).parent_path().wstring();
}

InstallKind DetectInstallKind(const std::wstring& exe_dir) {
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::path(exe_dir), ec)) {
        const std::wstring name = Lower(entry.path().filename().wstring());
        if (StartsWith(name, L"unins") && EndsWith(name, L".exe")) return InstallKind::Installer;
    }
    return InstallKind::Portable;
}

// ---------------------------------------------------------------------------- check

namespace {

bool ParseRelease(const Json& r, InstallKind kind, ReleaseInfo& out) {
    if (!r.IsObject() || r["draft"].boolean(false)) return false;
    const Version v = ParseVersion(r["tag_name"].wstr());
    if (!v.valid) return false;
    out = ReleaseInfo{};
    std::wstring tag = r["tag_name"].wstr();
    out.version = (!tag.empty() && (tag[0] == L'v' || tag[0] == L'V')) ? tag.substr(1) : tag;
    out.title = r["name"].wstr();
    out.notes = r["body"].wstr();
    out.page_url = r["html_url"].wstr();
    out.prerelease = r["prerelease"].boolean(false);
    const std::wstring prefix = kind == InstallKind::Portable ? L"loomdesktop-portable-" : L"loomdesktop-setup-";
    const std::wstring suffix = kind == InstallKind::Portable ? L".zip" : L".exe";
    const std::wstring allowed = L"https://github.com/" + std::wstring(LOOM_REPO_SLUG) + L"/releases/download/";
    for (const Json& a : r["assets"].items()) {
        const std::wstring name = a["name"].wstr();
        const std::wstring lname = Lower(name);
        const std::wstring url = a["browser_download_url"].wstr();
        if (StartsWith(lname, prefix) && EndsWith(lname, suffix) && StartsWith(url, allowed)) {
            out.asset_name = name;
            out.asset_url = url;
            out.asset_size = static_cast<uint64_t>(a["size"].num(0));
            const std::string digest = LowerAscii(a["digest"].str());
            if (digest.rfind("sha256:", 0) == 0 && IsHex64(digest.substr(7))) out.sha256 = digest.substr(7);
        }
    }
    return !out.asset_url.empty();
}

/// SHA256SUMS.txt ("<hex>  <file>" per line) of the same release.
std::string ChecksumFromSums(const Json& r, const std::wstring& asset_name, const std::atomic<bool>* cancel) {
    const std::wstring allowed = L"https://github.com/" + std::wstring(LOOM_REPO_SLUG) + L"/releases/download/";
    for (const Json& a : r["assets"].items()) {
        if (Lower(a["name"].wstr()) != L"sha256sums.txt") continue;
        const std::wstring url = a["browser_download_url"].wstr();
        if (!StartsWith(url, allowed)) return {};
        const HttpResult res = Fetch(url, L"", nullptr, cancel);
        if (res.status != 200) return {};
        const std::string target = ToUtf8(asset_name);
        size_t pos = 0;
        while (pos < res.body.size()) {
            size_t end = res.body.find('\n', pos);
            if (end == std::string::npos) end = res.body.size();
            std::string line = res.body.substr(pos, end - pos);
            pos = end + 1;
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (line.size() < 66) continue;
            std::string hex = LowerAscii(line.substr(0, 64));
            std::string name = line.substr(64);
            while (!name.empty() && (name.front() == ' ' || name.front() == '*' || name.front() == '\t')) name.erase(0, 1);
            if (IsHex64(hex) && name == target) return hex;
        }
    }
    return {};
}

} // namespace

CheckResult CheckForUpdate(bool beta, InstallKind kind, const std::atomic<bool>* cancel) {
    CheckResult out;
    const std::wstring base = L"https://api.github.com/repos/" + std::wstring(LOOM_REPO_SLUG) + L"/releases";
    const HttpResult res = Fetch(beta ? base + L"?per_page=15" : base + L"/latest", kApiHeaders, nullptr, cancel);
    if (res.cancelled) {
        out.error = L"cancelled";
        return out;
    }
    if (res.status == 404) {  // no published release yet
        out.ok = true;
        return out;
    }
    if (res.status == 403 || res.status == 429) {
        out.error = L"GitHub rate limit; Loom will try again later";
        return out;
    }
    if (res.status != 200) {
        out.error = res.error.empty() ? L"HTTP " + std::to_wstring(res.status) : res.error;
        return out;
    }
    const Json root = Json::Parse(res.body);
    const Json* best_json = nullptr;
    ReleaseInfo best;
    Version best_v;
    auto consider = [&](const Json& r) {
        ReleaseInfo info;
        if (!ParseRelease(r, kind, info)) return;
        if (!beta && info.prerelease) return;
        const Version v = ParseVersion(info.version);
        if (!best_json || CompareVersions(v, best_v) > 0) {
            best_json = &r;
            best = std::move(info);
            best_v = v;
        }
    };
    if (root.IsArray()) {
        for (const Json& r : root.items()) consider(r);
    } else {
        consider(root);
    }
    out.ok = true;
    if (!best_json) return out;
    out.newer = CompareVersions(best_v, CurrentVersion()) > 0;
    if (!out.newer) {
        out.release = std::move(best);
        return out;
    }
    // Two sources for the checksum: they must agree when both exist.
    const std::string sums = ChecksumFromSums(*best_json, best.asset_name, cancel);
    if (!sums.empty() && !best.sha256.empty() && sums != best.sha256) {
        out.ok = false;
        out.newer = false;
        out.error = L"checksum mismatch between GitHub and SHA256SUMS.txt";
        return out;
    }
    if (best.sha256.empty()) best.sha256 = sums;
    out.release = std::move(best);
    return out;
}

// ---------------------------------------------------------------------------- download

bool FileSha256(const std::wstring& path, std::string& hex_out) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    Sha256 sha;
    std::vector<char> buf(256 * 1024);
    bool ok = sha.ok();
    for (;;) {
        DWORD read = 0;
        if (!ReadFile(file, buf.data(), static_cast<DWORD>(buf.size()), &read, nullptr)) {
            ok = false;
            break;
        }
        if (read == 0) break;
        sha.Add(buf.data(), read);
    }
    CloseHandle(file);
    if (!ok) return false;
    hex_out = sha.Hex();
    return !hex_out.empty();
}

bool VerifySha256(const std::wstring& path, const std::string& expected_hex) {
    if (!IsHex64(expected_hex)) return false;
    std::string hex;
    return FileSha256(path, hex) && hex == expected_hex;
}

DownloadResult DownloadRelease(const ReleaseInfo& release, const std::function<void(uint64_t, uint64_t)>& progress,
                               const std::atomic<bool>* cancel) {
    DownloadResult out;
    if (!IsHex64(release.sha256)) {
        out.error = L"the release has no SHA-256 checksum; not downloading it";
        return out;
    }
    if (release.asset_name.empty() || release.asset_name.find_first_of(L"\\/:") != std::wstring::npos) {
        out.error = L"invalid asset name";
        return out;
    }
    const std::wstring dir = UpdatesDir();
    const std::wstring final_path = dir + L"\\" + release.asset_name;
    if (VerifySha256(final_path, release.sha256)) {  // already here from an earlier run
        out.ok = true;
        out.path = final_path;
        return out;
    }
    const std::wstring part = final_path + L".part";
    HANDLE file = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        out.error = L"cannot write " + part;
        return out;
    }
    Sha256 sha;
    uint64_t done = 0;
    bool write_failed = false;
    auto last_report = std::chrono::steady_clock::now() - std::chrono::seconds(1);
    const HttpResult res = Fetch(release.asset_url, L"", [&](std::string_view chunk) {
        if (write_failed) return;
        DWORD written = 0;
        if (done + chunk.size() > kMaxAssetBytes ||
            !WriteFile(file, chunk.data(), static_cast<DWORD>(chunk.size()), &written, nullptr) || written != chunk.size()) {
            write_failed = true;
            return;
        }
        sha.Add(chunk.data(), chunk.size());
        done += chunk.size();
        const auto now = std::chrono::steady_clock::now();
        if (progress && now - last_report > std::chrono::milliseconds(120)) {
            last_report = now;
            progress(done, release.asset_size);
        }
    }, cancel);
    CloseHandle(file);
    const std::string hex = sha.Hex();
    auto fail = [&](std::wstring why) {
        DeleteFileW(part.c_str());
        out.error = std::move(why);
        return out;
    };
    if (res.cancelled) return fail(L"cancelled");
    if (write_failed) return fail(L"could not write the download (disk full?)");
    if (res.status != 200) return fail(res.error.empty() ? L"HTTP " + std::to_wstring(res.status) : res.error);
    if (!res.error.empty()) return fail(res.error);
    if (release.asset_size && done != release.asset_size) return fail(L"incomplete download");
    if (hex != release.sha256) return fail(L"SHA-256 does not match the published checksum");
    if (!MoveFileExW(part.c_str(), final_path.c_str(), MOVEFILE_REPLACE_EXISTING)) return fail(L"cannot finish the download");
    if (progress) progress(done, done);
    out.ok = true;
    out.path = final_path;
    return out;
}

// ---------------------------------------------------------------------------- state files

bool SavePending(const Pending& p) {
    std::string json = "{\"version\":" + JsonQuote(p.version) + ",\"kind\":" + JsonQuote(KindName(p.kind)) +
                       ",\"file\":" + JsonQuote(p.file) + ",\"sha256\":" + JsonQuote(std::string_view(p.sha256)) +
                       ",\"from\":" + JsonQuote(p.from.empty() ? std::wstring_view(CurrentVersionText()) : std::wstring_view(p.from)) +
                       ",\"attempts\":" + std::to_string(p.attempts) + "}";
    return WriteTextFile(LoomDataPath(L"updates\\pending.json"), FromUtf8(json));
}

std::optional<Pending> LoadPending() {
    const std::wstring text = ReadTextFile(LoomDataPath(L"updates\\pending.json"));
    if (text.empty()) return std::nullopt;
    const Json j = Json::Parse(ToUtf8(text));
    Pending p;
    p.version = j["version"].wstr();
    p.kind = j["kind"].str() == "portable" ? InstallKind::Portable : InstallKind::Installer;
    p.file = j["file"].wstr();
    p.sha256 = LowerAscii(j["sha256"].str());
    p.from = j["from"].wstr();
    p.attempts = static_cast<int>(j["attempts"].num(0));
    if (!ParseVersion(p.version).valid || p.file.empty() || !IsHex64(p.sha256)) return std::nullopt;
    return p;
}

void ClearPending() { DeleteFileW(LoomDataPath(L"updates\\pending.json").c_str()); }

void SaveLastResult(const LastResult& r) {
    const std::string json = "{\"from\":" + JsonQuote(r.from) + ",\"to\":" + JsonQuote(r.to) + ",\"ok\":" + (r.ok ? "true" : "false") +
                             ",\"error\":" + JsonQuote(r.error) + "}";
    WriteTextFile(LoomDataPath(L"updates\\result.json"), FromUtf8(json));
}

std::optional<LastResult> TakeLastResult() {
    const std::wstring path = LoomDataPath(L"updates\\result.json");
    const std::wstring text = ReadTextFile(path);
    if (text.empty()) return std::nullopt;
    DeleteFileW(path.c_str());
    const Json j = Json::Parse(ToUtf8(text));
    LastResult r;
    r.from = j["from"].wstr();
    r.to = j["to"].wstr();
    r.ok = j["ok"].boolean(false);
    r.error = j["error"].wstr();
    if (r.to.empty()) return std::nullopt;
    return r;
}

// ---------------------------------------------------------------------------- apply (loom-host)

bool LaunchInstaller(const Pending& p, std::wstring& error) {
    if (!VerifySha256(p.file, p.sha256)) {
        error = L"the downloaded installer failed verification";
        return false;
    }
    const std::wstring log = UpdatesDir() + L"\\install.log";
    // Per-user Inno Setup install: no UAC. /LOOMUPDATE=1 makes it start loom-host when done.
    std::wstring command = L"\"" + p.file + L"\" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /NOCANCEL /LOOMUPDATE=1 /LOG=\"" + log + L"\"";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    // Break away from any job (the installer must outlive the process that started it).
    BOOL started = CreateProcessW(p.file.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_BREAKAWAY_FROM_JOB, nullptr,
                                  nullptr, &si, &pi);
    if (!started) started = CreateProcessW(p.file.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
    if (!started) {
        error = L"could not start the installer (error " + std::to_wstring(GetLastError()) + L")";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

bool ApplyPortable(const Pending& p, const std::wstring& exe_dir, std::wstring& error) {
    if (!VerifySha256(p.file, p.sha256)) {
        error = L"the downloaded package failed verification";
        return false;
    }
    const fs::path stage = fs::path(UpdatesDir()) / L"stage";
    std::error_code ec;
    fs::remove_all(stage, ec);
    fs::create_directories(stage, ec);
    // Windows' own bsdtar (Windows 10 1803+) unzips without PowerShell or extra code.
    wchar_t sysdir[MAX_PATH]{};
    GetSystemDirectoryW(sysdir, MAX_PATH);
    const std::wstring tar = std::wstring(sysdir) + L"\\tar.exe";
    DWORD code = 1;
    if (!RunAndWait(tar, L"\"" + tar + L"\" -xf \"" + p.file + L"\" -C \"" + stage.wstring() + L"\"", 120000, code) || code != 0) {
        error = L"could not unzip the update";
        return false;
    }
    const auto root = PackageRoot(stage);
    if (!root) {
        error = L"the update package is incomplete";
        return false;
    }

    struct Swap {
        fs::path target;
        fs::path backup;  // empty when the file is new
    };
    std::vector<Swap> done;
    auto rollback = [&] {
        for (auto it = done.rbegin(); it != done.rend(); ++it) {
            DeleteFileW(it->target.c_str());
            if (!it->backup.empty()) MoveFileExW(it->backup.c_str(), it->target.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
    };
    const fs::path dest = fs::path(exe_dir);
    for (auto it = fs::recursive_directory_iterator(*root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const fs::path rel = fs::relative(it->path(), *root, ec);
        if (ec || rel.empty() || *rel.begin() == L"..") continue;
        const fs::path target = dest / rel;
        fs::create_directories(target.parent_path(), ec);
        Swap swap{target, {}};
        if (fs::exists(target, ec)) {
            // A running .exe cannot be overwritten but can be renamed (loom-host.exe itself).
            fs::path backup = target;
            backup += L".old";
            if (!DeleteFileW(backup.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND) {
                backup = target;
                backup += L"." + std::to_wstring(GetTickCount64()) + L".old";
            }
            if (!MoveFileExW(target.c_str(), backup.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                error = L"could not replace " + rel.wstring();
                rollback();
                return false;
            }
            swap.backup = backup;
        }
        if (!CopyFileW(it->path().c_str(), target.c_str(), FALSE)) {
            if (!swap.backup.empty()) MoveFileExW(swap.backup.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING);
            error = L"could not copy " + rel.wstring();
            rollback();
            return false;
        }
        done.push_back(std::move(swap));
    }
    if (ec || done.empty()) {
        error = L"could not read the update package";
        rollback();
        return false;
    }
    fs::remove_all(stage, ec);
    return true;
}

void CleanupAfterUpdate(const std::wstring& exe_dir) {
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(fs::path(exe_dir), ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (it->is_regular_file(ec) && Lower(it->path().extension().wstring()) == L".old") DeleteFileW(it->path().c_str());
    }
    const fs::path dir = UpdatesDir();
    fs::remove_all(dir / L"stage", ec);
    const auto pending = LoadPending();
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const std::wstring ext = Lower(entry.path().extension().wstring());
        if (ext != L".exe" && ext != L".zip" && ext != L".part") continue;
        if (pending && fs::equivalent(entry.path(), fs::path(pending->file), ec)) continue;
        DeleteFileW(entry.path().c_str());
    }
}

// ---------------------------------------------------------------------------- notes

std::wstring PlainNotes(std::wstring_view md, size_t max_chars) {
    std::wstring out;
    size_t pos = 0;
    bool last_blank = true;
    while (pos <= md.size()) {
        size_t end = md.find(L'\n', pos);
        if (end == std::wstring_view::npos) end = md.size();
        std::wstring line(md.substr(pos, end - pos));
        pos = end + 1;
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ')) line.pop_back();
        size_t lead = 0;
        while (lead < line.size() && line[lead] == L' ') ++lead;
        std::wstring indent(lead >= 2 ? L"   " : L"");
        line.erase(0, lead);
        if (!line.empty() && line[0] == L'#') {
            while (!line.empty() && (line[0] == L'#' || line[0] == L' ')) line.erase(0, 1);
        } else if (line.size() > 1 && (line[0] == L'-' || line[0] == L'*') && line[1] == L' ') {
            line = indent + L"• " + line.substr(2);
        }
        // [text](url) -> text; drop emphasis and code marks.
        std::wstring clean;
        for (size_t i = 0; i < line.size(); ++i) {
            const wchar_t c = line[i];
            if (c == L'[') {
                const size_t close = line.find(L"](", i);
                const size_t paren = close == std::wstring::npos ? std::wstring::npos : line.find(L')', close);
                if (close != std::wstring::npos && paren != std::wstring::npos) {
                    clean += line.substr(i + 1, close - i - 1);
                    i = paren;
                    continue;
                }
            }
            if (c == L'*' || c == L'`' || (c == L'_' && i + 1 < line.size() && line[i + 1] == L'_')) {
                if (c == L'_') ++i;
                continue;
            }
            clean += c;
        }
        const bool blank = clean.empty();
        if (blank && last_blank) continue;
        out += clean;
        out += L'\n';
        last_blank = blank;
        if (out.size() > max_chars) break;
    }
    while (!out.empty() && (out.back() == L'\n' || out.back() == L' ')) out.pop_back();
    if (out.size() > max_chars) {
        out.resize(max_chars);
        while (!out.empty() && out.back() != L' ' && out.back() != L'\n') out.pop_back();
        out += L"…";
    }
    return out;
}

} // namespace loom::sys::update
