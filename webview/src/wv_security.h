#pragma once

#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace zwv {
namespace sec {

constexpr size_t kMaxIpcPayloadBytes = 4u * 1024u * 1024u; // 4 MiB ceiling per IPC JSON payload.

inline int clampHttpStatus(int status) {
    return (status >= 100 && status <= 599) ? status : 200;
}

inline bool isSafeHttpHeaderName(const std::string& name) {
    if (name.empty() || name.size() > 128) return false;
    for (unsigned char c : name) {
        if (c <= 0x20 || c >= 0x7F) return false;
        if (c == ':' || c == '(' || c == ')' || c == '<' || c == '>' || c == '@' ||
            c == ',' || c == ';' || c == '\\' || c == '"' || c == '/' || c == '[' ||
            c == ']' || c == '?' || c == '=' || c == '{' || c == '}') {
            return false;
        }
    }
    return true;
}

inline bool isSafeHttpHeaderValue(const std::string& value) {
    if (value.size() > 8192) return false;
    for (unsigned char c : value) {
        if (c == '\r' || c == '\n' || c == '\0') return false;
        if (c < 0x20 && c != '\t') return false;
    }
    return true;
}

inline bool wildcardMatch(const std::string& pattern, const std::string& text) {
    if (pattern.empty() || pattern == "*") return true;
    size_t p = 0, t = 0, starP = std::string::npos, starT = 0;
    while (t < text.size()) {
        if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == text[t])) {
            p++;
            t++;
        } else if (p < pattern.size() && pattern[p] == '*') {
            starP = p++;
            starT = t;
        } else if (starP != std::string::npos) {
            p = starP + 1;
            t = ++starT;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*') p++;
    return p == pattern.size();
}

inline bool isValidJsIdent(const std::string& s) {
    if (s.empty() || s.size() > 128) return false;
    unsigned char c0 = static_cast<unsigned char>(s[0]);
    if (!((c0 >= 'a' && c0 <= 'z') || (c0 >= 'A' && c0 <= 'Z') || c0 == '_')) return false;
    for (size_t i = 1; i < s.size(); i++) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) {
            return false;
        }
    }
    return true;
}

inline bool isValidDottedJsPath(const std::string& path) {
    if (path.empty() || path.size() > 256) return false;
    size_t start = 0;
    while (start <= path.size()) {
        size_t dot = path.find('.', start);
        std::string seg = (dot == std::string::npos) ? path.substr(start) : path.substr(start, dot - start);
        if (!isValidJsIdent(seg)) return false;
        if (seg == "__proto__" || seg == "constructor" || seg == "prototype") return false;
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    return true;
}

inline bool isReservedBindName(const std::string& name) {
    return name == "__zeraEmit" || name == "__zeraStartDrag" ||
           name == "__zeraEvalRet" || name == "zera";
}

inline bool startsWithInsensitive(const std::string& s, const char* prefix) {
    size_t plen = std::strlen(prefix);
    if (s.size() < plen) return false;
    for (size_t i = 0; i < plen; i++) {
        if (std::tolower(static_cast<unsigned char>(s[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

// Match an origin/host prefix and verify host boundary (prevents `localhost.evil.com`).
inline bool matchesHostBase(const std::string& url, const std::string& originBase) {
    if (url.size() < originBase.size()) return false;
    if (!startsWithInsensitive(url, originBase.c_str())) return false;
    if (url.size() == originBase.size()) return true;
    char next = url[originBase.size()];
    return next == '/' || next == ':' || next == '?' || next == '#';
}

inline bool matchesAnyPattern(const std::string& url, const std::vector<std::string>& patterns) {
    for (const auto& pat : patterns) {
        if (wildcardMatch(pat, url)) return true;
    }
    return false;
}

inline bool matchesMappedHost(const std::string& url, const std::vector<std::string>& mappedHosts) {
    for (const auto& host : mappedHosts) {
        if (host.empty()) continue;
        if (matchesHostBase(url, "https://" + host)) return true;
    }
    return false;
}

inline bool isOriginAllowedUrl(bool trustedOriginsEnabled,
                               const std::vector<std::string>& trustedOrigins,
                               const std::vector<std::string>& mappedHosts,
                               const std::string& url) {
    if (!trustedOriginsEnabled) return true;
    if (trustedOrigins.empty()) return false;
    if (matchesAnyPattern(url, trustedOrigins)) return true;
    return matchesMappedHost(url, mappedHosts);
}

inline bool isNavigationAllowedUrl(bool blockExternal,
                                   bool allowFileNavigation,
                                   bool allowDataNavigation,
                                   const std::vector<std::string>& allowedUrls,
                                   const std::vector<std::string>& mappedHosts,
                                   const std::string& url) {
    if (url.empty() || url == "about:blank") {
        return true;
    }
    if (startsWithInsensitive(url, "javascript:") || startsWithInsensitive(url, "vbscript:")) {
        return false;
    }
    if (!allowedUrls.empty()) {
        return matchesAnyPattern(url, allowedUrls);
    }
    if (startsWithInsensitive(url, "data:")) {
        return allowDataNavigation;
    }
    if (startsWithInsensitive(url, "file://")) {
        return !blockExternal ? true : allowFileNavigation;
    }
    if (!blockExternal) return true;

    if (matchesHostBase(url, "http://localhost") ||
        matchesHostBase(url, "https://localhost") ||
        matchesHostBase(url, "http://127.0.0.1") ||
        matchesHostBase(url, "https://127.0.0.1")) {
        return true;
    }
    return matchesMappedHost(url, mappedHosts);
}

inline bool isNavigationAllowedUrl(bool blockExternal,
                                   const std::vector<std::string>& allowedUrls,
                                   const std::vector<std::string>& mappedHosts,
                                   const std::string& url) {
    return isNavigationAllowedUrl(blockExternal, true, !blockExternal, allowedUrls, mappedHosts, url);
}

} // namespace sec
} // namespace zwv
