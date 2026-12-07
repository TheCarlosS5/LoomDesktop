#pragma once

namespace loom::core {

/// Installs an unhandled SEH exception filter that writes a minidump to
/// %LOCALAPPDATA%\LoomDesktop\crashes\<app_name>-<timestamp>.dmp.
void InstallCrashHandler(const wchar_t* app_name);

} // namespace loom::core
