#include "profile_files.h"

#include "loom/sys/secrets.h"

#include <shobjidl.h>
#include <wrl/client.h>

#include <fstream>
#include <iterator>

namespace loom::shell {
namespace {

bool Spanish() {
    static const bool es = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
    return es;
}
const wchar_t* T(const wchar_t* en, const wchar_t* es) { return Spanish() ? es : en; }

const COMDLG_FILTERSPEC kTypes[] = {{L"Loom profile (*.loomprofile)", L"*.loomprofile"}};
const COMDLG_FILTERSPEC kTypesEs[] = {{L"Perfil de Loom (*.loomprofile)", L"*.loomprofile"}};

void StartIn(IFileDialog* dialog) {
    Microsoft::WRL::ComPtr<IShellItem> folder;
    if (SUCCEEDED(SHCreateItemFromParsingName(ProfilesFolder().c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
        dialog->SetFolder(folder.Get());
    }
}

std::wstring ResultPath(IFileDialog* dialog) {
    Microsoft::WRL::ComPtr<IShellItem> item;
    PWSTR chosen = nullptr;
    std::wstring path;
    if (SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &chosen)) && chosen) {
        path = chosen;
        CoTaskMemFree(chosen);
    }
    return path;
}

}  // namespace

std::wstring ProfilesFolder() {
    const std::wstring dir = sys::LoomDataPath(L"profiles");
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

bool WriteProfileFile(const std::wstring& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return static_cast<bool>(out);
}

std::wstring SaveProfileDialog(HWND owner, const std::string& text, const std::wstring& suggested) {
    Microsoft::WRL::ComPtr<IFileSaveDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return {};
    dialog->SetFileTypes(1, Spanish() ? kTypesEs : kTypes);
    dialog->SetDefaultExtension(L"loomprofile");
    dialog->SetFileName(suggested.c_str());
    dialog->SetTitle(T(L"Save your Loom look", L"Guardar tu estilo de Loom"));
    StartIn(dialog.Get());
    if (FAILED(dialog->Show(owner))) return {};
    const std::wstring path = ResultPath(dialog.Get());
    if (path.empty() || !WriteProfileFile(path, text)) return {};
    return path;
}

std::string OpenProfileDialog(HWND owner, std::wstring& path) {
    path.clear();
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return {};
    dialog->SetFileTypes(1, Spanish() ? kTypesEs : kTypes);
    dialog->SetTitle(T(L"Load a Loom look", L"Cargar un estilo de Loom"));
    StartIn(dialog.Get());
    if (FAILED(dialog->Show(owner))) return {};
    path = ResultPath(dialog.Get());
    if (path.empty()) return {};
    std::ifstream in(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    // At most 1 MiB: a profile is a few KB; anything bigger is not one.
    if (text.size() > (1u << 20)) return {};
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);  // a BOM from Notepad
    }
    return text;
}

} // namespace loom::shell
