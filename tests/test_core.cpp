// =============================================================================
//  test_core.cpp  --  core 纯逻辑函数的单测（不碰显示 API）
//  编译: g++ tests/test_core.cpp src/core.cpp -o build/test_core.exe
// =============================================================================
#include "../src/core.h"

#include <cstdio>
#include <string>

static int g_failed = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("FAIL  %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        ++g_failed; \
    } \
} while (0)

static void TestParsePreset()
{
    UINT32 w = 0, h = 0, hz = 0;
    CHECK(ParsePreset(L"1280x882", w, h, hz) && w == 1280 && h == 882 && hz == 0);
    CHECK(ParsePreset(L"1280x882@240", w, h, hz) && w == 1280 && h == 882 && hz == 240);
    CHECK(ParsePreset(L"1280*882", w, h, hz) && w == 1280 && h == 882);
    CHECK(ParsePreset(L"1280 x 882", w, h, hz) && w == 1280 && h == 882);
    CHECK(ParsePreset(L"1568X1080", w, h, hz) && w == 1568 && h == 1080);
    CHECK(!ParsePreset(L"882", w, h, hz));
    CHECK(!ParsePreset(L"x882", w, h, hz));
    CHECK(!ParsePreset(L"0x0", w, h, hz));
    CHECK(!ParsePreset(L"", w, h, hz));
    CHECK(!ParsePreset(L"abc", w, h, hz));
    CHECK(!ParsePreset(L"1280x", w, h, hz));
    // 竖屏写法也是合法输入，解析器不做方向假设
    CHECK(ParsePreset(L"882x1280", w, h, hz) && w == 882 && h == 1280);
}

static void TestMatchesAnyPreset()
{
    std::vector<std::wstring> list{ L"1280x882", L"1568x1080", L"1280x1080@165" };
    CHECK(MatchesAnyPreset(list, 1280, 882));
    CHECK(MatchesAnyPreset(list, 1568, 1080));
    CHECK(MatchesAnyPreset(list, 1280, 1080));
    CHECK(!MatchesAnyPreset(list, 2560, 1600));
    CHECK(!MatchesAnyPreset(list, 0, 0));
    CHECK(!MatchesAnyPreset({}, 1280, 882));    // 空列表永远不命中 -> 日常模式
    // 前缀数字巧合不算命中（1280 != 12800）
    CHECK(!MatchesAnyPreset({ L"12800x1080" }, 1280, 1080));
}

static void TestQuoteArg()
{
    CHECK(QuoteArg(L"C:\\path") == L"\"C:\\path\"");
    CHECK(QuoteArg(L"") == L"\"\"");
    // 尾部反斜杠 + 收尾引号：每个反斜杠要翻倍
    CHECK(QuoteArg(L"C:\\dir\\") == L"\"C:\\dir\\\\\"");
    CHECK(QuoteArg(L"a\\b") == L"\"a\\b\"");
    CHECK(QuoteArg(L"say \"hi\"") == L"\"say \\\"hi\\\"\"");
    CHECK(QuoteArg(L"back\\\"slash") == L"\"back\\\\\\\"slash\"");
}

static void TestTrimLower()
{
    CHECK(TrimW(L"  a b  ") == L"a b");
    CHECK(TrimW(L"\t\r\n") == L"");
    CHECK(LowerW(L"DISPLAY\\TMX") == L"display\\tmx");
}

static void TestFmt()
{
    CHECK(Fmt(L"%u-%s", 12, L"ab") == L"12-ab");
    CHECK(Fmt(L"%d", -7) == L"-7");
}

int main()
{
    TestParsePreset();
    TestMatchesAnyPreset();
    TestQuoteArg();
    TestTrimLower();
    TestFmt();
    if (g_failed == 0) {
        printf("OK: all tests passed\n");
        return 0;
    }
    printf("FAILED: %d assertion(s)\n", g_failed);
    return 1;
}
