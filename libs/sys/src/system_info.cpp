#include "loom/sys/system_info.h"
#include "loom/core/activity.h"
#include "loom/core/log.h"

#include <objbase.h>
#include <sddl.h>
#include <pdh.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <thread>
#include <vector>

namespace loom::sys {

BatteryState ReadBattery() {
    BatteryState s;
    SYSTEM_POWER_STATUS ps{};
    if (!GetSystemPowerStatus(&ps)) return s;
    s.present = !(ps.BatteryFlag & 128) && ps.BatteryFlag != 255 && ps.BatteryLifePercent <= 100;
    s.percent = ps.BatteryLifePercent <= 100 ? ps.BatteryLifePercent : 100;
    s.plugged = ps.ACLineStatus == 1;
    s.charging = (ps.BatteryFlag & 8) != 0;
    s.saver = ps.SystemStatusFlag == 1;
    return s;
}

void RegisterBatteryNotifications(HWND hwnd) {
    RegisterPowerSettingNotification(hwnd, &GUID_BATTERY_PERCENTAGE_REMAINING, DEVICE_NOTIFY_WINDOW_HANDLE);
    RegisterPowerSettingNotification(hwnd, &GUID_ACDC_POWER_SOURCE, DEVICE_NOTIFY_WINDOW_HANDLE);
    RegisterPowerSettingNotification(hwnd, &GUID_POWER_SAVING_STATUS, DEVICE_NOTIFY_WINDOW_HANDLE);
}

ResourceService::~ResourceService() {
    if (pdh_query_) PdhCloseQuery(static_cast<PDH_HQUERY>(pdh_query_));
    if (timer_) CloseHandle(timer_);
}

void ResourceService::Start(ServiceThread& thread, HWND notify, int interval_ms) {
    notify_ = notify;
    thread.Post([this, &thread, interval_ms] {
        PDH_HQUERY query = nullptr;
        PDH_HCOUNTER counter = nullptr;
        if (PdhOpenQueryW(nullptr, 0, &query) == ERROR_SUCCESS &&
            PdhAddEnglishCounterW(query, L"\\Paging File(_Total)\\% Usage", 0, &counter) == ERROR_SUCCESS) {
            pdh_query_ = query;
            pdh_swap_ = counter;
        } else if (query) {
            PdhCloseQuery(query);
        }

        timer_ = CreateWaitableTimerW(nullptr, FALSE, nullptr);
        LARGE_INTEGER due{};
        due.QuadPart = -10000LL * interval_ms;
        // Tolerable delay lets Windows batch this wake-up with others (coalescing).
        SetWaitableTimerEx(timer_, &due, interval_ms, nullptr, nullptr, nullptr, interval_ms / 4);
        thread.Watch(timer_, [this] { Sample(); });
        Sample();
    });
}

void ResourceService::Sample() {
    ResourceState s;

    FILETIME idle{}, kernel{}, user{};
    if (GetSystemTimes(&idle, &kernel, &user)) {
        auto to64 = [](const FILETIME& f) { return (static_cast<ULONGLONG>(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
        const ULONGLONG idle64 = to64(idle);
        const ULONGLONG total64 = to64(kernel) + to64(user);  // kernel time includes idle
        if (last_total_ && total64 > last_total_) {
            const double busy = 1.0 - static_cast<double>(idle64 - last_idle_) / static_cast<double>(total64 - last_total_);
            s.cpu = static_cast<float>(std::clamp(busy, 0.0, 1.0));
        }
        last_idle_ = idle64;
        last_total_ = total64;
    }

    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) s.memory = static_cast<float>(mem.dwMemoryLoad) / 100.0f;

    if (pdh_query_ && PdhCollectQueryData(static_cast<PDH_HQUERY>(pdh_query_)) == ERROR_SUCCESS) {
        PDH_FMT_COUNTERVALUE value{};
        if (PdhGetFormattedCounterValue(static_cast<PDH_HCOUNTER>(pdh_swap_), PDH_FMT_DOUBLE, nullptr, &value) == ERROR_SUCCESS) {
            s.swap = static_cast<float>(std::clamp(value.doubleValue / 100.0, 0.0, 1.0));
        }
    }

    const int cpu = static_cast<int>(std::lround(s.cpu * 100));
    const int memory = static_cast<int>(std::lround(s.memory * 100));
    const int swap = static_cast<int>(std::lround(s.swap * 100));
    if (cpu == last_cpu_ && memory == last_mem_ && swap == last_swap_) return;  // nothing to redraw
    last_cpu_ = cpu;
    last_mem_ = memory;
    last_swap_ = swap;
    state.Publish(s, notify_);
}

UserPicture GetUserPicture() {
    UserPicture out;
    // The account's SID names its pictures' registry key.
    std::wstring sid;
    HANDLE token = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        DWORD size = 0;
        GetTokenInformation(token, TokenUser, nullptr, 0, &size);
        std::vector<BYTE> buf(size);
        if (size && GetTokenInformation(token, TokenUser, buf.data(), size, &size)) {
            LPWSTR text = nullptr;
            if (ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buf.data())->User.Sid, &text)) {
                sid = text;
                LocalFree(text);
            }
        }
        CloseHandle(token);
    }
    if (!sid.empty()) {
        const std::wstring key = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\AccountPicture\\Users\\" + sid;
        for (const wchar_t* name : {L"Image1080", L"Image448", L"Image424", L"Image240", L"Image208", L"Image192", L"Image96"}) {
            wchar_t path[MAX_PATH * 2]{};
            DWORD bytes = sizeof(path);
            if (RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), name, RRF_RT_REG_SZ, nullptr, path, &bytes) == ERROR_SUCCESS &&
                GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
                out.path = path;
                out.custom = true;
                return out;
            }
        }
    }
    // shell32's SHGetUserPicturePath (ordinal 261, what Windows' own UI uses): writes the
    // current picture, or the default silhouette, to a temporary file.
    using Fn = HRESULT(WINAPI*)(LPCWSTR, DWORD, LPWSTR, UINT);
    if (HMODULE shell = GetModuleHandleW(L"shell32.dll")) {
        if (auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(shell, MAKEINTRESOURCEA(261))))) {
            wchar_t path[MAX_PATH * 2]{};
            if (SUCCEEDED(fn(nullptr, 0x80000000, path, static_cast<UINT>(std::size(path)))) && path[0]) out.path = path;
        }
    }
    return out;
}

void LaunchShell(const wchar_t* target, const wchar_t* args) {
    loom::core::NoteLaunch();
    std::wstring t = target ? target : L"";
    std::wstring a = args ? args : L"";
    std::thread([t = std::move(t), a = std::move(a)] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        const auto result = reinterpret_cast<INT_PTR>(
            ShellExecuteW(nullptr, L"open", t.c_str(), a.empty() ? nullptr : a.c_str(), nullptr, SW_SHOWNORMAL));
        if (result <= 32) loom::core::LogWarn(L"Shell open failed, code " + std::to_wstring(result));
        CoUninitialize();
    }).detach();
}

} // namespace loom::sys
