#include "loom/sys/secrets.h"
#include "loom/core/json.h"

#include <windows.h>
#include <dpapi.h>
#include <shlobj_core.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace loom::sys {

std::wstring LoomDataPath(std::wstring_view file) {
    PWSTR base = nullptr;
    std::filesystem::path path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base))) {
        path = std::filesystem::path(base) / L"LoomDesktop" / std::filesystem::path(file);
        CoTaskMemFree(base);
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    return path.wstring();
}

namespace {
std::wstring SecretPath(std::wstring_view name) {
    return LoomDataPath(L"secrets\\" + std::wstring(name) + L".bin");
}
} // namespace

bool SaveSecret(std::wstring_view name, std::wstring_view value) {
    const std::string plain = loom::core::ToUtf8(value);
    DATA_BLOB in{static_cast<DWORD>(plain.size()), reinterpret_cast<BYTE*>(const_cast<char*>(plain.data()))};
    DATA_BLOB out{};
    if (!CryptProtectData(&in, L"LoomDesktop", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    std::ofstream file{std::filesystem::path(SecretPath(name)), std::ios::binary | std::ios::trunc};
    file.write(reinterpret_cast<const char*>(out.pbData), out.cbData);
    LocalFree(out.pbData);
    return static_cast<bool>(file);
}

std::wstring LoadSecret(std::wstring_view name) {
    std::ifstream file{std::filesystem::path(SecretPath(name)), std::ios::binary};
    if (!file) return {};
    std::vector<char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    DATA_BLOB in{static_cast<DWORD>(data.size()), reinterpret_cast<BYTE*>(data.data())};
    DATA_BLOB out{};
    if (data.empty() || !CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        return {};
    }
    std::wstring value = loom::core::FromUtf8(std::string_view(reinterpret_cast<const char*>(out.pbData), out.cbData));
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return value;
}

void DeleteSecret(std::wstring_view name) {
    DeleteFileW(SecretPath(name).c_str());
}

std::wstring ReadTextFile(const std::wstring& path) {
    std::ifstream file{std::filesystem::path(path), std::ios::binary};
    if (!file) return {};
    std::string data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return loom::core::FromUtf8(data);
}

bool WriteTextFile(const std::wstring& path, std::wstring_view text) {
    std::ofstream file{std::filesystem::path(path), std::ios::binary | std::ios::trunc};
    const std::string data = loom::core::ToUtf8(text);
    file.write(data.data(), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(file);
}

} // namespace loom::sys
