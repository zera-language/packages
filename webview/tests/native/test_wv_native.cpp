#include "../../src/wv_security.h"
#include "../../src/wv_win32_frameless.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace zwv::sec;

static int g_pass = 0;

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            std::exit(1);                                                  \
        }                                                                  \
        g_pass++;                                                          \
    } while (0)

static void testWildcardMatching() {
    CHECK(wildcardMatch("", "anything"));
    CHECK(wildcardMatch("*", "https://example.com/a/b"));
    CHECK(wildcardMatch("https://*.example.com/*", "https://api.example.com/v1/users"));
    CHECK(!wildcardMatch("https://*.example.com/*", "https://example.com/v1/users"));
    CHECK(wildcardMatch("item-?.json", "item-7.json"));
    CHECK(!wildcardMatch("item-?.json", "item-77.json"));
    CHECK(wildcardMatch("https://127.0.0.1:*/*", "https://127.0.0.1:8080/app.js"));
}

static void testJsIdentifierAndPathSafety() {
    CHECK(isValidJsIdent("saveNote"));
    CHECK(isValidJsIdent("_private_1"));
    CHECK(!isValidJsIdent(""));
    CHECK(!isValidJsIdent("1leadingDigit"));
    CHECK(!isValidJsIdent("bad-name"));
    CHECK(!isValidJsIdent("a.b"));
    CHECK(!isValidJsIdent(std::string(129, 'a')));

    CHECK(isValidDottedJsPath("app.notes.save"));
    CHECK(isValidDottedJsPath("singleFn"));
    CHECK(!isValidDottedJsPath(""));
    CHECK(!isValidDottedJsPath(".leadingDot"));
    CHECK(!isValidDottedJsPath("trailingDot."));
    CHECK(!isValidDottedJsPath("a..b"));
    CHECK(!isValidDottedJsPath("a;alert(1)"));
    CHECK(!isValidDottedJsPath("__proto__"));
    CHECK(!isValidDottedJsPath("app.__proto__.pollute"));
    CHECK(!isValidDottedJsPath("app.constructor.name"));
    CHECK(!isValidDottedJsPath("Window.prototype.foo"));

    CHECK(isReservedBindName("__zeraEmit"));
    CHECK(isReservedBindName("__zeraStartDrag"));
    CHECK(isReservedBindName("__zeraEvalRet"));
    CHECK(isReservedBindName("zera"));
    CHECK(!isReservedBindName("fetchData"));
}

static void testOriginWhitelistPolicy() {
    std::vector<std::string> mapped = { "app.local" };
    std::vector<std::string> trusted = { "http://127.0.0.1:*", "https://trusted.local/*" };

    /* Disabled trusted-origins mode permits all origins */
    CHECK(isOriginAllowedUrl(false, {}, {}, "https://random.example.com"));

    /* Enabled with empty whitelist denies all origins (fail-closed even with mapped hosts) */
    CHECK(!isOriginAllowedUrl(true, {}, {}, "https://example.com"));
    CHECK(!isOriginAllowedUrl(true, {}, mapped, "https://app.local/index.html"));

    /* Non-empty whitelist permits mapped virtual hosts alongside trusted origins */
    CHECK(isOriginAllowedUrl(true, trusted, mapped, "https://app.local/index.html"));
    CHECK(isOriginAllowedUrl(true, trusted, mapped, "https://app.local"));

    /* Host-boundary check prevents spoofed domain prefix bypasses */
    CHECK(!isOriginAllowedUrl(true, trusted, mapped, "https://app.local.evil.com/index.html"));

    /* Explicit patterns */
    CHECK(isOriginAllowedUrl(true, trusted, mapped, "http://127.0.0.1:9000/api"));
    CHECK(isOriginAllowedUrl(true, trusted, mapped, "https://trusted.local/frame"));
    CHECK(!isOriginAllowedUrl(true, trusted, mapped, "https://untrusted.example.com/"));
}

static void testNavigationPolicy() {
    std::vector<std::string> mapped = { "assets.local" };

    /* Empty / about:blank always allowed even under strict lock; data: must NOT bypass allowedUrls */
    CHECK(isNavigationAllowedUrl(true, { "https://only.example/*" }, mapped, ""));
    CHECK(isNavigationAllowedUrl(true, { "https://only.example/*" }, mapped, "about:blank"));
    CHECK(!isNavigationAllowedUrl(true, { "https://only.example/*" }, mapped, "data:text/html,<h1>Hi</h1>"));
    CHECK(isNavigationAllowedUrl(true, { "https://only.example/*", "data:*" }, mapped, "data:text/html,<h1>Hi</h1>"));

    /* blockExternal=true allows loopback + file:// + mapped hosts, blocks remote internet */
    CHECK(isNavigationAllowedUrl(true, {}, mapped, "file:///C:/app/index.html"));
    CHECK(isNavigationAllowedUrl(true, {}, mapped, "http://localhost:3000/home"));
    CHECK(isNavigationAllowedUrl(true, {}, mapped, "https://127.0.0.1:8443/"));
    CHECK(isNavigationAllowedUrl(true, {}, mapped, "https://assets.local/styles.css"));
    CHECK(!isNavigationAllowedUrl(true, {}, mapped, "https://example.com"));
    /* Host-boundary check prevents `localhost.attacker.com` bypass */
    CHECK(!isNavigationAllowedUrl(true, {}, mapped, "https://localhost.attacker.com/login"));
    CHECK(!isNavigationAllowedUrl(true, {}, mapped, "http://127.0.0.1.attacker.com/"));

    /* Custom allowedUrls whitelist overrides default external policy */
    std::vector<std::string> allow = { "https://docs.zera.dev/*" };
    CHECK(isNavigationAllowedUrl(false, allow, mapped, "https://docs.zera.dev/guide"));
    CHECK(!isNavigationAllowedUrl(false, allow, mapped, "http://localhost:3000/"));

    /* Strict scheme hardening: javascript:/vbscript: always blocked; data: cannot bypass allowedUrls */
    CHECK(!isNavigationAllowedUrl(false, {}, {}, "javascript:alert(1)"));
    CHECK(!isNavigationAllowedUrl(false, {}, {}, "JavaScript:void(0)"));
    CHECK(!isNavigationAllowedUrl(false, {}, {}, "vbscript:msgbox(1)"));
    CHECK(!isNavigationAllowedUrl(false, allow, mapped, "data:text/html,<script>alert(1)</script>"));
    CHECK(!isNavigationAllowedUrl(true, false, false, {}, mapped, "data:text/html,<h1>Hi</h1>"));
    CHECK(!isNavigationAllowedUrl(true, false, false, {}, mapped, "file:///C:/Windows/win.ini"));
    CHECK(isNavigationAllowedUrl(true, true, false, {}, mapped, "file:///C:/app/index.html"));
}

static void testHttpHeaderAndStatusValidation() {
    CHECK(clampHttpStatus(200) == 200);
    CHECK(clampHttpStatus(404) == 404);
    CHECK(clampHttpStatus(599) == 599);
    CHECK(clampHttpStatus(99) == 200);
    CHECK(clampHttpStatus(700) == 200);
    CHECK(clampHttpStatus(-1) == 200);

    CHECK(isSafeHttpHeaderName("Content-Type"));
    CHECK(isSafeHttpHeaderName("X-Zera-Version"));
    CHECK(!isSafeHttpHeaderName(""));
    CHECK(!isSafeHttpHeaderName("Bad Name"));
    CHECK(!isSafeHttpHeaderName("Bad:Header"));
    CHECK(!isSafeHttpHeaderName("Bad\r\nHeader"));

    CHECK(isSafeHttpHeaderValue("application/json; charset=utf-8"));
    CHECK(isSafeHttpHeaderValue("https://app.local"));
    CHECK(!isSafeHttpHeaderValue("ok\r\nSet-Cookie: evil=1"));
    CHECK(!isSafeHttpHeaderValue("ok\nEvil: 1"));
    CHECK(!isSafeHttpHeaderValue(std::string("a\0b", 3)));
    CHECK(kMaxIpcPayloadBytes >= 1024 * 1024);
}

#ifdef _WIN32
static void testFramelessWin32GeometryAndStyles() {
    using namespace zwv::win32;

    /* 1. computeWindowStyle preserves resize/Aero Snap capabilities for frameless+resizable */
    LONG_PTR sRes = computeWindowStyle(WS_OVERLAPPEDWINDOW, true, true);
    CHECK((sRes & WS_POPUP) != 0);
    CHECK((sRes & WS_CAPTION) == 0);
    CHECK((sRes & WS_THICKFRAME) != 0);
    CHECK((sRes & WS_MAXIMIZEBOX) != 0);
    CHECK((sRes & WS_MINIMIZEBOX) != 0);
    CHECK((sRes & WS_SYSMENU) != 0);

    /* frameless + non-resizable strips thickframe & maximizebox */
    LONG_PTR sFixed = computeWindowStyle(sRes, true, false);
    CHECK((sFixed & WS_THICKFRAME) == 0);
    CHECK((sFixed & WS_MAXIMIZEBOX) == 0);
    CHECK((sFixed & WS_MINIMIZEBOX) != 0);

    /* Decorated toggle restores caption + overlapped */
    LONG_PTR sDeco = computeWindowStyle(sFixed, false, true);
    CHECK((sDeco & WS_POPUP) == 0);
    CHECK((sDeco & WS_CAPTION) != 0);
    CHECK((sDeco & WS_THICKFRAME) != 0);

    /* 2. Work-area maximize bounds exclude taskbar (supports secondary monitors too) */
    RECT mon = { 1920, 0, 3840, 1080 };
    RECT work = { 1920, 40, 3840, 1032 };
    POINT maxPos{}, maxSize{};
    computeWorkAreaMaxBounds(mon, work, maxPos, maxSize);
    CHECK(maxPos.x == 0 && maxPos.y == 40);
    CHECK(maxSize.x == 1920 && maxSize.y == 992);

    /* 3. Edge/corner hit-test across all 8 borders + interior client */
    RECT wr = { 100, 200, 900, 800 };
    const int b = 8;
    CHECK(framelessEdgeHitTest(102, 202, wr, b) == HTTOPLEFT);
    CHECK(framelessEdgeHitTest(897, 202, wr, b) == HTTOPRIGHT);
    CHECK(framelessEdgeHitTest(102, 797, wr, b) == HTBOTTOMLEFT);
    CHECK(framelessEdgeHitTest(897, 797, wr, b) == HTBOTTOMRIGHT);
    CHECK(framelessEdgeHitTest(103, 500, wr, b) == HTLEFT);
    CHECK(framelessEdgeHitTest(896, 500, wr, b) == HTRIGHT);
    CHECK(framelessEdgeHitTest(500, 203, wr, b) == HTTOP);
    CHECK(framelessEdgeHitTest(500, 796, wr, b) == HTBOTTOM);
    CHECK(framelessEdgeHitTest(500, 500, wr, b) == HTCLIENT);
    CHECK(framelessEdgeHitTest(102, 202, wr, 0) == HTCLIENT);
}
#endif

int main() {
    testWildcardMatching();
    testJsIdentifierAndPathSafety();
    testOriginWhitelistPolicy();
    testNavigationPolicy();
    testHttpHeaderAndStatusValidation();
#ifdef _WIN32
    testFramelessWin32GeometryAndStyles();
#endif
    std::printf("[webview native] %d checks passed.\n", g_pass);
    return 0;
}
