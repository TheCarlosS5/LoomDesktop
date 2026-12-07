#pragma once

#include <windows.h>

#include <string>

namespace loom::shell {

/// The few UI strings of the bar, in the user's Windows display language (es/en for now).
struct Strings {
    const wchar_t* no_media;
    const wchar_t* desktop;
    const wchar_t* workspace_fmt;  // "%d"

    static const Strings& Get() {
        static const Strings es{L"Sin multimedia", L"Escritorio", L"Escritorio %d"};
        static const Strings en{L"No media", L"Desktop", L"Workspace %d"};
        static const bool spanish = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH;
        return spanish ? es : en;
    }
};

} // namespace loom::shell
