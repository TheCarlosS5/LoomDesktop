#include "gemini.h"

#include "loom/core/json.h"
#include "loom/m3e/render/dcomp_window.h"

#include <algorithm>
#include <cwctype>
#include <mutex>

namespace loom::shell {

using loom::core::Json;
using loom::core::JsonQuote;

namespace {

constexpr wchar_t kBase[] = L"https://generativelanguage.googleapis.com/v1beta/";

std::wstring KeyHeader(const std::wstring& key) {
    // The key travels in a header, never in the URL (URLs end up in logs and proxies).
    return L"x-goog-api-key: " + key + L"\r\nContent-Type: application/json\r\n";
}

std::wstring ErrorFrom(const sys::HttpResult& r) {
    if (!r.error.empty()) return r.error;
    const Json body = Json::Parse(r.body);
    std::wstring message = body["error"]["message"].wstr();
    if (message.empty()) message = L"HTTP " + std::to_wstring(r.status);
    return message;
}

} // namespace

void GeminiClient::ListModels(HWND hwnd, const std::wstring& key,
                              std::function<void(std::vector<ModelInfo>, std::wstring)> done) {
    sys::HttpRequest req;
    req.url = std::wstring(kBase) + L"models?pageSize=200";
    req.headers = KeyHeader(key);
    sys::HttpStart(std::move(req), nullptr, [hwnd, done = std::move(done)](sys::HttpResult r) mutable {
        std::vector<ModelInfo> models;
        std::wstring error;
        if (r.status == 200) {
            const Json body = Json::Parse(r.body);
            for (const Json& m : body["models"].items()) {
                bool can_generate = false;
                for (const Json& method : m["supportedGenerationMethods"].items()) {
                    if (method.str() == "generateContent") can_generate = true;
                }
                std::wstring id = m["name"].wstr();
                if (id.rfind(L"models/", 0) == 0) id = id.substr(7);
                // Chat-capable Gemini models only (not embeddings, TTS, image or live audio).
                const bool chat = id.find(L"gemini") != std::wstring::npos && id.find(L"tts") == std::wstring::npos &&
                                  id.find(L"image") == std::wstring::npos && id.find(L"live") == std::wstring::npos &&
                                  id.find(L"audio") == std::wstring::npos && id.find(L"embedding") == std::wstring::npos;
                if (can_generate && chat) models.push_back({id, m["displayName"].wstr(id)});
            }
        } else {
            error = ErrorFrom(r);
        }
        m3e::DCompWindow::PostUiTask(hwnd, [done = std::move(done), models = std::move(models), error = std::move(error)]() mutable {
            done(std::move(models), std::move(error));
        });
    });
}

std::wstring GeminiClient::PickDefault(const std::vector<ModelInfo>& models) {
    // Version from "gemini-2.5-flash" -> 2.5; prefer stable over preview/experimental.
    auto version = [](const std::wstring& id) {
        const size_t dash = id.find(L'-');
        return dash == std::wstring::npos ? 0.0 : std::wcstod(id.c_str() + dash + 1, nullptr);
    };
    const ModelInfo* best = nullptr;
    double best_score = -1.0;
    for (const auto& m : models) {
        if (m.id.find(L"flash") == std::wstring::npos || m.id.find(L"lite") != std::wstring::npos) continue;
        const bool unstable = m.id.find(L"preview") != std::wstring::npos || m.id.find(L"exp") != std::wstring::npos;
        const bool dated = std::any_of(m.id.begin(), m.id.end(), [](wchar_t c) { return std::iswdigit(c); }) &&
                           m.id.size() > 3 && std::iswdigit(m.id.back()) && m.id.find(L"-0") != std::wstring::npos;
        const double score = version(m.id) * 10.0 - (unstable ? 5.0 : 0.0) - (dated ? 1.0 : 0.0);
        if (score > best_score) {
            best_score = score;
            best = &m;
        }
    }
    if (best) return best->id;
    return models.empty() ? L"gemini-2.5-flash" : models.front().id;
}

std::shared_ptr<sys::HttpCall> GeminiClient::Stream(HWND hwnd, const std::wstring& key, const std::wstring& model,
                                                    const std::wstring& system_prompt, float temperature,
                                                    const std::vector<Turn>& history,
                                                    std::function<void(std::wstring)> on_text,
                                                    std::function<void(Usage, std::wstring)> on_done) {
    std::string body = "{\"contents\":[";
    bool first = true;
    for (const Turn& t : history) {
        if (t.text.empty()) continue;
        if (!first) body += ',';
        first = false;
        body += "{\"role\":";
        body += t.user ? "\"user\"" : "\"model\"";
        body += ",\"parts\":[{\"text\":" + JsonQuote(t.text) + "}]}";
    }
    body += "]";
    if (!system_prompt.empty()) body += ",\"systemInstruction\":{\"parts\":[{\"text\":" + JsonQuote(system_prompt) + "}]}";
    char temp[32];
    std::snprintf(temp, sizeof(temp), "%.2f", temperature);
    body += ",\"generationConfig\":{\"temperature\":" + std::string(temp) + "}}";

    sys::HttpRequest req;
    req.method = L"POST";
    req.url = std::wstring(kBase) + L"models/" + model + L":streamGenerateContent?alt=sse";
    req.headers = KeyHeader(key);
    req.body = std::move(body);

    // Server-sent events: "data: {json}" lines; parsed on the worker, text forwarded to the UI.
    struct SseState {
        std::string pending;
        Usage usage;
        std::wstring error;
    };
    auto state = std::make_shared<SseState>();
    auto on_chunk = [hwnd, state, on_text](std::string_view chunk) {
        state->pending.append(chunk);
        size_t nl;
        std::wstring text;
        while ((nl = state->pending.find('\n')) != std::string::npos) {
            std::string line = state->pending.substr(0, nl);
            state->pending.erase(0, nl + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("data:", 0) != 0) continue;
            const Json event = Json::Parse(std::string_view(line).substr(5));
            for (const Json& part : event["candidates"][0]["content"]["parts"].items()) {
                if (part["thought"].boolean()) continue;  // thinking summaries are not shown
                text += part["text"].wstr();
            }
            const Json& usage = event["usageMetadata"];
            if (!usage.IsNull()) {
                state->usage.input = static_cast<int>(usage["promptTokenCount"].num());
                state->usage.output = static_cast<int>(usage["candidatesTokenCount"].num() + usage["thoughtsTokenCount"].num());
            }
            const std::string reason = event["candidates"][0]["finishReason"].str();
            if (reason == "SAFETY" || reason == "PROHIBITED_CONTENT" || reason == "BLOCKLIST") {
                state->error = L"The reply was blocked by Gemini's safety filters";
            }
            if (!event["error"].IsNull()) state->error = event["error"]["message"].wstr(L"error");
        }
        if (!text.empty()) {
            m3e::DCompWindow::PostUiTask(hwnd, [on_text, text = std::move(text)]() mutable { on_text(std::move(text)); });
        }
    };
    return sys::HttpStart(std::move(req), on_chunk, [hwnd, state, on_done = std::move(on_done)](sys::HttpResult r) mutable {
        std::wstring error = state->error;
        if (r.cancelled) error = L"cancelled";
        else if (r.status != 200) error = ErrorFrom(r);
        m3e::DCompWindow::PostUiTask(hwnd, [on_done = std::move(on_done), usage = state->usage, error = std::move(error)]() mutable {
            on_done(usage, std::move(error));
        });
    });
}

} // namespace loom::shell
