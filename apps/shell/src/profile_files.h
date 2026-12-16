#pragma once

#include <windows.h>

#include <string>

namespace loom::shell {

/// %LOCALAPPDATA%\LoomDesktop\profiles (created on demand): where profile dialogs start and where
/// Loom keeps the look it had before an import.
std::wstring ProfilesFolder();

/// "Save as" for a profile (UTF-8 `text`), starting in ProfilesFolder() with `suggested` as name.
/// Returns the file written, or "" when cancelled or not written.
std::wstring SaveProfileDialog(HWND owner, const std::string& text, const std::wstring& suggested);

/// "Open" for a .loomprofile. Returns its UTF-8 text ("" when cancelled); `path` gets the file.
std::string OpenProfileDialog(HWND owner, std::wstring& path);

/// Writes `text` to `path` (UTF-8, no BOM).
bool WriteProfileFile(const std::wstring& path, const std::string& text);

} // namespace loom::shell
