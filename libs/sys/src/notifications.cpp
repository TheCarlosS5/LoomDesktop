#include "loom/sys/notifications.h"
#include "loom/core/log.h"
#include "loom/sys/window_utils.h"

#include <shlobj_core.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>

namespace loom::sys {
namespace {

using sqlite3_ptr = void*;
using sqlite3_stmt_ptr = void*;
using FnOpenV2 = int(__cdecl*)(const char*, sqlite3_ptr*, int, const char*);
using FnClose = int(__cdecl*)(sqlite3_ptr);
using FnBusyTimeout = int(__cdecl*)(sqlite3_ptr, int);
using FnPrepareV2 = int(__cdecl*)(sqlite3_ptr, const char*, int, sqlite3_stmt_ptr*, const char**);
using FnStep = int(__cdecl*)(sqlite3_stmt_ptr);
using FnFinalize = int(__cdecl*)(sqlite3_stmt_ptr);
using FnBindInt64 = int(__cdecl*)(sqlite3_stmt_ptr, int, long long);
using FnColInt64 = long long(__cdecl*)(sqlite3_stmt_ptr, int);
using FnColText = const unsigned char*(__cdecl*)(sqlite3_stmt_ptr, int);
using FnColBlob = const void*(__cdecl*)(sqlite3_stmt_ptr, int);
using FnColBytes = int(__cdecl*)(sqlite3_stmt_ptr, int);

constexpr int kSqliteOk = 0;
constexpr int kSqliteRow = 100;
constexpr int kSqliteOpenReadOnly = 0x00000001;

struct SqliteApi {
    FnOpenV2 open_v2 = nullptr;
    FnClose close = nullptr;
    FnBusyTimeout busy_timeout = nullptr;
    FnPrepareV2 prepare_v2 = nullptr;
    FnStep step = nullptr;
    FnFinalize finalize = nullptr;
    FnBindInt64 bind_int64 = nullptr;
    FnColInt64 col_int64 = nullptr;
    FnColText col_text = nullptr;
    FnColBlob col_blob = nullptr;
    FnColBytes col_bytes = nullptr;

    bool Load(HMODULE mod) {
        if (!mod) return false;
        open_v2 = reinterpret_cast<FnOpenV2>(GetProcAddress(mod, "sqlite3_open_v2"));
        close = reinterpret_cast<FnClose>(GetProcAddress(mod, "sqlite3_close"));
        busy_timeout = reinterpret_cast<FnBusyTimeout>(GetProcAddress(mod, "sqlite3_busy_timeout"));
        prepare_v2 = reinterpret_cast<FnPrepareV2>(GetProcAddress(mod, "sqlite3_prepare_v2"));
        step = reinterpret_cast<FnStep>(GetProcAddress(mod, "sqlite3_step"));
        finalize = reinterpret_cast<FnFinalize>(GetProcAddress(mod, "sqlite3_finalize"));
        bind_int64 = reinterpret_cast<FnBindInt64>(GetProcAddress(mod, "sqlite3_bind_int64"));
        col_int64 = reinterpret_cast<FnColInt64>(GetProcAddress(mod, "sqlite3_column_int64"));
        col_text = reinterpret_cast<FnColText>(GetProcAddress(mod, "sqlite3_column_text"));
        col_blob = reinterpret_cast<FnColBlob>(GetProcAddress(mod, "sqlite3_column_blob"));
        col_bytes = reinterpret_cast<FnColBytes>(GetProcAddress(mod, "sqlite3_column_bytes"));
        return open_v2 && close && prepare_v2 && step && finalize && bind_int64 && col_int64 && col_text && col_blob && col_bytes;
    }
};

std::string Utf8Of(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring WideOf(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::wstring TrimW(std::wstring s) {
    size_t a = 0;
    while (a < s.size() && std::iswspace(s[a])) ++a;
    size_t b = s.size();
    while (b > a && std::iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

std::wstring DecodeXmlEntities(std::wstring_view in) {
    std::wstring out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == L'&') {
            const size_t semi = in.find(L';', i + 1);
            if (semi != std::wstring_view::npos && semi - i <= 10) {
                const std::wstring_view ent = in.substr(i + 1, semi - i - 1);
                if (ent == L"amp") { out.push_back(L'&'); i = semi; continue; }
                if (ent == L"lt") { out.push_back(L'<'); i = semi; continue; }
                if (ent == L"gt") { out.push_back(L'>'); i = semi; continue; }
                if (ent == L"quot") { out.push_back(L'"'); i = semi; continue; }
                if (ent == L"apos") { out.push_back(L'\''); i = semi; continue; }
                if (ent.size() >= 2 && ent[0] == L'#') {
                    unsigned long code = 0;
                    if (ent[1] == L'x' || ent[1] == L'X') {
                        code = wcstoul(std::wstring(ent.substr(2)).c_str(), nullptr, 16);
                    } else {
                        code = wcstoul(std::wstring(ent.substr(1)).c_str(), nullptr, 10);
                    }
                    if (code > 0 && code <= 0xFFFF) {
                        out.push_back(static_cast<wchar_t>(code));
                        i = semi;
                        continue;
                    }
                }
            }
        }
        out.push_back(in[i]);
    }
    return out;
}

/// Parses `<text ...>...</text>` nodes from a Windows Toast XML payload.
void ParseToastXml(const std::wstring& xml, std::wstring& out_title, std::wstring& out_body) {
    std::vector<std::wstring> texts;
    size_t pos = 0;
    while (pos < xml.size()) {
        const size_t open = xml.find(L"<text", pos);
        if (open == std::wstring::npos) break;
        const size_t gt = xml.find(L'>', open + 5);
        if (gt == std::wstring::npos) break;
        if (gt > open && xml[gt - 1] == L'/') {
            pos = gt + 1;
            continue;
        }
        const size_t close = xml.find(L"</text>", gt + 1);
        if (close == std::wstring::npos) break;
        std::wstring_view raw(xml.data() + gt + 1, close - (gt + 1));
        if (raw.rfind(L"<![CDATA[", 0) == 0 && raw.size() >= 12) {
            raw = raw.substr(9, raw.size() - 12);
        }
        std::wstring clean = TrimW(DecodeXmlEntities(raw));
        if (!clean.empty()) texts.push_back(std::move(clean));
        pos = close + 7;
    }
    if (!texts.empty()) {
        out_title = texts[0];
        for (size_t i = 1; i < texts.size(); ++i) {
            if (!out_body.empty()) out_body += L"\n";
            out_body += texts[i];
        }
    }
}

std::wstring FriendlyAppName(const std::wstring& primary_id, const std::wstring& display_asset) {
    std::wstring asset = TrimW(display_asset);
    if (!asset.empty() && asset[0] != L'@' && asset.rfind(L"ms-resource:", 0) != 0) {
        return asset;
    }
    if (primary_id.empty()) return L"Windows";
    // Strip path if exe path
    if (primary_id.find(L'\\') != std::wstring::npos || primary_id.find(L'/') != std::wstring::npos) {
        const std::wstring stem = std::filesystem::path(primary_id).stem().wstring();
        if (!stem.empty()) return stem;
    }
    // Strip PackageFamilyName publisher hash (e.g. "5319275A.WhatsAppDesktop_cv1g1gvanyjgm!App" -> "WhatsApp")
    std::wstring s = primary_id;
    const size_t bang = s.find(L'!');
    if (bang != std::wstring::npos) s = s.substr(0, bang);
    const size_t under = s.find(L'_');
    if (under != std::wstring::npos) s = s.substr(0, under);
    const size_t dot = s.rfind(L'.');
    if (dot != std::wstring::npos && dot + 1 < s.size()) s = s.substr(dot + 1);
    // Clean common suffixes
    for (const wchar_t* suffix : {L"Desktop", L"App", L"Client", L"ExperienceHost"}) {
        const size_t slen = wcslen(suffix);
        if (s.size() > slen + 2 && s.compare(s.size() - slen, slen, suffix) == 0) {
            s.resize(s.size() - slen);
        }
    }
    return s.empty() ? L"Windows" : s;
}

} // namespace

NotificationService::~NotificationService() {
    Stop();
}

void NotificationService::Start(ServiceThread& thread, HWND notify) {
    thread_ = &thread;
    notify_ = notify;
    PWSTR local = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)) && local) {
        db_dir_ = std::wstring(local) + L"\\Microsoft\\Windows\\Notifications";
        db_path_ = db_dir_ + L"\\wpndatabase.db";
        CoTaskMemFree(local);
    }
    if (db_path_.empty()) return;

    thread_->Post([this] {
        sqlite_mod_ = LoadLibraryW(L"winsqlite3.dll");
        if (!sqlite_mod_) {
            loom::core::LogWarn(L"Notifications: winsqlite3.dll not found");
            return;
        }
        Poll(true);
        debounce_ = CreateWaitableTimerW(nullptr, FALSE, nullptr);
        if (debounce_) {
            thread_->Watch(debounce_, [this] { Poll(false); });
        }
        dir_watch_ = FindFirstChangeNotificationW(db_dir_.c_str(), FALSE,
                                                  FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_FILE_NAME);
        if (dir_watch_ != INVALID_HANDLE_VALUE) {
            thread_->Watch(dir_watch_, [this] {
                FindNextChangeNotification(dir_watch_);
                if (debounce_) {
                    pending_retries_ = 2;
                    LARGE_INTEGER due{};
                    due.QuadPart = -10000LL * 70;  // 70 ms coalesce so WAL commit settles
                    SetWaitableTimer(debounce_, &due, 0, nullptr, nullptr, FALSE);
                }
            });
            loom::core::LogInfo(L"Notifications: watching Windows notification stream");
        }
    });
}

void NotificationService::TriggerPoll() {
    if (!thread_) return;
    thread_->Post([this] {
        pending_retries_ = 3;
        if (debounce_) {
            LARGE_INTEGER due{};
            due.QuadPart = -10000LL * 35;  // fast 35 ms read after native toast window wakes
            SetWaitableTimer(debounce_, &due, 0, nullptr, nullptr, FALSE);
        } else {
            Poll(false);
        }
    });
}

void NotificationService::Stop() {
    if (!thread_) return;
    HANDLE w = dir_watch_;
    HANDLE d = debounce_;
    HMODULE m = sqlite_mod_;
    dir_watch_ = INVALID_HANDLE_VALUE;
    debounce_ = nullptr;
    sqlite_mod_ = nullptr;
    if (w != INVALID_HANDLE_VALUE) {
        FindCloseChangeNotification(w);
    }
    if (d) {
        CloseHandle(d);
    }
    if (m) FreeLibrary(m);
    thread_ = nullptr;
}

std::shared_ptr<const IconPixels> NotificationService::IconFor(const std::wstring& primary_id) {
    if (primary_id.empty()) return nullptr;
    if (auto it = icon_cache_.find(primary_id); it != icon_cache_.end()) return it->second;
    std::shared_ptr<IconPixels> icon;
    if (primary_id.find(L'\\') != std::wstring::npos) {
        icon = ShellItemIcon(primary_id, 64);
    } else {
        icon = ShellItemIcon(L"shell:AppsFolder\\" + primary_id, 64);
    }
    icon_cache_[primary_id] = icon;
    return icon;
}

void NotificationService::Poll(bool initial_seed) {
    SqliteApi api;
    if (!api.Load(sqlite_mod_)) return;

    sqlite3_ptr db = nullptr;
    const std::string path_u8 = Utf8Of(db_path_);
    if (api.open_v2(path_u8.c_str(), &db, kSqliteOpenReadOnly, nullptr) != kSqliteOk || !db) {
        if (db) api.close(db);
        return;
    }
    if (api.busy_timeout) api.busy_timeout(db, 150);

    // Fetch the 20 most recent toast notifications (newest first).
    static constexpr const char* kSql =
        "SELECT n.Id, n.ArrivalTime, COALESCE(h.PrimaryId, ''), n.Payload, "
        "COALESCE((SELECT a.AssetValue FROM HandlerAssets a WHERE a.HandlerId = n.HandlerId AND a.AssetKey = 'DisplayName' LIMIT 1), '') "
        "FROM Notification n "
        "LEFT JOIN NotificationHandler h ON h.RecordId = n.HandlerId "
        "WHERE n.Type = 'toast' "
        "ORDER BY n.Id DESC LIMIT 20";

    sqlite3_stmt_ptr stmt = nullptr;
    NotificationUpdate upd;
    int64_t max_id = last_id_;
    if (api.prepare_v2(db, kSql, -1, &stmt, nullptr) == kSqliteOk && stmt) {
        while (api.step(stmt) == kSqliteRow) {
            const int64_t id = static_cast<int64_t>(api.col_int64(stmt, 0));
            const int64_t arrival = static_cast<int64_t>(api.col_int64(stmt, 1));
            const auto* pid_p = reinterpret_cast<const char*>(api.col_text(stmt, 2));
            const std::wstring primary_id = pid_p ? WideOf(pid_p) : L"";
            const void* payload_p = api.col_blob(stmt, 3);
            const int payload_n = api.col_bytes(stmt, 3);
            const auto* disp_p = reinterpret_cast<const char*>(api.col_text(stmt, 4));
            const std::wstring display_asset = disp_p ? WideOf(disp_p) : L"";

            if (id > max_id) max_id = id;
            if (!payload_p || payload_n <= 0) continue;

            const std::wstring xml = WideOf(std::string_view(static_cast<const char*>(payload_p), static_cast<size_t>(payload_n)));
            NotificationItem item;
            item.id = id;
            item.arrival_filetime = arrival;
            item.app_id = primary_id;
            item.app_name = FriendlyAppName(primary_id, display_asset);
            ParseToastXml(xml, item.title, item.body);
            if (item.title.empty() && item.body.empty()) continue;
            if (item.title.empty()) {
                item.title = item.app_name;
            }
            item.icon = IconFor(primary_id);

            if (!initial_seed && seeded_ && id > last_id_) {
                upd.incoming.push_back(item);
            }
            upd.history.push_back(std::move(item));
        }
        api.finalize(stmt);
    }
    api.close(db);

    const bool changed = initial_seed || !upd.incoming.empty() || max_id != last_id_;
    last_id_ = max_id;
    seeded_ = true;
    if (!upd.incoming.empty()) {
        pending_retries_ = 0;
        std::reverse(upd.incoming.begin(), upd.incoming.end());  // chronological order for stacking
    } else if (!initial_seed && pending_retries_ > 0 && debounce_) {
        // WpnUserService writes via SQLite WAL: if the row hasn't appeared yet, retry briefly.
        --pending_retries_;
        LARGE_INTEGER due{};
        due.QuadPart = -10000LL * (pending_retries_ >= 2 ? 140 : 280);
        SetWaitableTimer(debounce_, &due, 0, nullptr, nullptr, FALSE);
    }
    if (changed && notify_) {
        // History is a snapshot, incoming toasts are events. Keep unread events on a burst.
        if (auto unread = state.Consume(); unread && !unread->incoming.empty()) {
            upd.incoming.insert(upd.incoming.begin(), unread->incoming.begin(), unread->incoming.end());
        }
        state.Publish(std::move(upd), notify_);
    }
}

} // namespace loom::sys
