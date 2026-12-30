#include "../../src/wv_security.h"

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

    /* Local documents always allowed even under strict lock */
    CHECK(isNavigationAllowedUrl(true, { "https://only.example/*" }, mapped, ""));
    CHECK(isNavigationAllowedUrl(true, { "https://only.example/*" }, mapped, "about:blank"));
    CHECK(isNavigationAllowedUrl(true, { "https://only.example/*" }, mapped, "data:text/html,<h1>Hi</h1>"));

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
}

int main() {
    testWildcardMatching();
    testJsIdentifierAndPathSafety();
    testOriginWhitelistPolicy();
    testNavigationPolicy();
    std::printf("[webview native] %d checks passed.\n", g_pass);
    return 0;
}
