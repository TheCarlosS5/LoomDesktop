#pragma once

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace loom::core {

/// Minimal JSON value for web API responses (UTF-8 strings). Parsing never throws: invalid
/// input yields a null value. Lookups on missing keys/indices return a shared null.
class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    static Json Parse(std::string_view text);

    [[nodiscard]] Type type() const noexcept { return type_; }
    [[nodiscard]] bool IsNull() const noexcept { return type_ == Type::Null; }
    [[nodiscard]] bool IsArray() const noexcept { return type_ == Type::Array; }
    [[nodiscard]] bool IsObject() const noexcept { return type_ == Type::Object; }

    [[nodiscard]] const Json& operator[](std::string_view key) const;
    [[nodiscard]] const Json& operator[](size_t index) const;
    [[nodiscard]] size_t size() const noexcept;
    [[nodiscard]] const std::vector<Json>& items() const noexcept { return array_; }
    [[nodiscard]] const std::map<std::string, Json, std::less<>>& members() const noexcept { return object_; }

    [[nodiscard]] std::string str(std::string_view fallback = {}) const;  // numbers are formatted
    [[nodiscard]] std::wstring wstr(std::wstring_view fallback = {}) const;
    [[nodiscard]] double num(double fallback = 0.0) const;
    [[nodiscard]] bool boolean(bool fallback = false) const;

private:
    friend class JsonParser;
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    std::vector<Json> array_;
    std::map<std::string, Json, std::less<>> object_;
};

/// `"..."` with JSON escapes, from UTF-8 or UTF-16 text.
std::string JsonQuote(std::string_view utf8);
std::string JsonQuote(std::wstring_view text);

std::string ToUtf8(std::wstring_view text);
std::wstring FromUtf8(std::string_view text);

} // namespace loom::core
