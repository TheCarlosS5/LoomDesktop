#pragma once

#include <string>
#include <string_view>

namespace loom::sys {

/// Small secrets (API keys) encrypted with DPAPI for the current Windows user, stored under
/// %LOCALAPPDATA%\LoomDesktop\secrets\<name>.bin. Only this user on this PC can read them.
bool SaveSecret(std::wstring_view name, std::wstring_view value);
std::wstring LoadSecret(std::wstring_view name);
void DeleteSecret(std::wstring_view name);

/// Plain settings file helpers: %LOCALAPPDATA%\LoomDesktop\<file>.
std::wstring LoomDataPath(std::wstring_view file);
std::wstring ReadTextFile(const std::wstring& path);
bool WriteTextFile(const std::wstring& path, std::wstring_view text);

} // namespace loom::sys
