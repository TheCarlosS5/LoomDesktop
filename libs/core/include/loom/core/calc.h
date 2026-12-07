#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace loom::core {

/// Evaluates a calculator expression for the launcher: + - * / % ^, parentheses, unary
/// minus, implicit multiplication ("2(3+4)", "2pi"), constants pi and e, and the functions
/// sqrt, abs, sin, cos, tan, asin, acos, atan, ln, log (base 10), exp, round, floor, ceil.
/// Accepts "x" or "×" for multiplication, "÷" for division, and a decimal comma when the
/// expression has no dot. Returns nothing unless the whole text parses to a finite number.
std::optional<double> EvaluateExpression(std::wstring_view text);

/// Whether the text is worth evaluating at all: it has a digit or constant and an operator
/// or function, so a plain "12" or an app name is not shown as a math result.
bool LooksLikeMath(std::wstring_view text);

/// Up to 12 significant digits, no trailing zeros ("0.1+0.2" -> "0.3").
std::wstring FormatNumber(double value);

} // namespace loom::core
