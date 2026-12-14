#include "loom/core/json.h"

#include <windows.h>

#include <cctype>
#include <charconv>
#include <cstdio>

namespace loom::core {

namespace {
const Json& NullJson() {
    static const Json null;
    return null;
}

void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}
} // namespace

class JsonParser {
public:
    explicit JsonParser(std::string_view s) : s_(s) {}

    bool ParseValue(Json& out, int depth) {
        if (depth > 128) return false;
        SkipWs();
        if (pos_ >= s_.size()) return false;
        const char c = s_[pos_];
        if (c == '{') return ParseObject(out, depth);
        if (c == '[') return ParseArray(out, depth);
        if (c == '"') {
            out.type_ = Json::Type::String;
            return ParseString(out.string_);
        }
        if (c == 't' && s_.substr(pos_, 4) == "true") { pos_ += 4; out.type_ = Json::Type::Bool; out.bool_ = true; return true; }
        if (c == 'f' && s_.substr(pos_, 5) == "false") { pos_ += 5; out.type_ = Json::Type::Bool; out.bool_ = false; return true; }
        if (c == 'n' && s_.substr(pos_, 4) == "null") { pos_ += 4; out.type_ = Json::Type::Null; return true; }
        return ParseNumber(out);
    }

    void SkipWs() {
        while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r')) ++pos_;
    }
    [[nodiscard]] size_t pos() const { return pos_; }

private:
    bool ParseObject(Json& out, int depth) {
        out.type_ = Json::Type::Object;
        ++pos_;
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return true; }
        for (;;) {
            SkipWs();
            std::string key;
            if (pos_ >= s_.size() || s_[pos_] != '"' || !ParseString(key)) return false;
            SkipWs();
            if (pos_ >= s_.size() || s_[pos_] != ':') return false;
            ++pos_;
            Json value;
            if (!ParseValue(value, depth + 1)) return false;
            out.object_.insert_or_assign(std::move(key), std::move(value));
            SkipWs();
            if (pos_ < s_.size() && s_[pos_] == ',') { ++pos_; continue; }
            if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return true; }
            return false;
        }
    }

    bool ParseArray(Json& out, int depth) {
        out.type_ = Json::Type::Array;
        ++pos_;
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return true; }
        for (;;) {
            Json value;
            if (!ParseValue(value, depth + 1)) return false;
            out.array_.push_back(std::move(value));
            SkipWs();
            if (pos_ < s_.size() && s_[pos_] == ',') { ++pos_; continue; }
            if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return true; }
            return false;
        }
    }

    bool Hex4(uint32_t& v) {
        if (pos_ + 4 > s_.size()) return false;
        v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool ParseString(std::string& out) {
        ++pos_;  // opening quote
        while (pos_ < s_.size()) {
            const char c = s_[pos_++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c != '\\') { out += c; continue; }
            if (pos_ >= s_.size()) return false;
            const char e = s_[pos_++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!Hex4(cp)) return false;
                    if (cp >= 0xDC00 && cp <= 0xDFFF) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (s_.substr(pos_, 2) != "\\u") return false;
                        pos_ += 2;
                        uint32_t lo = 0;
                        if (!Hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) return false;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    AppendUtf8(out, cp);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }

    bool ParseNumber(Json& out) {
        const size_t start = pos_;
        while (pos_ < s_.size() && (std::isdigit(static_cast<unsigned char>(s_[pos_])) || s_[pos_] == '-' ||
                                    s_[pos_] == '+' || s_[pos_] == '.' || s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
        }
        if (start == pos_) return false;
        auto token = s_.substr(start, pos_ - start);
        if (token.front() == '-') token.remove_prefix(1);
        if (token.empty() || token.front() < '0' || token.front() > '9') return false;
        if (token.front() == '0' && token.size() > 1 && token[1] >= '0' && token[1] <= '9') return false;
        const auto dot = token.find('.');
        if (dot != token.npos && (dot + 1 == token.size() || token[dot + 1] < '0' || token[dot + 1] > '9')) return false;
        double v = 0.0;
        const auto res = std::from_chars(s_.data() + start, s_.data() + pos_, v);
        if (res.ec != std::errc() || res.ptr != s_.data() + pos_) return false;
        out.type_ = Json::Type::Number;
        out.number_ = v;
        return true;
    }

    std::string_view s_;
    size_t pos_ = 0;
};

Json Json::Parse(std::string_view text) {
    Json out;
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    JsonParser parser(text);
    if (!parser.ParseValue(out, 0)) return Json{};
    parser.SkipWs();
    if (parser.pos() != text.size()) return Json{};
    return out;
}

const Json& Json::operator[](std::string_view key) const {
    if (type_ != Type::Object) return NullJson();
    const auto it = object_.find(key);
    return it == object_.end() ? NullJson() : it->second;
}

const Json& Json::operator[](size_t index) const {
    if (type_ != Type::Array || index >= array_.size()) return NullJson();
    return array_[index];
}

size_t Json::size() const noexcept {
    if (type_ == Type::Array) return array_.size();
    if (type_ == Type::Object) return object_.size();
    return 0;
}

std::string Json::str(std::string_view fallback) const {
    if (type_ == Type::String) return string_;
    if (type_ == Type::Number) {
        char buf[32]{};
        if (number_ >= -0x1p63 && number_ < 0x1p63 &&
            number_ == static_cast<double>(static_cast<long long>(number_))) {
            std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(number_));
        } else {
            std::snprintf(buf, sizeof(buf), "%g", number_);
        }
        return buf;
    }
    return std::string(fallback);
}

std::wstring Json::wstr(std::wstring_view fallback) const {
    if (type_ == Type::String || type_ == Type::Number) return FromUtf8(str());
    return std::wstring(fallback);
}

double Json::num(double fallback) const {
    if (type_ == Type::Number) return number_;
    if (type_ == Type::String) {
        double v = fallback;
        std::from_chars(string_.data(), string_.data() + string_.size(), v);
        return v;
    }
    return fallback;
}

bool Json::boolean(bool fallback) const {
    return type_ == Type::Bool ? bool_ : fallback;
}

std::string JsonQuote(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    out += '"';
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += ch;
                }
        }
    }
    out += '"';
    return out;
}

std::string JsonQuote(std::wstring_view text) {
    return JsonQuote(ToUtf8(text));
}

std::string ToUtf8(std::wstring_view w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring FromUtf8(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

} // namespace loom::core
