#include "loom/core/calc.h"

#include <cmath>
#include <cstdio>
#include <cwctype>

namespace loom::core {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kE = 2.71828182845904523536;

class Parser {
public:
    Parser(std::wstring_view text, bool comma_decimal) : s_(text), comma_decimal_(comma_decimal) {}

    std::optional<double> Run() {
        auto v = Expr();
        Skip();
        if (!v || pos_ != s_.size() || !std::isfinite(*v)) return std::nullopt;
        return v;
    }

private:
    void Skip() {
        while (pos_ < s_.size() && std::iswspace(s_[pos_])) ++pos_;
    }
    bool Eat(wchar_t c) {
        Skip();
        if (pos_ < s_.size() && s_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }
    [[nodiscard]] wchar_t Peek() {
        Skip();
        return pos_ < s_.size() ? s_[pos_] : 0;
    }

    // expr := term (('+'|'-') term)*
    std::optional<double> Expr() {
        auto v = Term();
        while (v) {
            if (Eat(L'+')) {
                auto r = Term();
                if (!r) return std::nullopt;
                *v += *r;
            } else if (Eat(L'-') || Eat(L'−')) {
                auto r = Term();
                if (!r) return std::nullopt;
                *v -= *r;
            } else {
                break;
            }
        }
        return v;
    }

    // term := unary (('*'|'/'|'%'|implicit) unary)*
    std::optional<double> Term() {
        auto v = Unary();
        while (v) {
            const wchar_t c = Peek();
            if (c == L'*' || c == L'x' || c == L'×') {
                // "x" is multiplication only between operands ("2x3"), never a name start like "exp".
                if (c == L'x' && pos_ + 1 < s_.size() && std::iswalpha(s_[pos_ + 1])) break;
                ++pos_;
                auto r = Unary();
                if (!r) return std::nullopt;
                *v *= *r;
            } else if (c == L'/' || c == L'÷') {
                ++pos_;
                auto r = Unary();
                if (!r || *r == 0.0) return std::nullopt;
                *v /= *r;
            } else if (c == L'%') {
                ++pos_;
                // "50%" alone is a percentage; "7 % 3" is the remainder.
                const wchar_t n = Peek();
                if (n == 0 || n == L')' || n == L'+' || n == L'-' || n == L'*' || n == L'/') {
                    *v /= 100.0;
                    continue;
                }
                auto r = Unary();
                if (!r || *r == 0.0) return std::nullopt;
                *v = std::fmod(*v, *r);
            } else if (c == L'(' || (std::iswalpha(c) && c != L'x' && c != L'e') || (c == L'e' && IsConstantE())) {
                auto r = Unary();  // implicit multiplication: 2(3), 2pi, 3sqrt(4)
                if (!r) return std::nullopt;
                *v *= *r;
            } else {
                break;
            }
        }
        return v;
    }

    bool IsConstantE() const {
        // "e" alone (not "exp"): next char after 'e' is not a letter.
        const size_t next = pos_ + 1;
        return next >= s_.size() || !std::iswalpha(s_[next]);
    }

    // unary := ('-'|'+') unary | power
    std::optional<double> Unary() {
        if (Eat(L'-') || Eat(L'−')) {
            auto v = Unary();
            if (!v) return std::nullopt;
            return -*v;
        }
        if (Eat(L'+')) return Unary();
        return Power();
    }

    // power := primary ('^' unary)?   (right associative)
    std::optional<double> Power() {
        auto base = Primary();
        if (!base) return std::nullopt;
        if (Eat(L'^')) {
            auto exp = Unary();
            if (!exp) return std::nullopt;
            return std::pow(*base, *exp);
        }
        return base;
    }

    std::optional<double> Primary() {
        Skip();
        if (pos_ >= s_.size()) return std::nullopt;
        const wchar_t c = s_[pos_];
        if (c == L'(') {
            ++pos_;
            auto v = Expr();
            if (!v || !Eat(L')')) return std::nullopt;
            return v;
        }
        if (std::iswdigit(c) || c == L'.' || (comma_decimal_ && c == L',')) return Number();
        if (std::iswalpha(c) || c == L'π' || c == L'√') return Name();
        return std::nullopt;
    }

    std::optional<double> Number() {
        std::string digits;
        bool dot = false;
        while (pos_ < s_.size()) {
            const wchar_t c = s_[pos_];
            if (std::iswdigit(c)) {
                digits.push_back(static_cast<char>(c));
            } else if ((c == L'.' || (comma_decimal_ && c == L',')) && !dot) {
                dot = true;
                digits.push_back('.');
            } else if (c == L'_' || (!comma_decimal_ && c == L',')) {
                // thousands separators: 1,000 or 1_000
            } else {
                break;
            }
            ++pos_;
        }
        if (digits.empty() || digits == ".") return std::nullopt;
        return std::strtod(digits.c_str(), nullptr);
    }

    std::optional<double> Name() {
        if (s_[pos_] == L'π') {
            ++pos_;
            return kPi;
        }
        std::wstring name;
        if (s_[pos_] == L'√') {
            ++pos_;
            name = L"sqrt";
        } else {
            while (pos_ < s_.size() && std::iswalpha(s_[pos_])) name.push_back(static_cast<wchar_t>(std::towlower(s_[pos_++])));
        }
        if (name == L"pi") return kPi;
        if (name == L"e") return kE;
        double (*fn)(double) = nullptr;
        if (name == L"sqrt" || name == L"raiz") fn = [](double v) { return std::sqrt(v); };
        else if (name == L"abs") fn = [](double v) { return std::fabs(v); };
        else if (name == L"sin" || name == L"sen") fn = [](double v) { return std::sin(v); };
        else if (name == L"cos") fn = [](double v) { return std::cos(v); };
        else if (name == L"tan") fn = [](double v) { return std::tan(v); };
        else if (name == L"asin") fn = [](double v) { return std::asin(v); };
        else if (name == L"acos") fn = [](double v) { return std::acos(v); };
        else if (name == L"atan") fn = [](double v) { return std::atan(v); };
        else if (name == L"ln") fn = [](double v) { return std::log(v); };
        else if (name == L"log") fn = [](double v) { return std::log10(v); };
        else if (name == L"exp") fn = [](double v) { return std::exp(v); };
        else if (name == L"round") fn = [](double v) { return std::round(v); };
        else if (name == L"floor") fn = [](double v) { return std::floor(v); };
        else if (name == L"ceil") fn = [](double v) { return std::ceil(v); };
        if (!fn) return std::nullopt;
        // Function argument: parenthesized expression or a single power term ("sqrt 16", "√2").
        auto arg = Peek() == L'(' ? Primary() : Power();
        if (!arg) return std::nullopt;
        return fn(*arg);
    }

    std::wstring_view s_;
    size_t pos_ = 0;
    bool comma_decimal_ = false;
};

} // namespace

std::optional<double> EvaluateExpression(std::wstring_view text) {
    while (!text.empty() && (std::iswspace(text.back()) || text.back() == L'=')) text.remove_suffix(1);
    if (text.empty()) return std::nullopt;
    const bool comma_decimal = text.find(L'.') == std::wstring_view::npos;
    return Parser(text, comma_decimal).Run();
}

bool LooksLikeMath(std::wstring_view text) {
    bool operand = false, op = false;
    for (size_t i = 0; i < text.size(); ++i) {
        const wchar_t c = text[i];
        if (std::iswdigit(c) || c == L'π') operand = true;
        if (wcschr(L"+-*/%^()×÷√−", c)) op = true;
    }
    for (const wchar_t* fn : {L"sqrt", L"sin", L"cos", L"tan", L"log", L"ln(", L"abs", L"pi", L"exp", L"raiz"}) {
        if (text.find(fn) != std::wstring_view::npos) op = operand = true;
    }
    if (!op && operand) {
        // "2x3": x between digits.
        for (size_t i = 1; i + 1 < text.size(); ++i) {
            if ((text[i] == L'x' || text[i] == L'X') && std::iswdigit(text[i - 1]) && std::iswdigit(text[i + 1])) op = true;
        }
    }
    return operand && op;
}

std::wstring FormatNumber(double value) {
    if (std::fabs(value) < 1e-12) value = 0.0;
    wchar_t buf[64];
    swprintf_s(buf, L"%.12g", value);
    return buf;
}

} // namespace loom::core
