#pragma once

namespace loom::core {

/// Installs an unhandled SEH exception filter that writes a minidump to
/// %LOCALAPPDATA%\LoomDesktop\crashes\<app_name>-<timestamp>.dmp.
void InstallCrashHandler(const wchar_t* app_name);

/// Runs (once) when the process crashes, before the minidump: undo system-wide changes.
void SetCrashCleanup(void (*cleanup)());

} // namespace loom::core
