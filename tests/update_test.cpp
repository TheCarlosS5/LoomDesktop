#include "loom/sys/updater.h"

#include <cstdio>
#include <string>

// Explicit checks (not assert): the tests also run in release builds.
static int g_failures = 0;

using namespace loom::sys::update;

static void ExpectOrder(const wchar_t* a, const wchar_t* b, int want) {
    const int got = CompareVersions(ParseVersion(a), ParseVersion(b));
    const int sign = got < 0 ? -1 : got > 0 ? 1 : 0;
    if (sign != want) {
        std::fwprintf(stderr, L"FAIL compare(%ls, %ls) = %d, want %d\n", a, b, sign, want);
        ++g_failures;
    }
}

static void ExpectParse(const wchar_t* text, bool valid, int major, int minor, int patch, const wchar_t* pre) {
    const Version v = ParseVersion(text);
    if (v.valid != valid || (valid && (v.major != major || v.minor != minor || v.patch != patch || v.pre != pre))) {
        std::fwprintf(stderr, L"FAIL parse(%ls)\n", text);
        ++g_failures;
    }
}

static void ExpectNotes(const wchar_t* md, const wchar_t* want) {
    const std::wstring got = PlainNotes(md, 400);
    if (got != want) {
        std::fwprintf(stderr, L"FAIL notes: got [%ls] want [%ls]\n", got.c_str(), want);
        ++g_failures;
    }
}

int main() {
    ExpectParse(L"v1.6.1", true, 1, 6, 1, L"");
    ExpectParse(L"1.7.0-beta.2", true, 1, 7, 0, L"beta.2");
    ExpectParse(L"2.0", true, 2, 0, 0, L"");
    ExpectParse(L"1.7.0+build.5", true, 1, 7, 0, L"");
    ExpectParse(L"latest", false, 0, 0, 0, L"");
    ExpectParse(L"", false, 0, 0, 0, L"");

    for (const auto* bad : {L"1.", L"1..2", L"1.2.3.4", L"2junk", L"2.0-", L"1.7.2-beta..1", L"2.0+",
                            L"1.0+build+bad", L"99999999999999999999999.2"})
        ExpectParse(bad, false, 0, 0, 0, L"");
    ExpectOrder(L"2.0-beta.1000000000000000000000", L"2.0-beta.999999999999999999999", 1);
    ExpectOrder(L"1.6.1", L"1.7.0", -1);
    ExpectOrder(L"v1.7.0", L"1.7.0", 0);
    ExpectOrder(L"1.10.0", L"1.9.9", 1);
    ExpectOrder(L"1.7.0-beta.1", L"1.7.0", -1);
    ExpectOrder(L"1.7.0-beta.10", L"1.7.0-beta.9", 1);
    ExpectOrder(L"1.7.0-alpha", L"1.7.0-beta", -1);
    ExpectOrder(L"1.7.0-1", L"1.7.0-alpha", -1);
    ExpectOrder(L"2.0.0", L"1.99.99", 1);

    if (!ParseVersion(CurrentVersionText()).valid) {
        std::fwprintf(stderr, L"FAIL current version %ls does not parse\n", CurrentVersionText());
        ++g_failures;
    }

    ExpectNotes(L"## LoomDesktop v1.7\n\n### Fixes\n- **Dock:** opens [Task Manager](https://x) again\n  - nested `code`\n\n\n- done",
                L"LoomDesktop v1.7\n\nFixes\n• Dock: opens Task Manager again\n   • nested code\n\n• done");

    if (g_failures == 0) std::fwprintf(stdout, L"update_test: all passed\n");
    return g_failures == 0 ? 0 : 1;
}
