#include "loom/sys/power.h"

#include <windows.h>
#include <powrprof.h>

namespace loom::sys {
namespace {

bool EnableShutdownPrivilege() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) return false;
    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    const bool ok = LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &tp.Privileges[0].Luid) &&
                    AdjustTokenPrivileges(token, FALSE, &tp, 0, nullptr, nullptr) && GetLastError() == ERROR_SUCCESS;
    CloseHandle(token);
    return ok;
}

} // namespace

void RunPowerAction(PowerAction action) {
    switch (action) {
        case PowerAction::Lock:
            LockWorkStation();
            break;
        case PowerAction::Sleep:
            SetSuspendState(FALSE, FALSE, FALSE);
            break;
        case PowerAction::Restart:
            if (EnableShutdownPrivilege()) ExitWindowsEx(EWX_REBOOT, SHTDN_REASON_FLAG_PLANNED);
            break;
        case PowerAction::Shutdown:
            if (EnableShutdownPrivilege()) ExitWindowsEx(EWX_SHUTDOWN | EWX_POWEROFF, SHTDN_REASON_FLAG_PLANNED);
            break;
        case PowerAction::SignOut:
            ExitWindowsEx(EWX_LOGOFF, 0);
            break;
    }
}

} // namespace loom::sys
