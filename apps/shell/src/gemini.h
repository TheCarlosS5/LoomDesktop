#pragma once

#include "loom/sys/http.h"

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::shell {

/// Google Gemini API client (ii's GeminiApiStrategy): streaming generateContent over SSE.
/// Callbacks always run on the UI thread of `hwnd`.
class GeminiClient {
public:
    struct ModelInfo {
        std::wstring id;    // "gemini-2.5-flash"
        std::wstring name;  // "Gemini 2.5 Flash"
    };
    struct Turn {
        bool user = true;
        std::wstring text;
    };
    struct Usage {
        int input = 0;
        int output = 0;
    };

    /// Lists the models this key can call with generateContent.
    static void ListModels(HWND hwnd, const std::wstring& key,
                           std::function<void(std::vector<ModelInfo>, std::wstring error)> done);

    /// Streams a reply. `on_text` gets each new piece; `on_done` once (error empty on success).
    static std::shared_ptr<sys::HttpCall> Stream(HWND hwnd, const std::wstring& key, const std::wstring& model,
                                                 const std::wstring& system_prompt, float temperature,
                                                 const std::vector<Turn>& history,
                                                 std::function<void(std::wstring)> on_text,
                                                 std::function<void(Usage, std::wstring error)> on_done);

    /// Best default among the listed models: the newest stable "flash" model.
    static std::wstring PickDefault(const std::vector<ModelInfo>& models);
};

} // namespace loom::shell
