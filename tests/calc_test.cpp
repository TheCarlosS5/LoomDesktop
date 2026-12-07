#include "loom/core/calc.h"

#include <cmath>
#include <algorithm>
#include <cstdio>

// Explicit checks (not assert): the tests also run in release builds.
static int g_failures = 0;

static void ExpectValue(const wchar_t* expr, double want) {
    const auto got = loom::core::EvaluateExpression(expr);
    if (!got || std::fabs(*got - want) > 1e-9 * std::max(1.0, std::fabs(want))) {
        std::fwprintf(stderr, L"FAIL %ls: got %ls, want %g\n", expr, got ? std::to_wstring(*got).c_str() : L"(none)", want);
        ++g_failures;
    }
}

static void ExpectNone(const wchar_t* expr) {
    if (const auto got = loom::core::EvaluateExpression(expr)) {
        std::fwprintf(stderr, L"FAIL %ls: expected no value, got %g\n", expr, *got);
        ++g_failures;
    }
}

static void ExpectMath(const wchar_t* text, bool want) {
    if (loom::core::LooksLikeMath(text) != want) {
        std::fwprintf(stderr, L"FAIL LooksLikeMath(%ls) != %d\n", text, want);
        ++g_failures;
    }
}

int main() {
    ExpectValue(L"1+2*3", 7);
    ExpectValue(L"(1+2)*3", 9);
    ExpectValue(L"2^3^2", 512);
    ExpectValue(L"-2^2", -4);
    ExpectValue(L"10/4", 2.5);
    ExpectValue(L"7 % 3", 1);
    ExpectValue(L"50%", 0.5);
    ExpectValue(L"200*15%", 30);
    ExpectValue(L"2(3+4)", 14);
    ExpectValue(L"2pi", 2 * 3.14159265358979323846);
    ExpectValue(L"sqrt(16)+1", 5);
    ExpectValue(L"√9", 3);
    ExpectValue(L"3x4", 12);
    ExpectValue(L"6÷3", 2);
    ExpectValue(L"1,5*2", 3);       // decimal comma
    ExpectValue(L"1,000+1.5", 1001.5);  // thousands comma when a dot is present
    ExpectValue(L"log(1000)", 3);
    ExpectValue(L"ln(e)", 1);
    ExpectValue(L"exp(0)", 1);
    ExpectValue(L"2+3=", 5);
    ExpectNone(L"");
    ExpectNone(L"1/0");
    ExpectNone(L"chrome");
    ExpectNone(L"2+");
    ExpectNone(L"(1+2");
    ExpectNone(L"foo(2)");
    ExpectMath(L"2+2", true);
    ExpectMath(L"12", false);
    ExpectMath(L"firefox", false);
    ExpectMath(L"sqrt 2", true);
    ExpectMath(L"3x4", true);
    if (loom::core::FormatNumber(0.1 + 0.2) != L"0.3") {
        std::fwprintf(stderr, L"FAIL FormatNumber(0.1+0.2) = %ls\n", loom::core::FormatNumber(0.1 + 0.2).c_str());
        ++g_failures;
    }
    if (g_failures == 0) std::puts("calc_test: all passed");
    return g_failures == 0 ? 0 : 1;
}
