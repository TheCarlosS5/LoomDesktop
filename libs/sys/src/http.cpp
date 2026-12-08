#include "loom/sys/http.h"
#include "loom/core/json.h"

#include <windows.h>
#include <objbase.h>
#include <winhttp.h>

#include <thread>
#include <vector>

namespace loom::sys {

namespace {

HINTERNET Session() {
    // One session for the process; WinHTTP handles are thread-safe. A generic agent string:
    // nothing about the user goes out with requests.
    static HINTERNET session = [] {
        HINTERNET s = WinHttpOpen(L"LoomDesktop/0.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                  WINHTTP_NO_PROXY_BYPASS, 0);
        if (s) {
            // gzip only: WinHTTP's "deflate" decoder expects raw deflate, and servers that send
            // zlib-wrapped deflate (open-meteo.com) make every read fail with E_ABORT.
            DWORD decompression = WINHTTP_DECOMPRESSION_FLAG_GZIP;
            WinHttpSetOption(s, WINHTTP_OPTION_DECOMPRESSION, &decompression, sizeof(decompression));
            DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
            WinHttpSetOption(s, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
            WinHttpSetTimeouts(s, 10000, 10000, 15000, 120000);
        }
        return s;
    }();
    return session;
}

std::wstring ErrorText(DWORD code) {
    wchar_t buf[256]{};
    HMODULE winhttp = GetModuleHandleW(L"winhttp.dll");
    FormatMessageW(FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, winhttp,
                   code, 0, buf, 256, nullptr);
    std::wstring text = buf;
    while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r' || text.back() == L' ')) text.pop_back();
    if (text.empty()) text = L"error " + std::to_wstring(code);
    return text;
}

} // namespace

void HttpCall::Cancel() {
    cancelled_ = true;
    std::lock_guard lock(mutex_);
    if (request_) {
        WinHttpCloseHandle(static_cast<HINTERNET>(request_));  // unblocks the worker's pending call
        request_ = nullptr;
    }
}

void RunHttpCall(std::shared_ptr<HttpCall> call, HttpRequest req, std::function<void(std::string_view)> on_chunk,
                 std::function<void(HttpResult)> on_done) {
    HttpResult result;
    auto finish = [&] {
        result.cancelled = call->Cancelled();
        if (on_done) on_done(std::move(result));
    };

    URL_COMPONENTS parts{sizeof(parts)};
    wchar_t host[256]{};
    std::vector<wchar_t> path(req.url.size() + 1);
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path.data();
    parts.dwUrlPathLength = static_cast<DWORD>(path.size());
    wchar_t extra[4096]{};
    parts.lpszExtraInfo = extra;
    parts.dwExtraInfoLength = 4096;
    if (!Session() || !WinHttpCrackUrl(req.url.c_str(), 0, 0, &parts)) {
        result.error = L"invalid URL";
        return finish();
    }
    std::wstring object = std::wstring(parts.lpszUrlPath, parts.dwUrlPathLength) +
                          std::wstring(parts.lpszExtraInfo, parts.dwExtraInfoLength);

    HINTERNET connect = WinHttpConnect(Session(), host, parts.nPort, 0);
    if (!connect) {
        result.error = ErrorText(GetLastError());
        return finish();
    }
    const DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connect, req.method.c_str(), object.c_str(), nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!request) {
        result.error = ErrorText(GetLastError());
        WinHttpCloseHandle(connect);
        return finish();
    }
    {
        std::lock_guard lock(call->mutex_);
        if (call->Cancelled()) {
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            return finish();
        }
        call->request_ = request;
    }

    bool ok = WinHttpSendRequest(request, req.headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : req.headers.c_str(),
                                 req.headers.empty() ? 0 : static_cast<DWORD>(-1L),
                                 req.body.empty() ? WINHTTP_NO_REQUEST_DATA : req.body.data(),
                                 static_cast<DWORD>(req.body.size()), static_cast<DWORD>(req.body.size()), 0) &&
              WinHttpReceiveResponse(request, nullptr);
    if (ok) {
        DWORD status = 0, size = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &status, &size, WINHTTP_NO_HEADER_INDEX);
        result.status = static_cast<int>(status);
        std::vector<char> buffer(16 * 1024);
        for (;;) {
            DWORD read = 0;
            if (!WinHttpReadData(request, buffer.data(), static_cast<DWORD>(buffer.size()), &read)) {
                ok = false;
                break;
            }
            if (read == 0) break;
            // Errors carry their JSON body: always keep it so callers can explain them.
            if (on_chunk && result.status < 400) on_chunk(std::string_view(buffer.data(), read));
            else result.body.append(buffer.data(), read);
            if (result.body.size() > 64u * 1024 * 1024) {
                result.error = L"response too large";
                break;
            }
        }
    }
    if (!ok && !call->Cancelled()) result.error = ErrorText(GetLastError());

    {
        std::lock_guard lock(call->mutex_);
        if (call->request_) WinHttpCloseHandle(static_cast<HINTERNET>(call->request_));
        call->request_ = nullptr;
    }
    WinHttpCloseHandle(connect);
    finish();
}

std::shared_ptr<HttpCall> HttpStart(HttpRequest request, std::function<void(std::string_view)> on_chunk,
                                    std::function<void(HttpResult)> on_done) {
    auto call = std::make_shared<HttpCall>();
    std::thread([call, request = std::move(request), on_chunk = std::move(on_chunk), on_done = std::move(on_done)]() mutable {
        const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        RunHttpCall(call, std::move(request), std::move(on_chunk), std::move(on_done));
        if (SUCCEEDED(co)) CoUninitialize();
    }).detach();
    return call;
}

std::wstring UrlEncode(std::wstring_view text) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::wstring out;
    for (const unsigned char c : loom::core::ToUtf8(text)) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~') {
            out += static_cast<wchar_t>(c);
        } else {
            out += L'%';
            out += static_cast<wchar_t>(kHex[c >> 4]);
            out += static_cast<wchar_t>(kHex[c & 15]);
        }
    }
    return out;
}

} // namespace loom::sys
