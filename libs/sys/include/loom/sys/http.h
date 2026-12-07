#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

namespace loom::sys {

struct HttpRequest {
    std::wstring method = L"GET";
    std::wstring url;
    std::wstring headers;  // "Name: value\r\n" lines
    std::string body;
};

struct HttpResult {
    int status = 0;        // 0 when the request failed before a response
    std::string body;      // accumulated unless streamed through on_chunk
    std::wstring error;
    bool cancelled = false;
};

/// Handle to an in-flight request. Cancel() aborts it from any thread.
class HttpCall {
public:
    void Cancel();
    [[nodiscard]] bool Cancelled() const noexcept { return cancelled_.load(); }

private:
    friend void RunHttpCall(std::shared_ptr<HttpCall>, HttpRequest, std::function<void(std::string_view)>,
                            std::function<void(HttpResult)>);
    std::atomic<bool> cancelled_{false};
    std::mutex mutex_;
    void* request_ = nullptr;  // HINTERNET while running
};

/// Runs the request on its own worker thread (COM MTA initialized, so callbacks may use WIC).
/// `on_chunk`, when set, receives the body as it arrives (server-sent events) instead of it
/// being accumulated. Both callbacks run on the worker thread: hand results to the UI thread
/// with PostMessage and never capture objects that may be destroyed meanwhile.
std::shared_ptr<HttpCall> HttpStart(HttpRequest request, std::function<void(std::string_view)> on_chunk,
                                    std::function<void(HttpResult)> on_done);

/// Percent-encodes a query component (UTF-8).
std::wstring UrlEncode(std::wstring_view text);

} // namespace loom::sys
