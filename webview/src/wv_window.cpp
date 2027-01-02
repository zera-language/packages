#include "wv_backend.h"
#include "wv_security.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <limits.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace zwv {

using sec::wildcardMatch;
using sec::isValidJsIdent;
using sec::isValidDottedJsPath;
using sec::isReservedBindName;
using sec::startsWithInsensitive;

static std::vector<std::string> collectMappedHosts(const WinEntry* e) {
    std::vector<std::string> hosts;
    if (!e) return hosts;
    hosts.reserve(e->folderMappings.size());
    for (const auto& fm : e->folderMappings) {
        hosts.push_back(fm.host);
    }
    return hosts;
}

static bool isOriginAllowed(WinEntry* e, const std::string& url) {
    if (!e) return true;
    return sec::isOriginAllowedUrl(e->trustedOriginsEnabled, e->trustedOrigins,
                                   collectMappedHosts(e), url);
}

static std::vector<std::string> readStringArrayOption(zeraValue map, const char* key) {
    std::vector<std::string> out;
    if (!zera_isMap(map)) return out;
    zeraValue arr = ZERA_NULL_VAL;
    if (!zera_mapGetStr(map, key, &arr) || !zera_isArray(arr)) return out;
    int n = zera_arrayLength(arr);
    for (int i = 0; i < n; i++) {
        zeraValue item = zera_arrayGet(arr, i);
        if (zera_isString(item)) {
            const char* s = zera_asCString(item);
            int len = zera_stringLength(item);
            if (s && len > 0) out.emplace_back(s, static_cast<size_t>(len));
        }
    }
    return out;
}

static std::string buildSafeHttpResponseHeaders(WinEntry* win, zeraValue respVal, const std::string& defaultCtype) {
    std::string ctype = sec::isSafeHttpHeaderValue(defaultCtype)
                            ? defaultCtype
                            : "text/plain; charset=utf-8";
    bool hasCustomContentType = false;
    bool hasCustomCors = false;
    std::string extraHeaders;

    zeraValue hdrPairs = ZERA_NULL_VAL;
    if (zera_isMap(respVal) && zera_mapGetStr(respVal, "_headerPairs", &hdrPairs) && zera_isArray(hdrPairs)) {
        int n = zera_arrayLength(hdrPairs);
        for (int i = 0; i < n; i++) {
            zeraValue pair = zera_arrayGet(hdrPairs, i);
            if (!zera_isArray(pair) || zera_arrayLength(pair) < 2) continue;
            zeraValue kv = zera_arrayGet(pair, 0);
            zeraValue vv = zera_arrayGet(pair, 1);
            if (!zera_isString(kv) || !zera_isString(vv)) continue;

            const char* ks = zera_asCString(kv);
            int klen = zera_stringLength(kv);
            if (!ks || klen <= 0) continue;
            std::string hName(ks, static_cast<size_t>(klen));
            if (!sec::isSafeHttpHeaderName(hName)) continue;

            const char* vs = zera_asCString(vv);
            int vlen = zera_stringLength(vv);
            std::string hVal(vs ? vs : "", vlen > 0 ? static_cast<size_t>(vlen) : 0);
            if (!sec::isSafeHttpHeaderValue(hVal)) continue;

            if (startsWithInsensitive(hName, "content-type") && hName.size() == 12) {
                hasCustomContentType = true;
            } else if (startsWithInsensitive(hName, "access-control-allow-origin") && hName.size() == 27) {
                hasCustomCors = true;
            }
            extraHeaders += hName + ": " + hVal + "\r\n";
        }
    }

    std::string hdrs;
    if (!hasCustomContentType) {
        hdrs = "Content-Type: " + ctype + "\r\n";
    }
    if (!hasCustomCors && win) {
        std::string cur = wvBackendGetUrl(win);
        if ((cur.empty() || cur == "about:blank" || startsWithInsensitive(cur, "data:text/html")) &&
            (!win->trustedOriginsEnabled || isOriginAllowed(win, cur))) {
            hdrs += "Access-Control-Allow-Origin: *\r\n";
        }
    }
    hdrs += extraHeaders;
    return hdrs;
}

#ifndef _WIN32
static std::string mimeTypeForPath(const std::string& p) {
    size_t dot = p.find_last_of('.');
    if (dot == std::string::npos) return "application/octet-stream";
    std::string ext = p.substr(dot + 1);
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (ext == "html" || ext == "htm") return "text/html; charset=utf-8";
    if (ext == "css")                    return "text/css; charset=utf-8";
    if (ext == "js" || ext == "mjs")     return "application/javascript; charset=utf-8";
    if (ext == "json")                   return "application/json; charset=utf-8";
    if (ext == "svg")                    return "image/svg+xml";
    if (ext == "png")                    return "image/png";
    if (ext == "jpg" || ext == "jpeg")   return "image/jpeg";
    if (ext == "webp")                   return "image/webp";
    if (ext == "gif")                    return "image/gif";
    if (ext == "woff2")                  return "font/woff2";
    if (ext == "wasm")                   return "application/wasm";
    if (ext == "txt" || ext == "md")     return "text/plain; charset=utf-8";
    return "application/octet-stream";
}
#endif

// ---------- Shared Policy, Events & Script Eval Bridge ----------

#ifndef _WIN32
static void onPosixEvalReturn(const char* seq, const char* req, void* arg) {
    int64_t winId = static_cast<int64_t>(reinterpret_cast<intptr_t>(arg));
    WinEntry* e = wvFindWindow(winId);
    zeraVM* vm = rt().vm;
    if (e && e->wv && seq) {
        webview_return(e->wv, seq, 0, "null");
    }
    if (!e || e->closed || !vm || !req) return;
    if (std::strlen(req) > sec::kMaxIpcPayloadBytes) return;

    zeraValue argsArr = ZERA_NULL_VAL;
    if (!wvJsonParseToZera(vm, req, &argsArr) || !zera_isArray(argsArr) || zera_arrayLength(argsArr) < 3) {
        return;
    }
    zera_push(vm, argsArr);
    int64_t evalId = 0;
    bool hasId = zera_tryAsInt(zera_arrayGet(argsArr, 0), &evalId);
    bool ok = zera_isBool(zera_arrayGet(argsArr, 1)) && zera_asBool(zera_arrayGet(argsArr, 1));
    zeraValue payload = zera_arrayGet(argsArr, 2);

    auto it = hasId ? e->pendingEvalPins.find(evalId) : e->pendingEvalPins.end();
    if (it != e->pendingEvalPins.end()) {
        int pin = it->second;
        e->pendingEvalPins.erase(it);
        if (ok) {
            std::string jsonStr = "null";
            if (zera_isString(payload)) {
                const char* s = zera_asCString(payload);
                int len = zera_stringLength(payload);
                if (s && len > 0) jsonStr.assign(s, static_cast<size_t>(len));
            }
            zeraValue val = ZERA_NULL_VAL;
            if (!wvJsonParseToZera(vm, jsonStr, &val)) {
                val = zera_valString(vm, jsonStr.data(), static_cast<int>(jsonStr.size()));
            }
            zera_push(vm, val);
            wvResolveAndUnpin(vm, pin, val);
            zera_pop(vm);
        } else {
            std::string errMsg = "JavaScript evaluation failed.";
            if (zera_isString(payload)) {
                const char* s = zera_asCString(payload);
                int len = zera_stringLength(payload);
                if (s && len > 0) errMsg.assign(s, static_cast<size_t>(len));
            }
            wvRejectMsgAndUnpin(vm, pin, errMsg.c_str());
        }
    }
    zera_pop(vm);
}

static void executeScriptAsyncPosix(WinEntry* e, const std::string& js, int futurePin) {
    if (!e || e->closed || !e->wv) {
        wvRejectMsgAndUnpin(rt().vm, futurePin, "Window is not ready or closed.");
        return;
    }
    int64_t evalId = e->nextEvalSeq++;
    e->pendingEvalPins[evalId] = futurePin;

    std::string wrapper =
        "(function(){try{const __r=(0,eval)(" + wvJsonQuote(js) + ");"
        "Promise.resolve(__r).then("
        "function(v){var j=JSON.stringify(v===undefined?null:v);window.__zeraEvalRet(" +
        std::to_string(evalId) + ",true,j===undefined?'null':j);},"
        "function(err){window.__zeraEvalRet(" + std::to_string(evalId) +
        ",false,String(err&&err.message?err.message:err));});}"
        "catch(err){window.__zeraEvalRet(" + std::to_string(evalId) +
        ",false,String(err&&err.message?err.message:err));}})();";
    webview_eval(e->wv, wrapper.c_str());
}
#endif

static void runEvalNow(WinEntry* e, const std::string& js, int futurePin) {
#ifdef _WIN32
    wvBackendExecuteScriptAsync(e, js, futurePin);
#else
    executeScriptAsyncPosix(e, js, futurePin);
#endif
}

static void enqueueOrRunEval(WinEntry* e, std::string js, int futurePin) {
    if (!e || e->closed) {
        wvRejectMsgAndUnpin(rt().vm, futurePin, "Window closed.");
        return;
    }
    if (e->ready) {
        runEvalNow(e, js, futurePin);
    } else {
        e->queuedEvals.push_back(PendingEval{ 0, std::move(js), futurePin });
    }
}

bool wvBackendIsNavigationAllowed(WinEntry* win, const std::string& url) {
    if (!win) return false;
    if (win->internalHtmlPending &&
        (url == "about:blank" || startsWithInsensitive(url, "data:text/html"))) {
        win->internalHtmlPending = false;
        return true;
    }
    return sec::isNavigationAllowedUrl(win->blockExternal,
                                       win->allowFileNavigation,
                                       win->allowDataNavigation,
                                       win->allowedUrls,
                                       collectMappedHosts(win),
                                       url);
}

bool wvBackendCheckNavigation(WinEntry* win, const std::string& url) {
    if (!win || win->closed) return false;
    if (!wvBackendIsNavigationAllowed(win, url)) return false;

    zeraVM* vm = rt().vm;
    if (!vm || win->onNavigatePin < 0) return true;
    zeraValue arg = zera_valString(vm, url.data(), static_cast<int>(url.size()));
    zera_push(vm, arg);
    zeraValue res = ZERA_NULL_VAL;
    wvCallPin(vm, win->onNavigatePin, 1, &arg, &res);
    zera_pop(vm);
    return !(zera_isBool(res) && !zera_asBool(res));
}

void wvBackendNotifyLoad(WinEntry* win, const std::string& url, bool ok) {
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm || win->onLoadPin < 0) return;
    zeraValue urlVal = zera_valString(vm, url.data(), static_cast<int>(url.size()));
    zera_push(vm, urlVal);
    zeraValue callArgs[2] = { urlVal, zera_valBool(ok) };
    wvCallPin(vm, win->onLoadPin, 2, callArgs);
    zera_pop(vm);
}

void wvBackendNotifyTitle(WinEntry* win, const std::string& title) {
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm || win->onTitlePin < 0) return;
    zeraValue tVal = zera_valString(vm, title.data(), static_cast<int>(title.size()));
    zera_push(vm, tVal);
    wvCallPin(vm, win->onTitlePin, 1, &tVal);
    zera_pop(vm);
}

std::string wvBackendNotifyNewWindow(WinEntry* win, const std::string& url, bool userInitiated) {
    if (!win || win->closed) return "cancel";
    zeraVM* vm = rt().vm;
    if (!vm || win->onNewWindowPin < 0) {
        return win->sandbox ? "cancel" : "allow";
    }
    zeraValue reqMap = zera_valMap(vm);
    zera_push(vm, reqMap);
    zeraValue uVal = zera_valString(vm, url.data(), static_cast<int>(url.size()));
    zera_push(vm, uVal);
    zera_mapSetStr(vm, reqMap, "url", uVal);
    zera_pop(vm);
    zera_mapSetStr(vm, reqMap, "isUserInitiated", zera_valBool(userInitiated));

    zeraValue res = ZERA_NULL_VAL;
    wvCallPin(vm, win->onNewWindowPin, 1, &reqMap, &res);
    zera_pop(vm);

    if (zera_isBool(res) && !zera_asBool(res)) return "cancel";
    if (zera_isString(res)) {
        const char* s = zera_asCString(res);
        if (s && std::strcmp(s, "navigate") == 0) return "navigate";
        if (s && std::strcmp(s, "cancel") == 0)   return "cancel";
    }
    return "allow";
}

int wvBackendCheckPermission(WinEntry* win, const std::string& origin,
                             const std::string& kind, bool userInitiated) {
    if (!win || win->closed) return 0;
    zeraVM* vm = rt().vm;
    if (!vm || win->onPermissionPin < 0) {
        return win->sandbox ? 0 : -1;
    }

    zeraValue reqMap = zera_valMap(vm);
    zera_push(vm, reqMap);
    zeraValue uVal = zera_valString(vm, origin.data(), static_cast<int>(origin.size()));
    zera_push(vm, uVal);
    zera_mapSetStr(vm, reqMap, "url", uVal);
    zera_pop(vm);
    zeraValue kVal = zera_valString(vm, kind.data(), static_cast<int>(kind.size()));
    zera_push(vm, kVal);
    zera_mapSetStr(vm, reqMap, "kind", kVal);
    zera_pop(vm);
    zera_mapSetStr(vm, reqMap, "isUserInitiated", zera_valBool(userInitiated));

    zeraValue res = ZERA_NULL_VAL;
    wvCallPin(vm, win->onPermissionPin, 1, &reqMap, &res);
    zera_pop(vm);

    if (zera_isBool(res)) return zera_asBool(res) ? 1 : 0;
    if (zera_isString(res)) {
        const char* s = zera_asCString(res);
        if (s && std::strcmp(s, "allow") == 0) return 1;
        if (s && std::strcmp(s, "deny") == 0)  return 0;
        if (s && std::strcmp(s, "default") == 0) return -1;
    }
    return -1;
}

void wvBackendNotifyFileDrop(WinEntry* win, const std::vector<std::string>& paths) {
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm || win->onFileDropPin < 0 || paths.empty()) return;
    zeraValue arr = zera_valArray(vm);
    zera_push(vm, arr);
    for (const auto& p : paths) {
        zeraValue sv = zera_valString(vm, p.data(), static_cast<int>(p.size()));
        zera_push(vm, sv);
        zera_arrayAppend(vm, arr, sv);
        zera_pop(vm);
    }
    wvCallPin(vm, win->onFileDropPin, 1, &arr);
    zera_pop(vm);
}

void wvBackendNotifyMove(WinEntry* win, int x, int y) {
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm || win->onMovePin < 0) return;
    zeraValue args[2] = { zera_valInt(vm, x), zera_valInt(vm, y) };
    wvCallPin(vm, win->onMovePin, 2, args);
}

void wvBackendNotifyResize(WinEntry* win, int width, int height) {
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm || win->onResizePin < 0) return;
    zeraValue args[2] = { zera_valInt(vm, width), zera_valInt(vm, height) };
    wvCallPin(vm, win->onResizePin, 2, args);
}

void wvBackendNotifyFocus(WinEntry* win, bool focused) {
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm) return;
    int pin = focused ? win->onFocusPin : win->onBlurPin;
    if (pin >= 0) wvCallPin(vm, pin, 0, nullptr);
}

void wvBackendNotifyWindowState(WinEntry* win, const char* eventName) {
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm || !eventName) return;
    int pin = -1;
    if      (std::strcmp(eventName, "maximize") == 0) pin = win->onMaximizePin;
    else if (std::strcmp(eventName, "minimize") == 0) pin = win->onMinimizePin;
    else if (std::strcmp(eventName, "restore") == 0)  pin = win->onRestorePin;
    if (pin >= 0) wvCallPin(vm, pin, 0, nullptr);
}

bool wvBackendNotifyClose(WinEntry* win) {
    zeraVM* vm = rt().vm;
    if (!win || win->closed) return true;
    if (vm && win->onClosePin >= 0) {
        zeraValue res = ZERA_NULL_VAL;
        wvCallPin(vm, win->onClosePin, 0, nullptr, &res);
        if (zera_isBool(res) && !zera_asBool(res)) {
            return false;
        }
    }
    return true;
}

void wvBackendNotifyWatchTrigger(WinEntry* win) {
    if (!win || win->closed) return;
    zeraVM* vm = rt().vm;
    if (vm && win->watchCallbackPin >= 0) {
        zeraValue dirVal = zera_valString(vm, win->watchFolderPath.data(),
                                          static_cast<int>(win->watchFolderPath.size()));
        zera_push(vm, dirVal);
        wvCallPin(vm, win->watchCallbackPin, 1, &dirVal);
        zera_pop(vm);
    } else if (win->wv) {
        webview_eval(win->wv, "location.reload();");
    }
}

void wvBackendMarkReadyAndDrain(WinEntry* e) {
    if (!e || e->closed) return;
    e->ready = true;

    if (!e->queuedCss.empty()) {
        auto cssBatch = std::move(e->queuedCss);
        e->queuedCss.clear();
        for (const auto& css : cssBatch) {
            std::string js =
                "(() => { const s = document.createElement('style'); "
                "s.setAttribute('data-zera-injected', '1'); "
                "s.textContent = " + wvJsonQuote(css) + "; "
                "(document.head || document.documentElement).appendChild(s); })();";
            webview_eval(e->wv, js.c_str());
        }
    }
    if (!e->queuedEvals.empty()) {
        auto queued = std::move(e->queuedEvals);
        e->queuedEvals.clear();
        for (auto& pe : queued) {
            runEvalNow(e, pe.script, pe.futurePin);
        }
    }
    if (!e->readyFuturePins.empty() && rt().vm) {
        auto pins = std::move(e->readyFuturePins);
        e->readyFuturePins.clear();
        for (int p : pins) {
            wvResolveAndUnpin(rt().vm, p, ZERA_NULL_VAL);
        }
    }
    if (rt().vm && e->onReadyPin >= 0) {
        wvCallPin(rt().vm, e->onReadyPin, 0, nullptr);
    }
}

bool wvBackendDispatchRequest(WinEntry* win, const std::string& method, const std::string& uri,
                              int& outStatus, std::string& outRawHeaders,
                              std::string& outContentType, std::string& outBody) {
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm || win->requestRoutes.empty()) return false;

    int matchedPin = -1;
    for (const auto& r : win->requestRoutes) {
        if (wildcardMatch(r.pattern, uri)) {
            matchedPin = r.callbackPin;
            break;
        }
    }
    if (matchedPin < 0) return false;

    zeraValue reqMap = zera_valMap(vm);
    zera_push(vm, reqMap);
    zeraValue uVal = zera_valString(vm, uri.data(), static_cast<int>(uri.size()));
    zera_push(vm, uVal);
    zera_mapSetStr(vm, reqMap, "url", uVal);
    zera_pop(vm);
    zeraValue mVal = zera_valString(vm, method.data(), static_cast<int>(method.size()));
    zera_push(vm, mVal);
    zera_mapSetStr(vm, reqMap, "method", mVal);
    zera_pop(vm);

    zeraValue respVal = ZERA_NULL_VAL;
    wvCallPin(vm, matchedPin, 1, &reqMap, &respVal);
    zera_pop(vm); // reqMap

    if (!zera_isMap(respVal)) return false;
    zera_push(vm, respVal);

    outStatus = sec::clampHttpStatus(wvMapInt(respVal, "status", 200));
    outContentType = wvMapStr(respVal, "contentType", "text/plain; charset=utf-8");
    outBody = wvMapStr(respVal, "body", "");
    outRawHeaders = buildSafeHttpResponseHeaders(win, respVal, outContentType);

    zera_pop(vm);
    return true;
}

bool wvBackendResolveMappedFile(WinEntry* win, const std::string& url,
                                 std::string& outBytes, std::string& outMimeType) {
    if (!win || win->folderMappings.empty()) return false;
    size_t schemeEnd = url.find("://");
    if (schemeEnd == std::string::npos) return false;
    std::string rest = url.substr(schemeEnd + 3);
    size_t q = rest.find_first_of("?#");
    if (q != std::string::npos) rest.resize(q);

    size_t slash = rest.find('/');
    std::string host = (slash == std::string::npos) ? rest : rest.substr(0, slash);
    std::string rel  = (slash == std::string::npos || slash + 1 >= rest.size())
                           ? "index.html" : rest.substr(slash + 1);
    if (rel.empty() || rel.back() == '/') rel += "index.html";

    for (const auto& fm : win->folderMappings) {
        if (fm.host != host) continue;
#ifndef _WIN32
        char rRoot[PATH_MAX], rFile[PATH_MAX];
        const char* rootAbs = realpath(fm.folder.c_str(), rRoot);
        if (!rootAbs) continue;
        std::string cand = std::string(rootAbs) + "/" + rel;
        const char* fileAbs = realpath(cand.c_str(), rFile);
        if (!fileAbs) continue;
        std::string sRoot(rootAbs), sFile(fileAbs);
        if (!(sFile == sRoot || (sFile.size() > sRoot.size() &&
              sFile.compare(0, sRoot.size(), sRoot) == 0 && sFile[sRoot.size()] == '/'))) {
            continue; // Prevent ../ & symlink traversal out of root.
        }
        FILE* f = std::fopen(sFile.c_str(), "rb");
        if (!f) continue;
        std::string buf;
        char chunk[4096];
        size_t n = 0;
        while ((n = std::fread(chunk, 1, sizeof(chunk), f)) > 0) {
            buf.append(chunk, n);
        }
        std::fclose(f);
        outBytes = std::move(buf);
        outMimeType = mimeTypeForPath(sFile);
        return true;
#else
        (void)outBytes;
        (void)outMimeType;
#endif
    }
    return false;
}

static void onWebViewReadyDispatch(webview_t /*w*/, void* arg) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(arg));
    WinEntry* e = wvFindWindow(id);
    if (!e || e->closed) return;
#ifndef _WIN32
    webview_bind(e->wv, "__zeraEvalRet", onPosixEvalReturn,
                 reinterpret_cast<void*>(static_cast<intptr_t>(e->id)));
#endif
    wvBackendAttachReady(e);
}

// ---------- Window Cleanup & Lifecycle Helpers ----------

void wvFinalizeWindowCleanup(WinEntry* e) {
    if (!e || e->closed || e->destroying) return;
    e->destroying = true;
    e->closed = true;
    e->deferredDestroy = false;

    int64_t winId = e->id;
    zeraVM* vm = rt().vm;

    if (vm) {
        for (auto& pe : e->queuedEvals) {
            wvRejectMsgAndUnpin(vm, pe.futurePin, "Window closed before script evaluated.");
        }
        e->queuedEvals.clear();

        for (auto& kv : e->pendingEvalPins) {
            wvRejectMsgAndUnpin(vm, kv.second, "Window closed before script completed.");
        }
        e->pendingEvalPins.clear();

        for (int& p : e->readyFuturePins) {
            wvRejectMsgAndUnpin(vm, p, "Window closed before WebView became ready.");
        }
        e->readyFuturePins.clear();

        for (int& p : e->runFuturePins) {
            wvResolveAndUnpin(vm, p, ZERA_NULL_VAL);
        }
        e->runFuturePins.clear();

        wvUnpin(vm, e->onReadyPin);
        wvUnpin(vm, e->onLoadPin);
        wvUnpin(vm, e->onNavigatePin);
        wvUnpin(vm, e->onTitlePin);
        wvUnpin(vm, e->onMovePin);
        wvUnpin(vm, e->onResizePin);
        wvUnpin(vm, e->onFocusPin);
        wvUnpin(vm, e->onBlurPin);
        wvUnpin(vm, e->onMaximizePin);
        wvUnpin(vm, e->onMinimizePin);
        wvUnpin(vm, e->onRestorePin);
        wvUnpin(vm, e->onClosePin);
        wvUnpin(vm, e->onNewWindowPin);
        wvUnpin(vm, e->onDownloadPin);
        wvUnpin(vm, e->onPermissionPin);
        wvUnpin(vm, e->onFileDropPin);
        wvUnpin(vm, e->watchCallbackPin);
        wvUnpin(vm, e->asyncBindHelperPin);

        for (auto& kv : e->boundPins) {
            wvUnpin(vm, kv.second);
        }
        e->boundPins.clear();
        e->bindCookies.clear();

        for (auto& r : e->requestRoutes) {
            wvUnpin(vm, r.callbackPin);
        }
        e->requestRoutes.clear();
    }

    wvBackendCleanupWindow(e);

    if (e->wv) {
        webview_t w = e->wv;
        e->wv = nullptr;
        webview_destroy(w);
    }

    rt().windows.erase(winId);
}

static void winHandleFinalizer(zeraVM* /*vm*/, void* data) {
    auto* box = static_cast<WinHandleBox*>(data);
    if (!box) return;
    if (WinEntry* e = wvFindWindow(box->id)) {
        wvFinalizeWindowCleanup(e);
    }
    delete box;
}

static WinEntry* requireOpenWin(zeraVM* vm, zeraValue arg, const char* fnName) {
    int64_t id = 0;
    if (zera_isHandle(arg, kWinHandleTag)) {
        auto* box = static_cast<WinHandleBox*>(zera_asHandleData(arg));
        id = box ? box->id : 0;
    } else if (!zera_tryAsInt(arg, &id)) {
        zera_throwError(vm, ZERA_ERR_TYPE, "%s expects a Window handle or id.", fnName);
        return nullptr;
    }
    WinEntry* e = wvFindWindow(id);
    if (!e || e->closed) {
        zera_throwError(vm, ZERA_ERR_RUNTIME, "%s: window has been closed.", fnName);
        return nullptr;
    }
    return e;
}

static bool extractWinId(zeraVM* vm, zeraValue arg, const char* fnName, int64_t* outId) {
    if (zera_isHandle(arg, kWinHandleTag)) {
        auto* box = static_cast<WinHandleBox*>(zera_asHandleData(arg));
        *outId = box ? box->id : 0;
        return true;
    }
    if (zera_tryAsInt(arg, outId)) return true;
    return zera_throwError(vm, ZERA_ERR_TYPE, "%s expects a Window handle or id.", fnName);
}

// ---------- JS <-> Zera `webview_bind` Bridge ----------

static void onJsBindInvoke(const char* seq, const char* req, void* arg) {
    auto* cookie = static_cast<BindCookie*>(arg);
    if (!cookie) return;

    WinEntry* e = wvFindWindow(cookie->winId);
    zeraVM* vm = rt().vm;
    if (!e || e->closed || !vm) return;

    auto it = e->boundPins.find(cookie->fnName);
    if (it == e->boundPins.end()) {
        webview_return(e->wv, seq, 1, wvJsonQuote("Function is unbound.").c_str());
        return;
    }

    if (req && std::strlen(req) > sec::kMaxIpcPayloadBytes) {
        webview_return(e->wv, seq, 1, wvJsonQuote("IPC payload exceeds maximum size.").c_str());
        return;
    }

    if (e->trustedOriginsEnabled) {
        std::string currentUrl = wvBackendGetUrl(e);
        if (!isOriginAllowed(e, currentUrl)) {
            webview_return(e->wv, seq, 1, wvJsonQuote("Blocked by trustedOrigins policy.").c_str());
            return;
        }
    }

    zeraValue argsArr = ZERA_NULL_VAL;
    if (!req || !wvJsonParseToZera(vm, req, &argsArr) || !zera_isArray(argsArr)) {
        argsArr = zera_valArray(vm);
    }
    zera_push(vm, argsArr);

    int argc = zera_arrayLength(argsArr);
    constexpr int kMaxDirectArgs = 16;
    if (argc > kMaxDirectArgs) argc = kMaxDirectArgs;
    zeraValue callArgs[kMaxDirectArgs];
    for (int i = 0; i < argc; i++) {
        callArgs[i] = zera_arrayGet(argsArr, i);
    }

    zeraValue res = ZERA_NULL_VAL;
    bool ok = wvCallPin(vm, it->second, argc, callArgs, &res);
    zera_pop(vm); // argsArr

    if (!ok) {
        const char* errTxt = e->safeErrors ? "Action rejected." : "Zera bound handler failed.";
        webview_return(e->wv, seq, 1, wvJsonQuote(errTxt).c_str());
        return;
    }

    if (zera_isMap(res)) {
        zeraValue errMsg = ZERA_NULL_VAL;
        if (zera_mapGetStr(res, "__wvError", &errMsg) && zera_isString(errMsg)) {
            if (e->safeErrors) {
                webview_return(e->wv, seq, 1, wvJsonQuote("Action rejected.").c_str());
            } else {
                const char* es = zera_asCString(errMsg);
                int elen = zera_stringLength(errMsg);
                std::string msg(es ? es : "Error", elen > 0 ? static_cast<size_t>(elen) : 0);
                webview_return(e->wv, seq, 1, wvJsonQuote(msg).c_str());
            }
            return;
        }
    }

    if (zera_isTask(res) && e->asyncBindHelperPin >= 0) {
        zera_push(vm, res);
        zeraValue seqVal = zera_valCString(vm, seq ? seq : "");
        zera_push(vm, seqVal);
        zeraValue helperArgs[2] = { seqVal, res };
        wvCallPin(vm, e->asyncBindHelperPin, 2, helperArgs);
        zera_pop(vm);
        zera_pop(vm);
        return;
    }

    std::string jsonOut = wvZeraToJson(vm, res);
    webview_return(e->wv, seq, 0, jsonOut.c_str());
}

// ---------- Native Exports ----------

static bool fnSetRuntimeHelpers(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setRuntimeHelpers expects 2 args.");
    wvEnsureRuntime(vm);
    wvReplacePin(vm, rt().jsonEncodePin, args[0]);
    std::string js;
    if (!wvExpectStrArg(vm, args[1], "bridgeJs", js)) return false;
    if (!js.empty()) rt().bridgeJs = std::move(js);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinCreate(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    wvEnsureRuntime(vm);
    zeraValue opts = (argc >= 1 && zera_isMap(args[0])) ? args[0] : ZERA_NULL_VAL;

    std::string title     = wvMapStr(opts, "title", "Zera App");
    int width             = wvMapInt(opts, "width", 960);
    int height            = wvMapInt(opts, "height", 640);
    bool sandbox          = wvMapBool(opts, "sandbox", false);
    bool blockExternal    = wvMapBool(opts, "blockExternal", false);
    bool safeErrors       = wvMapBool(opts, "safeErrors", sandbox);
    bool debug            = sandbox ? false : wvMapBool(opts, "debug", false);
    bool resizable        = wvMapBool(opts, "resizable", true);
    bool frameless        = wvMapBool(opts, "frameless", false);
    bool darkMode         = wvMapBool(opts, "darkMode", false);
    bool fullscreen       = wvMapBool(opts, "fullscreen", false);
    bool alwaysOnTop      = wvMapBool(opts, "alwaysOnTop", false);
    bool visible          = wvMapBool(opts, "visible", true);
    bool contextMenu      = wvMapBool(opts, "contextMenu", !sandbox);
    bool statusBar        = wvMapBool(opts, "statusBar", !sandbox);
    bool accelKeys        = wvMapBool(opts, "acceleratorKeys", !sandbox);
    bool muted            = wvMapBool(opts, "muted", false);
    double zoom           = wvMapDouble(opts, "zoom", 1.0);
    std::string userAgent = wvMapStr(opts, "userAgent", "");
    std::string userData  = wvMapStr(opts, "userDataFolder", "");
    int minW              = wvMapInt(opts, "minWidth", 0);
    int minH              = wvMapInt(opts, "minHeight", 0);
    int maxW              = wvMapInt(opts, "maxWidth", 0);
    int maxH              = wvMapInt(opts, "maxHeight", 0);

    webview_t w = nullptr;
    {
        UserDataEnvGuard envGuard(userData);
        w = webview_create(debug ? 1 : 0, nullptr);
    }

    if (!w) {
        return zera_throwError(vm, ZERA_ERR_RUNTIME,
                               "Failed to initialize native WebView runtime.");
    }

    auto entry = std::make_unique<WinEntry>();
    entry->id = rt().nextId++;
    entry->wv = w;
    entry->title = title;
    entry->width = width;
    entry->height = height;
    entry->minWidth = minW;
    entry->minHeight = minH;
    entry->maxWidth = maxW;
    entry->maxHeight = maxH;
    entry->resizable = resizable;
    entry->frameless = frameless;
    entry->darkMode = darkMode;
    entry->alwaysOnTop = alwaysOnTop;
    entry->visible = visible;
    entry->contextMenuEnabled = contextMenu;
    entry->devToolsEnabled = debug;
    entry->statusBarEnabled = statusBar;
    entry->acceleratorKeysEnabled = accelKeys;
    entry->muted = muted;
    entry->sandbox = sandbox;
    entry->blockExternal = blockExternal;
    entry->allowFileNavigation = wvMapBool(opts, "allowFileNavigation", !sandbox);
    entry->allowDataNavigation = wvMapBool(opts, "allowDataNavigation", !sandbox && !blockExternal);
    entry->allowSubframeIpc = wvMapBool(opts, "allowSubframeIpc", false);
    entry->safeErrors = safeErrors;
    entry->zoomFactor = zoom > 0.1 ? zoom : 1.0;
    entry->userAgent = userAgent;

    if (zera_isMap(opts)) {
        zeraValue toVal = ZERA_NULL_VAL;
        if (zera_mapGetStr(opts, "trustedOrigins", &toVal) && zera_isArray(toVal)) {
            entry->trustedOriginsEnabled = true;
            entry->trustedOrigins = readStringArrayOption(opts, "trustedOrigins");
        } else if (sandbox) {
            entry->trustedOriginsEnabled = true;
            entry->trustedOrigins = { "about:blank", "data:*" };
        }
        entry->allowedUrls = readStringArrayOption(opts, "allowedUrls");

        zeraValue bg = ZERA_NULL_VAL;
        if (zera_mapGetStr(opts, "background", &bg) && zera_isMap(bg)) {
            entry->hasBgColor = true;
            entry->bgR = static_cast<uint8_t>(std::max(0, std::min(255, wvMapInt(bg, "r", 255))));
            entry->bgG = static_cast<uint8_t>(std::max(0, std::min(255, wvMapInt(bg, "g", 255))));
            entry->bgB = static_cast<uint8_t>(std::max(0, std::min(255, wvMapInt(bg, "b", 255))));
            entry->bgA = static_cast<uint8_t>(std::max(0, std::min(255, wvMapInt(bg, "a", 255))));
        }
    }

    int64_t id = entry->id;
    WinEntry* rawEntry = entry.get();
    rt().windows[id] = std::move(entry);

    webview_set_title(w, title.c_str());
    webview_set_size(w, width, height, resizable ? WEBVIEW_HINT_NONE : WEBVIEW_HINT_FIXED);
    if (!rt().bridgeJs.empty()) {
        webview_init(w, rt().bridgeJs.c_str());
    }

    wvBackendInitWindow(rawEntry, opts, minW, minH, maxW, maxH,
                        frameless, resizable, darkMode, alwaysOnTop, fullscreen, visible);

    webview_dispatch(w, onWebViewReadyDispatch, reinterpret_cast<void*>(static_cast<intptr_t>(id)));

    auto* box = new WinHandleBox{ id };
    zeraValue handle = zera_valHandle(vm, box, kWinHandleTag, winHandleFinalizer);
    zera_push(vm, handle);

    zeraValue info = zera_valMap(vm);
    zera_push(vm, info);
    zera_mapSetStr(vm, info, "id", zera_valInt(vm, id));
    zera_mapSetStr(vm, info, "handle", handle);
    zera_pop(vm);
    zera_pop(vm);
    *out = info;
    return true;
}

static bool fnWinSetAsyncBindHelper(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "winSetAsyncBindHelper expects 2 args.");
    WinEntry* e = requireOpenWin(vm, args[0], "winSetAsyncBindHelper");
    if (!e) return false;
    wvReplacePin(vm, e->asyncBindHelperPin, args[1]);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinReadyFuture(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "winReady expects 1 arg.");
    WinEntry* e = requireOpenWin(vm, args[0], "ready");
    if (!e) return false;
    zeraValue fut = zera_newFuture(vm);
    if (e->ready) {
        zera_push(vm, fut);
        zera_resolveFuture(vm, fut, ZERA_NULL_VAL);
        zera_pop(vm);
    } else {
        zera_push(vm, fut);
        e->readyFuturePins.push_back(wvPin(vm, fut));
        zera_pop(vm);
    }
    *out = fut;
    return true;
}

static bool fnWinShow(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "show");
    if (!e) return false;
    wvBackendShow(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinHide(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "hide");
    if (!e) return false;
    wvBackendHide(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinFocus(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "focus");
    if (!e) return false;
    wvBackendFocus(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinClose(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    int64_t id = 0;
    if (!extractWinId(vm, args[0], "close", &id)) return false;
    if (WinEntry* e = wvFindWindow(id)) wvFinalizeWindowCleanup(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinIsClosed(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    int64_t id = 0;
    if (!extractWinId(vm, args[0], "isClosed", &id)) return false;
    WinEntry* e = wvFindWindow(id);
    *out = zera_valBool(e == nullptr || e->closed);
    return true;
}

static bool fnWinIsVisible(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isVisible");
    if (!e) return false;
    *out = zera_valBool(wvBackendIsVisible(e));
    return true;
}

static bool fnWinIsFocused(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isFocused");
    if (!e) return false;
    *out = zera_valBool(wvBackendIsFocused(e));
    return true;
}

static bool fnWinGetTitle(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "title");
    if (!e) return false;
    std::string t = wvBackendGetTitle(e);
    *out = zera_valString(vm, t.data(), static_cast<int>(t.size()));
    return true;
}

static bool fnWinSetTitle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setTitle expects (window, title).");
    WinEntry* e = requireOpenWin(vm, args[0], "setTitle");
    if (!e) return false;
    std::string title;
    if (!wvExpectStrArg(vm, args[1], "setTitle", title)) return false;
    e->title = title;
    webview_set_title(e->wv, title.c_str());
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinGetSize(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "size");
    if (!e) return false;
    int w = e->width, h = e->height;
    wvBackendGetSize(e, w, h);
    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    zera_mapSetStr(vm, m, "width", zera_valInt(vm, w));
    zera_mapSetStr(vm, m, "height", zera_valInt(vm, h));
    zera_pop(vm);
    *out = m;
    return true;
}

static bool fnWinSetSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3) return zera_throwError(vm, ZERA_ERR_TYPE, "setSize expects (window, width, height).");
    WinEntry* e = requireOpenWin(vm, args[0], "setSize");
    if (!e) return false;
    int64_t w = 0, h = 0;
    if (!wvExpectIntArg(vm, args[1], "setSize", &w)) return false;
    if (!wvExpectIntArg(vm, args[2], "setSize", &h)) return false;
    e->width = static_cast<int>(w);
    e->height = static_cast<int>(h);
    webview_set_size(e->wv, e->width, e->height, e->resizable ? WEBVIEW_HINT_NONE : WEBVIEW_HINT_FIXED);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetMinSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3) return zera_throwError(vm, ZERA_ERR_TYPE, "minSize expects (window, width, height).");
    WinEntry* e = requireOpenWin(vm, args[0], "minSize");
    if (!e) return false;
    int64_t w = 0, h = 0;
    if (!wvExpectIntArg(vm, args[1], "minSize", &w)) return false;
    if (!wvExpectIntArg(vm, args[2], "minSize", &h)) return false;
    e->minWidth = static_cast<int>(w);
    e->minHeight = static_cast<int>(h);
    wvBackendSetMinMaxSize(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetMaxSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3) return zera_throwError(vm, ZERA_ERR_TYPE, "maxSize expects (window, width, height).");
    WinEntry* e = requireOpenWin(vm, args[0], "maxSize");
    if (!e) return false;
    int64_t w = 0, h = 0;
    if (!wvExpectIntArg(vm, args[1], "maxSize", &w)) return false;
    if (!wvExpectIntArg(vm, args[2], "maxSize", &h)) return false;
    e->maxWidth = static_cast<int>(w);
    e->maxHeight = static_cast<int>(h);
    wvBackendSetMinMaxSize(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinGetPosition(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "position");
    if (!e) return false;
    int x = 0, y = 0;
    wvBackendGetPosition(e, x, y);
    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    zera_mapSetStr(vm, m, "x", zera_valInt(vm, x));
    zera_mapSetStr(vm, m, "y", zera_valInt(vm, y));
    zera_pop(vm);
    *out = m;
    return true;
}

static bool fnWinSetPosition(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3) return zera_throwError(vm, ZERA_ERR_TYPE, "setPosition expects (window, x, y).");
    WinEntry* e = requireOpenWin(vm, args[0], "setPosition");
    if (!e) return false;
    int64_t x = 0, y = 0;
    if (!wvExpectIntArg(vm, args[1], "setPosition", &x)) return false;
    if (!wvExpectIntArg(vm, args[2], "setPosition", &y)) return false;
    wvBackendSetPosition(e, static_cast<int>(x), static_cast<int>(y));
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinCenter(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "center");
    if (!e) return false;
    wvBackendCenter(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetResizable(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isBool(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setResizable expects (window, Bool).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setResizable");
    if (!e) return false;
    e->resizable = zera_asBool(args[1]);
    wvBackendSetResizable(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinMinimize(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "minimize");
    if (!e) return false;
    wvBackendMinimize(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinMaximize(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "maximize");
    if (!e) return false;
    wvBackendMaximize(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinRestore(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "restore");
    if (!e) return false;
    wvBackendRestore(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinIsMinimized(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isMinimized");
    if (!e) return false;
    *out = zera_valBool(wvBackendIsMinimized(e));
    return true;
}

static bool fnWinIsMaximized(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isMaximized");
    if (!e) return false;
    *out = zera_valBool(wvBackendIsMaximized(e));
    return true;
}

static bool fnWinSetFullscreen(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isBool(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setFullscreen expects (window, Bool).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setFullscreen");
    if (!e) return false;
    wvBackendSetFullscreen(e, zera_asBool(args[1]));
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinIsFullscreen(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isFullscreen");
    if (!e) return false;
    *out = zera_valBool(e->fullscreen);
    return true;
}

static bool fnWinSetAlwaysOnTop(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isBool(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setAlwaysOnTop expects (window, Bool).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setAlwaysOnTop");
    if (!e) return false;
    e->alwaysOnTop = zera_asBool(args[1]);
    wvBackendSetAlwaysOnTop(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinIsAlwaysOnTop(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isAlwaysOnTop");
    if (!e) return false;
    *out = zera_valBool(e->alwaysOnTop);
    return true;
}

static bool fnWinFlash(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "flash");
    if (!e) return false;
    bool active = (argc >= 2 && zera_isBool(args[1])) ? zera_asBool(args[1]) : true;
    wvBackendFlash(e, active);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinStartDrag(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "startDrag");
    if (!e) return false;
    wvBackendStartDrag(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinScreen(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "screen");
    if (!e) return false;
    int sw = 1920, sh = 1080, ww = 1920, wh = 1080;
    wvBackendScreen(e, sw, sh, ww, wh);
    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    zera_mapSetStr(vm, m, "width", zera_valInt(vm, sw));
    zera_mapSetStr(vm, m, "height", zera_valInt(vm, sh));
    zera_mapSetStr(vm, m, "workWidth", zera_valInt(vm, ww));
    zera_mapSetStr(vm, m, "workHeight", zera_valInt(vm, wh));
    zera_pop(vm);
    *out = m;
    return true;
}

static bool fnWinSetDarkMode(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isBool(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setDarkMode expects (window, Bool).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setDarkMode");
    if (!e) return false;
    e->darkMode = zera_asBool(args[1]);
    wvBackendSetDarkMode(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetOpacity(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setOpacity expects (window, number).");
    WinEntry* e = requireOpenWin(vm, args[0], "setOpacity");
    if (!e) return false;
    double alpha = 1.0;
    if (!wvExpectNumArg(vm, args[1], "setOpacity", &alpha)) return false;
    alpha = std::max(0.0, std::min(1.0, alpha));
    wvBackendSetOpacity(e, alpha);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetBackground(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 4) return zera_throwError(vm, ZERA_ERR_TYPE, "setBackground expects (win, r, g, b[, a]).");
    WinEntry* e = requireOpenWin(vm, args[0], "setBackground");
    if (!e) return false;
    int64_t r = 255, g = 255, b = 255, a = 255;
    if (!wvExpectIntArg(vm, args[1], "setBackground", &r)) return false;
    if (!wvExpectIntArg(vm, args[2], "setBackground", &g)) return false;
    if (!wvExpectIntArg(vm, args[3], "setBackground", &b)) return false;
    if (argc >= 5 && !wvExpectIntArg(vm, args[4], "setBackground", &a)) return false;
    e->hasBgColor = true;
    e->bgR = static_cast<uint8_t>(std::max<int64_t>(0, std::min<int64_t>(255, r)));
    e->bgG = static_cast<uint8_t>(std::max<int64_t>(0, std::min<int64_t>(255, g)));
    e->bgB = static_cast<uint8_t>(std::max<int64_t>(0, std::min<int64_t>(255, b)));
    e->bgA = static_cast<uint8_t>(std::max<int64_t>(0, std::min<int64_t>(255, a)));
    wvBackendApplySettings(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetIcon(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setIcon expects (window, path).");
    WinEntry* e = requireOpenWin(vm, args[0], "setIcon");
    if (!e) return false;
    std::string path;
    if (!wvExpectStrArg(vm, args[1], "setIcon", path)) return false;
    std::string errOut;
    if (!wvBackendSetIcon(e, path, errOut)) {
        return zera_throwError(vm, ZERA_ERR_RUNTIME, "%s", errOut.c_str());
    }
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetHtml(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setHtml expects (window, html).");
    WinEntry* e = requireOpenWin(vm, args[0], "setHtml");
    if (!e) return false;
    std::string html;
    if (!wvExpectStrArg(vm, args[1], "setHtml", html)) return false;
    e->internalHtmlPending = true;
    webview_set_html(e->wv, html.c_str());
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinNavigate(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "navigate expects (window, url).");
    WinEntry* e = requireOpenWin(vm, args[0], "navigate");
    if (!e) return false;
    std::string url;
    if (!wvExpectStrArg(vm, args[1], "navigate", url)) return false;
    webview_navigate(e->wv, url.c_str());
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinServeFolder(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3) return zera_throwError(vm, ZERA_ERR_TYPE, "serveFolder expects (window, host, folder).");
    WinEntry* e = requireOpenWin(vm, args[0], "serveFolder");
    if (!e) return false;
    std::string host, dir;
    if (!wvExpectStrArg(vm, args[1], "serveFolder(host)", host)) return false;
    if (!wvExpectStrArg(vm, args[2], "serveFolder(folder)", dir)) return false;
    e->folderMappings.push_back(FolderMapping{ host, dir });
    wvBackendServeFolder(e, host, dir);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinOnRequest(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3 || !zera_isCallable(args[2])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "onRequest expects (window, pattern, callback).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "onRequest");
    if (!e) return false;
    std::string pat;
    if (!wvExpectStrArg(vm, args[1], "onRequest(pattern)", pat)) return false;
    e->requestRoutes.push_back(RequestRoute{ pat, wvPin(vm, args[2]) });
    wvBackendAddRequestFilter(e, pat);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinReload(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "reload");
    if (!e) return false;
    wvBackendReload(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinStop(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "stop");
    if (!e) return false;
    wvBackendStop(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinBack(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "back");
    if (!e) return false;
    wvBackendBack(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinForward(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "forward");
    if (!e) return false;
    wvBackendForward(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinCanGoBack(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "canGoBack");
    if (!e) return false;
    *out = zera_valBool(wvBackendCanGoBack(e));
    return true;
}

static bool fnWinCanGoForward(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "canGoForward");
    if (!e) return false;
    *out = zera_valBool(wvBackendCanGoForward(e));
    return true;
}

static bool fnWinUrl(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "url");
    if (!e) return false;
    std::string url = wvBackendGetUrl(e);
    *out = zera_valString(vm, url.data(), static_cast<int>(url.size()));
    return true;
}

static bool fnWinPageTitle(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "pageTitle");
    if (!e) return false;
    std::string t = wvBackendGetPageTitle(e);
    *out = zera_valString(vm, t.data(), static_cast<int>(t.size()));
    return true;
}

static bool fnWinZoom(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "zoom");
    if (!e) return false;
    *out = zera_valFloat(wvBackendGetZoom(e));
    return true;
}

static bool fnWinSetZoom(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setZoom expects (window, factor).");
    WinEntry* e = requireOpenWin(vm, args[0], "setZoom");
    if (!e) return false;
    double z = 1.0;
    if (!wvExpectNumArg(vm, args[1], "setZoom", &z)) return false;
    e->zoomFactor = std::max(0.25, std::min(5.0, z));
    wvBackendSetZoom(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetUserAgent(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setUserAgent expects (window, ua).");
    WinEntry* e = requireOpenWin(vm, args[0], "setUserAgent");
    if (!e) return false;
    std::string ua;
    if (!wvExpectStrArg(vm, args[1], "setUserAgent", ua)) return false;
    e->userAgent = ua;
    wvBackendApplySettings(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetContextMenu(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isBool(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setContextMenu expects (window, Bool).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setContextMenu");
    if (!e) return false;
    e->contextMenuEnabled = zera_asBool(args[1]);
    wvBackendApplySettings(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetDevTools(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isBool(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setDevTools expects (window, Bool).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setDevTools");
    if (!e) return false;
    e->devToolsEnabled = zera_asBool(args[1]);
    wvBackendApplySettings(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinOpenDevTools(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "openDevTools");
    if (!e) return false;
    wvBackendOpenDevTools(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinClearCache(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "clearCache");
    if (!e) return false;
    wvBackendClearCache(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinClearCookies(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "clearCookies");
    if (!e) return false;
    wvBackendClearCookies(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinPrintPage(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "printPage");
    if (!e) return false;
    webview_eval(e->wv, "window.print();");
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetStatusBar(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isBool(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setStatusBar expects (window, Bool).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setStatusBar");
    if (!e) return false;
    e->statusBarEnabled = zera_asBool(args[1]);
    wvBackendApplySettings(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetAcceleratorKeys(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isBool(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setAcceleratorKeys expects (window, Bool).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setAcceleratorKeys");
    if (!e) return false;
    e->acceleratorKeysEnabled = zera_asBool(args[1]);
    wvBackendApplySettings(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetMuted(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isBool(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setMuted expects (window, Bool).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setMuted");
    if (!e) return false;
    e->muted = zera_asBool(args[1]);
    wvBackendApplySettings(e);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinIsMuted(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isMuted");
    if (!e) return false;
    *out = zera_valBool(wvBackendIsMuted(e));
    return true;
}

static zeraValue newPinnedFuture(zeraVM* vm, int& outPin) {
    zeraValue fut = zera_newFuture(vm);
    zera_push(vm, fut);
    outPin = wvPin(vm, fut);
    zera_pop(vm);
    return fut;
}

static bool fnWinScreenshotAsync(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "screenshot expects (window, path[, format]).");
    WinEntry* e = requireOpenWin(vm, args[0], "screenshot");
    if (!e) return false;
    std::string path;
    if (!wvExpectStrArg(vm, args[1], "screenshot(path)", path)) return false;
    std::string fmt = (argc >= 3 && zera_isString(args[2])) ? "" : "png";
    if (argc >= 3 && zera_isString(args[2])) wvExpectStrArg(vm, args[2], "screenshot(format)", fmt);

    int futPin = -1;
    zeraValue fut = newPinnedFuture(vm, futPin);
    wvBackendScreenshotAsync(e, path, fmt, futPin);
    *out = fut;
    return true;
}

static bool fnWinPrintToPdfAsync(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "printToPdf expects (window, path[, options]).");
    WinEntry* e = requireOpenWin(vm, args[0], "printToPdf");
    if (!e) return false;
    std::string path;
    if (!wvExpectStrArg(vm, args[1], "printToPdf(path)", path)) return false;
    zeraValue opts = (argc >= 3 && zera_isMap(args[2])) ? args[2] : ZERA_NULL_VAL;

    int futPin = -1;
    zeraValue fut = newPinnedFuture(vm, futPin);
    wvBackendPrintToPdfAsync(e, path, opts, futPin);
    *out = fut;
    return true;
}

static bool fnWinClearBrowsingDataAsync(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "clearBrowsingData");
    if (!e) return false;
    std::string kind = "all";
    if (argc >= 2 && zera_isString(args[1])) wvExpectStrArg(vm, args[1], "clearBrowsingData(kind)", kind);

    int futPin = -1;
    zeraValue fut = newPinnedFuture(vm, futPin);
    wvBackendClearBrowsingDataAsync(e, kind, futPin);
    *out = fut;
    return true;
}

static bool fnWinCookiesAsync(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "cookies");
    if (!e) return false;
    std::string url;
    if (argc >= 2 && zera_isString(args[1])) wvExpectStrArg(vm, args[1], "cookies(url)", url);

    int futPin = -1;
    zeraValue fut = newPinnedFuture(vm, futPin);
    wvBackendCookiesAsync(e, url, futPin);
    *out = fut;
    return true;
}

static bool fnWinSetCookie(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isMap(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setCookie expects (window, { name, value, domain[, path, httpOnly, secure] }).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setCookie");
    if (!e) return false;

    std::string name   = wvMapStr(args[1], "name", "");
    std::string value  = wvMapStr(args[1], "value", "");
    std::string domain = wvMapStr(args[1], "domain", "");
    std::string path   = wvMapStr(args[1], "path", "/");
    if (name.empty() || domain.empty()) {
        return zera_throwError(vm, ZERA_ERR_VALUE, "setCookie requires non-empty 'name' and 'domain'.");
    }
    wvBackendSetCookie(e, name, value, domain, path,
                       wvMapBool(args[1], "httpOnly", false),
                       wvMapBool(args[1], "secure", false));
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinDeleteCookies(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "deleteCookies expects (window, name[, url]).");
    WinEntry* e = requireOpenWin(vm, args[0], "deleteCookies");
    if (!e) return false;
    std::string name, url;
    if (!wvExpectStrArg(vm, args[1], "deleteCookies(name)", name)) return false;
    if (argc >= 3 && zera_isString(args[2])) wvExpectStrArg(vm, args[2], "deleteCookies(url)", url);
    wvBackendDeleteCookies(e, name, url);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinInitScript(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "initScript expects (window, js).");
    WinEntry* e = requireOpenWin(vm, args[0], "initScript");
    if (!e) return false;
    std::string js;
    if (!wvExpectStrArg(vm, args[1], "initScript", js)) return false;
    webview_init(e->wv, js.c_str());
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinExec(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "exec expects (window, js).");
    WinEntry* e = requireOpenWin(vm, args[0], "exec");
    if (!e) return false;
    std::string js;
    if (!wvExpectStrArg(vm, args[1], "exec", js)) return false;
    webview_eval(e->wv, js.c_str());
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinEvalAsync(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "eval expects (window, js).");
    WinEntry* e = requireOpenWin(vm, args[0], "eval");
    if (!e) return false;
    std::string js;
    if (!wvExpectStrArg(vm, args[1], "eval", js)) return false;

    int futPin = -1;
    zeraValue fut = newPinnedFuture(vm, futPin);
    enqueueOrRunEval(e, std::move(js), futPin);
    *out = fut;
    return true;
}

static bool bindFunctionHelper(zeraVM* vm, WinEntry* e, const std::string& name, zeraValue fn, bool allowReserved) {
    if (!isValidJsIdent(name)) {
        return zera_throwError(vm, ZERA_ERR_VALUE,
                               "bind() name must be a valid JS identifier [A-Za-z_][A-Za-z0-9_]*, got '%s'.",
                               name.c_str());
    }
    if (!allowReserved && isReservedBindName(name)) {
        return zera_throwError(vm, ZERA_ERR_VALUE,
                               "Cannot bind reserved internal bridge name '%s'.",
                               name.c_str());
    }
    auto existing = e->boundPins.find(name);
    if (existing != e->boundPins.end()) {
        wvUnpin(vm, existing->second);
        e->boundPins.erase(existing);
        e->bindCookies.erase(name);
        webview_unbind(e->wv, name.c_str());
    }

    e->boundPins[name] = wvPin(vm, fn);
    auto cookie = std::make_unique<BindCookie>();
    cookie->winId = e->id;
    cookie->fnName = name;
    BindCookie* rawCookie = cookie.get();
    e->bindCookies[name] = std::move(cookie);
    webview_bind(e->wv, name.c_str(), onJsBindInvoke, rawCookie);

    if (!e->allowSubframeIpc && name != "__zeraEvalRet") {
        std::string guard =
            "if(window.self!==window.top){try{Object.defineProperty(window," +
            wvJsonQuote(name) +
            ",{value:function(){return Promise.reject(new Error('Zera IPC disabled inside iframes.'));},"
            "configurable:false,writable:false});}catch(_){}}";
        webview_init(e->wv, guard.c_str());
    }
    return true;
}

static bool fnWinBind(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3 || !zera_isCallable(args[2])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "bind expects (window, name, callback).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "bind");
    if (!e) return false;
    std::string name;
    if (!wvExpectStrArg(vm, args[1], "bind(name)", name)) return false;
    if (!bindFunctionHelper(vm, e, name, args[2], false)) return false;
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinBindInternal(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3 || !zera_isCallable(args[2])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "bindInternal expects (window, name, callback).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "bindInternal");
    if (!e) return false;
    std::string name;
    if (!wvExpectStrArg(vm, args[1], "bindInternal(name)", name)) return false;
    if (!bindFunctionHelper(vm, e, name, args[2], true)) return false;
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinUnbind(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "unbind expects (window, name).");
    WinEntry* e = requireOpenWin(vm, args[0], "unbind");
    if (!e) return false;
    std::string name;
    if (!wvExpectStrArg(vm, args[1], "unbind", name)) return false;
    if (isReservedBindName(name)) {
        return zera_throwError(vm, ZERA_ERR_VALUE,
                               "Cannot unbind reserved internal bridge name '%s'.",
                               name.c_str());
    }
    auto it = e->boundPins.find(name);
    if (it != e->boundPins.end()) {
        wvUnpin(vm, it->second);
        e->boundPins.erase(it);
        e->bindCookies.erase(name);
        webview_unbind(e->wv, name.c_str());
    }
    *out = ZERA_NULL_VAL;
    return true;
}

static bool buildSafeJsInvokeScriptArgs(zeraVM* vm, zeraValue fnArg, zeraValue arrArg,
                                          const char* fnName, std::string& outJs) {
    std::string jsFn;
    if (!wvExpectStrArg(vm, fnArg, fnName, jsFn)) return false;
    if (!isValidDottedJsPath(jsFn)) {
        zera_throwError(vm, ZERA_ERR_VALUE,
                        "%s expects a safe dotted JS identifier, got '%s'.", fnName, jsFn.c_str());
        return false;
    }
    if (!zera_isArray(arrArg)) {
        zera_throwError(vm, ZERA_ERR_TYPE, "%s expects arguments Array.", fnName);
        return false;
    }
    std::string arrJson = "[";
    int n = zera_arrayLength(arrArg);
    for (int i = 0; i < n; i++) {
        if (i > 0) arrJson.push_back(',');
        arrJson += wvZeraToJson(vm, zera_arrayGet(arrArg, i));
    }
    arrJson.push_back(']');
    outJs = "(window.zera && window.zera.__invoke(" + wvJsonQuote(jsFn) + "," + arrJson + "))";
    return true;
}

static bool fnWinCallJsArgs(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3) return zera_throwError(vm, ZERA_ERR_TYPE, "call expects (window, jsFn, argsArray).");
    WinEntry* e = requireOpenWin(vm, args[0], "call");
    if (!e) return false;
    std::string js;
    if (!buildSafeJsInvokeScriptArgs(vm, args[1], args[2], "call", js)) return false;
    js.push_back(';');
    webview_eval(e->wv, js.c_str());
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinCallJsAsyncArgs(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3) return zera_throwError(vm, ZERA_ERR_TYPE, "callAsync expects (window, jsFn, argsArray).");
    WinEntry* e = requireOpenWin(vm, args[0], "callAsync");
    if (!e) return false;
    std::string js;
    if (!buildSafeJsInvokeScriptArgs(vm, args[1], args[2], "callAsync", js)) return false;

    int futPin = -1;
    zeraValue fut = newPinnedFuture(vm, futPin);
    enqueueOrRunEval(e, std::move(js), futPin);
    *out = fut;
    return true;
}

static bool setStringPatternList(zeraVM* vm, zeraValue arg, const char* fnName,
                                 std::vector<std::string>& dest, bool* outEnabled) {
    if (zera_isNull(arg)) {
        dest.clear();
        if (outEnabled) *outEnabled = false;
        return true;
    }
    if (!zera_isArray(arg)) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "%s expects an Array of URL patterns or Null.", fnName);
    }
    dest.clear();
    int n = zera_arrayLength(arg);
    for (int i = 0; i < n; i++) {
        zeraValue item = zera_arrayGet(arg, i);
        if (!zera_isString(item)) {
            return zera_throwError(vm, ZERA_ERR_TYPE, "%s entries must be strings.", fnName);
        }
        const char* s = zera_asCString(item);
        int len = zera_stringLength(item);
        dest.emplace_back(s ? s : "", len > 0 ? static_cast<size_t>(len) : 0);
    }
    if (outEnabled) *outEnabled = true;
    return true;
}

static bool fnWinSetTrustedOrigins(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setTrustedOrigins expects (window, ArrayOrNull).");
    WinEntry* e = requireOpenWin(vm, args[0], "setTrustedOrigins");
    if (!e) return false;
    if (!setStringPatternList(vm, args[1], "setTrustedOrigins", e->trustedOrigins, &e->trustedOriginsEnabled)) {
        return false;
    }
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetAllowedUrls(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setAllowedUrls expects (window, ArrayOrNull).");
    WinEntry* e = requireOpenWin(vm, args[0], "setAllowedUrls");
    if (!e) return false;
    if (!setStringPatternList(vm, args[1], "setAllowedUrls", e->allowedUrls, nullptr)) {
        return false;
    }
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetBlockExternal(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isBool(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setBlockExternal expects (window, Bool).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setBlockExternal");
    if (!e) return false;
    e->blockExternal = zera_asBool(args[1]);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetSafeErrors(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isBool(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setSafeErrors expects (window, Bool).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setSafeErrors");
    if (!e) return false;
    e->safeErrors = zera_asBool(args[1]);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinResolveBind(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 4 || !zera_isBool(args[2])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "resolveBind expects (window, seq, ok, value).");
    }
    int64_t id = 0;
    if (!extractWinId(vm, args[0], "resolveBind", &id)) return false;
    WinEntry* e = wvFindWindow(id);
    if (!e || e->closed) {
        *out = ZERA_NULL_VAL;
        return true;
    }
    std::string seq;
    if (!wvExpectStrArg(vm, args[1], "resolveBind(seq)", seq)) return false;
    bool ok = zera_asBool(args[2]);
    std::string payload = wvZeraToJson(vm, args[3]);
    webview_return(e->wv, seq.c_str(), ok ? 0 : 1, payload.c_str());
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinEmit(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "emit expects (window, event[, data]).");
    WinEntry* e = requireOpenWin(vm, args[0], "emit");
    if (!e) return false;
    std::string ev;
    if (!wvExpectStrArg(vm, args[1], "emit(event)", ev)) return false;
    zeraValue data = (argc >= 3) ? args[2] : ZERA_NULL_VAL;
    std::string js = "window.zera && window.zera.__dispatch(" +
                     wvJsonQuote(ev) + "," + wvZeraToJson(vm, data) + ");";
    webview_eval(e->wv, js.c_str());
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinOnEvent(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 3) return zera_throwError(vm, ZERA_ERR_TYPE, "onEvent expects (window, event, callbackOrNull).");
    WinEntry* e = requireOpenWin(vm, args[0], "onEvent");
    if (!e) return false;
    std::string ev;
    if (!wvExpectStrArg(vm, args[1], "onEvent", ev)) return false;
    zeraValue cb = args[2];
    if (!zera_isNull(cb) && !zera_isCallable(cb)) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "onEvent expects a function or Null.");
    }

    int* slot = nullptr;
    if      (ev == "ready")      slot = &e->onReadyPin;
    else if (ev == "load")       slot = &e->onLoadPin;
    else if (ev == "navigate")   slot = &e->onNavigatePin;
    else if (ev == "title")      slot = &e->onTitlePin;
    else if (ev == "move")       slot = &e->onMovePin;
    else if (ev == "resize")     slot = &e->onResizePin;
    else if (ev == "focus")      slot = &e->onFocusPin;
    else if (ev == "blur")       slot = &e->onBlurPin;
    else if (ev == "maximize")   slot = &e->onMaximizePin;
    else if (ev == "minimize")   slot = &e->onMinimizePin;
    else if (ev == "restore")    slot = &e->onRestorePin;
    else if (ev == "close")      slot = &e->onClosePin;
    else if (ev == "newWindow")  slot = &e->onNewWindowPin;
    else if (ev == "download")   slot = &e->onDownloadPin;
    else if (ev == "permission") slot = &e->onPermissionPin;
    else if (ev == "fileDrop")   slot = &e->onFileDropPin;
    else {
        return zera_throwError(vm, ZERA_ERR_VALUE, "Unknown window event '%s'.", ev.c_str());
    }

    wvReplacePin(vm, *slot, cb);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinRun(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "run expects window.");
    WinEntry* e = requireOpenWin(vm, args[0], "run");
    if (!e) return false;
    wvEnsureRuntime(vm);
    zeraValue dummy = ZERA_NULL_VAL;
    if (!zera_loopRun(vm, ZERA_NULL_VAL, &dummy)) return false;
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinRunAsync(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "runAsync expects window.");
    int64_t id = 0;
    if (!extractWinId(vm, args[0], "runAsync", &id)) return false;
    wvEnsureRuntime(vm);

    zeraValue fut = zera_newFuture(vm);
    WinEntry* e = wvFindWindow(id);
    if (!e || e->closed) {
        zera_push(vm, fut);
        zera_resolveFuture(vm, fut, ZERA_NULL_VAL);
        zera_pop(vm);
    } else {
        zera_push(vm, fut);
        e->runFuturePins.push_back(wvPin(vm, fut));
        zera_pop(vm);
    }
    *out = fut;
    return true;
}

static bool fnAppRun(zeraVM* vm, int /*argc*/, zeraValue* /*args*/, zeraValue* out) {
    wvEnsureRuntime(vm);
    if (!wvHasPendingWork()) {
        *out = ZERA_NULL_VAL;
        return true;
    }
    zeraValue dummy = ZERA_NULL_VAL;
    if (!zera_loopRun(vm, ZERA_NULL_VAL, &dummy)) return false;
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnAppRunAsync(zeraVM* vm, int /*argc*/, zeraValue* /*args*/, zeraValue* out) {
    wvEnsureRuntime(vm);
    zeraValue fut = zera_newFuture(vm);
    if (!wvHasPendingWork()) {
        zera_push(vm, fut);
        zera_resolveFuture(vm, fut, ZERA_NULL_VAL);
        zera_pop(vm);
    } else {
        zera_push(vm, fut);
        rt().appRunFuturePins.push_back(wvPin(vm, fut));
        zera_pop(vm);
    }
    *out = fut;
    return true;
}

static bool fnAppQuit(zeraVM* vm, int /*argc*/, zeraValue* /*args*/, zeraValue* out) {
    (void)vm;
    rt().quitRequested = true;
    wvCloseAllWindows();
    wvCleanupAllTrays();
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnVersion(zeraVM* vm, int /*argc*/, zeraValue* /*args*/, zeraValue* out) {
    const webview_version_info_t* v = webview_version();
    std::string ver = v ? v->version_number : "0.12.0";
    *out = zera_valString(vm, ver.data(), static_cast<int>(ver.size()));
    return true;
}

static bool fnWinLoadFile(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "loadFile expects (window, path).");
    WinEntry* e = requireOpenWin(vm, args[0], "loadFile");
    if (!e) return false;
    if (e->sandbox && !e->allowFileNavigation) {
        return zera_throwError(vm, ZERA_ERR_VALUE,
                               "loadFile() is blocked in sandbox mode unless allowFileNavigation is enabled.");
    }
    std::string path;
    if (!wvExpectStrArg(vm, args[1], "loadFile(path)", path)) return false;

    std::string fileUrl;
#ifdef _WIN32
    std::wstring wp = wvUtf8ToWide(path);
    wchar_t absBuf[2048] = {};
    DWORD absLen = GetFullPathNameW(wp.c_str(), static_cast<DWORD>(sizeof(absBuf) / sizeof(absBuf[0])), absBuf, nullptr);
    std::wstring absW = (absLen > 0 && absLen < 2048) ? std::wstring(absBuf, absLen) : wp;
    DWORD attr = GetFileAttributesW(absW.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return zera_throwError(vm, ZERA_ERR_VALUE, "loadFile(): file not found: %s", path.c_str());
    }
    std::string absUtf8 = wvWideToUtf8(absW);
    for (char& ch : absUtf8) {
        if (ch == '\\') ch = '/';
    }
    if (absUtf8.size() >= 2 && absUtf8[1] == ':') {
        fileUrl = "file:///" + absUtf8;
    } else {
        fileUrl = "file://" + absUtf8;
    }
#else
    char resolved[PATH_MAX];
    const char* abs = realpath(path.c_str(), resolved);
    if (!abs) {
        return zera_throwError(vm, ZERA_ERR_VALUE, "loadFile(): file not found: %s", path.c_str());
    }
    fileUrl = std::string("file://") + abs;
#endif
    webview_navigate(e->wv, fileUrl.c_str());
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinInjectCss(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "injectCss expects (window, css).");
    WinEntry* e = requireOpenWin(vm, args[0], "injectCss");
    if (!e) return false;
    std::string css;
    if (!wvExpectStrArg(vm, args[1], "injectCss(css)", css)) return false;

    if (e->ready) {
        std::string js =
            "(() => { const s = document.createElement('style'); "
            "s.setAttribute('data-zera-injected', '1'); "
            "s.textContent = " + wvJsonQuote(css) + "; "
            "(document.head || document.documentElement).appendChild(s); })();";
        webview_eval(e->wv, js.c_str());
    } else {
        e->queuedCss.push_back(std::move(css));
    }
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinWatchFolder(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "watchFolder expects (window, folder[, callback]).");
    WinEntry* e = requireOpenWin(vm, args[0], "watchFolder");
    if (!e) return false;
    std::string dir;
    if (!wvExpectStrArg(vm, args[1], "watchFolder(folder)", dir)) return false;

    zeraValue cb = (argc >= 3) ? args[2] : ZERA_NULL_VAL;
    if (!zera_isNull(cb) && !zera_isCallable(cb)) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "watchFolder callback must be a function or Null.");
    }

    std::string errOut;
    if (!wvBackendWatchFolder(e, dir, errOut)) {
        return zera_throwError(vm, ZERA_ERR_VALUE, "%s", errOut.c_str());
    }
    wvReplacePin(vm, e->watchCallbackPin, cb);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinUnwatchFolder(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "unwatchFolder");
    if (!e) return false;
    wvBackendUnwatchFolder(e);
    wvUnpin(vm, e->watchCallbackPin);
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinInfo(zeraVM* vm, int /*argc*/, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "info");
    if (!e) return false;

    int cw = e->width, ch = e->height, px = 0, py = 0;
    wvBackendGetSize(e, cw, ch);
    wvBackendGetPosition(e, px, py);
    std::string title     = wvBackendGetTitle(e);
    std::string url       = wvBackendGetUrl(e);
    std::string pageTitle = wvBackendGetPageTitle(e);
    bool vis  = wvBackendIsVisible(e);
    bool foc  = wvBackendIsFocused(e);
    bool minz = wvBackendIsMinimized(e);
    bool maxz = wvBackendIsMaximized(e);
    double z  = wvBackendGetZoom(e);

    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);

    auto setStr = [&](const char* k, const std::string& val) {
        zeraValue sv = zera_valString(vm, val.data(), static_cast<int>(val.size()));
        zera_push(vm, sv);
        zera_mapSetStr(vm, m, k, sv);
        zera_pop(vm);
    };

    zeraValue szMap = zera_valMap(vm);
    zera_push(vm, szMap);
    zera_mapSetStr(vm, szMap, "width", zera_valInt(vm, cw));
    zera_mapSetStr(vm, szMap, "height", zera_valInt(vm, ch));
    zera_mapSetStr(vm, m, "size", szMap);
    zera_pop(vm);

    zeraValue posMap = zera_valMap(vm);
    zera_push(vm, posMap);
    zera_mapSetStr(vm, posMap, "x", zera_valInt(vm, px));
    zera_mapSetStr(vm, posMap, "y", zera_valInt(vm, py));
    zera_mapSetStr(vm, m, "position", posMap);
    zera_pop(vm);

    zera_mapSetStr(vm, m, "id", zera_valInt(vm, e->id));
    setStr("title", title);
    setStr("url", url);
    setStr("pageTitle", pageTitle);
    zera_mapSetStr(vm, m, "visible", zera_valBool(vis));
    zera_mapSetStr(vm, m, "focused", zera_valBool(foc));
    zera_mapSetStr(vm, m, "minimized", zera_valBool(minz));
    zera_mapSetStr(vm, m, "maximized", zera_valBool(maxz));
    zera_mapSetStr(vm, m, "fullscreen", zera_valBool(e->fullscreen));
    zera_mapSetStr(vm, m, "alwaysOnTop", zera_valBool(e->alwaysOnTop));
    zera_mapSetStr(vm, m, "muted", zera_valBool(e->muted));
    zera_mapSetStr(vm, m, "zoom", zera_valFloat(z));
    zera_mapSetStr(vm, m, "sandbox", zera_valBool(e->sandbox));
    zera_mapSetStr(vm, m, "blockExternal", zera_valBool(e->blockExternal));
    zera_mapSetStr(vm, m, "safeErrors", zera_valBool(e->safeErrors));

    zera_pop(vm);
    *out = m;
    return true;
}

static bool fnAppWindowIds(zeraVM* vm, int /*argc*/, zeraValue* /*args*/, zeraValue* out) {
    zeraValue arr = zera_valArray(vm);
    zera_push(vm, arr);
    for (const auto& kv : rt().windows) {
        if (kv.second && !kv.second->closed) {
            zera_arrayAppend(vm, arr, zera_valInt(vm, kv.first));
        }
    }
    zera_pop(vm);
    *out = arr;
    return true;
}

static bool fnIsAvailable(zeraVM* /*vm*/, int /*argc*/, zeraValue* /*args*/, zeraValue* out) {
    *out = zera_valBool(wvBackendIsAvailable());
    return true;
}

static bool fnRuntimeInfo(zeraVM* vm, int /*argc*/, zeraValue* /*args*/, zeraValue* out) {
    bool avail = false;
    std::string rtVer, engine = "unknown", plat = "unknown";
    wvBackendRuntimeInfo(avail, rtVer, engine, plat);
    const webview_version_info_t* v = webview_version();
    std::string wvVer = v ? v->version_number : "0.12.0";

    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    auto setS = [&](const char* k, const std::string& val) {
        zeraValue sv = zera_valString(vm, val.data(), static_cast<int>(val.size()));
        zera_push(vm, sv);
        zera_mapSetStr(vm, m, k, sv);
        zera_pop(vm);
    };
    zera_mapSetStr(vm, m, "available", zera_valBool(avail));
    setS("runtimeVersion", rtVer);
    setS("webviewVersion", wvVer);
    setS("engine", engine);
    setS("platform", plat);
    zera_pop(vm);
    *out = m;
    return true;
}

void wvRegisterWindowFns(std::vector<zeraModuleEntry>& out) {
    auto add = [&](const char* name, zeraBuiltinFn fn, int arity) {
        out.push_back(zeraModuleEntry{ name, arity, fn, false, ZERA_NULL_VAL });
    };
    add("setRuntimeHelpers",         fnSetRuntimeHelpers,         2);
    add("winCreate",                 fnWinCreate,                 -1);
    add("winSetAsyncBindHelper",     fnWinSetAsyncBindHelper,     2);
    add("winReadyFuture",            fnWinReadyFuture,            1);
    add("winShow",                   fnWinShow,                   1);
    add("winHide",                   fnWinHide,                   1);
    add("winFocus",                  fnWinFocus,                  1);
    add("winClose",                  fnWinClose,                  1);
    add("winIsClosed",               fnWinIsClosed,               1);
    add("winIsVisible",              fnWinIsVisible,              1);
    add("winIsFocused",              fnWinIsFocused,              1);
    add("winGetTitle",               fnWinGetTitle,               1);
    add("winSetTitle",               fnWinSetTitle,               2);
    add("winGetSize",                fnWinGetSize,                1);
    add("winSetSize",                fnWinSetSize,                3);
    add("winSetMinSize",             fnWinSetMinSize,             3);
    add("winSetMaxSize",             fnWinSetMaxSize,             3);
    add("winGetPosition",            fnWinGetPosition,            1);
    add("winSetPosition",            fnWinSetPosition,            3);
    add("winCenter",                 fnWinCenter,                 1);
    add("winSetResizable",           fnWinSetResizable,           2);
    add("winMinimize",               fnWinMinimize,               1);
    add("winMaximize",               fnWinMaximize,               1);
    add("winRestore",                fnWinRestore,                1);
    add("winIsMinimized",            fnWinIsMinimized,            1);
    add("winIsMaximized",            fnWinIsMaximized,            1);
    add("winSetFullscreen",          fnWinSetFullscreen,          2);
    add("winIsFullscreen",           fnWinIsFullscreen,           1);
    add("winSetAlwaysOnTop",         fnWinSetAlwaysOnTop,         2);
    add("winIsAlwaysOnTop",          fnWinIsAlwaysOnTop,          1);
    add("winFlash",                  fnWinFlash,                  -1);
    add("winStartDrag",              fnWinStartDrag,              1);
    add("winScreen",                 fnWinScreen,                 1);
    add("winSetDarkMode",            fnWinSetDarkMode,            2);
    add("winSetOpacity",             fnWinSetOpacity,             2);
    add("winSetBackground",          fnWinSetBackground,          -1);
    add("winSetIcon",                fnWinSetIcon,                2);
    add("winSetHtml",                fnWinSetHtml,                2);
    add("winNavigate",               fnWinNavigate,               2);
    add("winServeFolder",            fnWinServeFolder,            3);
    add("winOnRequest",              fnWinOnRequest,              3);
    add("winReload",                 fnWinReload,                 1);
    add("winStop",                   fnWinStop,                   1);
    add("winBack",                   fnWinBack,                   1);
    add("winForward",                fnWinForward,                1);
    add("winCanGoBack",              fnWinCanGoBack,              1);
    add("winCanGoForward",           fnWinCanGoForward,           1);
    add("winUrl",                    fnWinUrl,                    1);
    add("winPageTitle",              fnWinPageTitle,              1);
    add("winZoom",                   fnWinZoom,                   1);
    add("winSetZoom",                fnWinSetZoom,                2);
    add("winSetUserAgent",           fnWinSetUserAgent,           2);
    add("winSetContextMenu",         fnWinSetContextMenu,         2);
    add("winSetDevTools",            fnWinSetDevTools,            2);
    add("winOpenDevTools",           fnWinOpenDevTools,           1);
    add("winClearCache",             fnWinClearCache,             1);
    add("winClearCookies",           fnWinClearCookies,           1);
    add("winPrintPage",              fnWinPrintPage,              1);
    add("winSetStatusBar",           fnWinSetStatusBar,           2);
    add("winSetAcceleratorKeys",     fnWinSetAcceleratorKeys,     2);
    add("winSetMuted",               fnWinSetMuted,               2);
    add("winIsMuted",                fnWinIsMuted,                1);
    add("winScreenshotAsync",        fnWinScreenshotAsync,        -1);
    add("winPrintToPdfAsync",        fnWinPrintToPdfAsync,        -1);
    add("winClearBrowsingDataAsync", fnWinClearBrowsingDataAsync, -1);
    add("winCookiesAsync",           fnWinCookiesAsync,           -1);
    add("winSetCookie",              fnWinSetCookie,              2);
    add("winDeleteCookies",          fnWinDeleteCookies,          -1);
    add("winLoadFile",               fnWinLoadFile,               2);
    add("winInjectCss",              fnWinInjectCss,              2);
    add("winWatchFolder",            fnWinWatchFolder,            -1);
    add("winUnwatchFolder",          fnWinUnwatchFolder,          1);
    add("winInfo",                   fnWinInfo,                   1);
    add("appWindowIds",              fnAppWindowIds,              0);
    add("isAvailable",               fnIsAvailable,               0);
    add("runtimeInfo",               fnRuntimeInfo,               0);
    add("winInitScript",             fnWinInitScript,             2);
    add("winExec",                   fnWinExec,                   2);
    add("winEvalAsync",              fnWinEvalAsync,              2);
    add("winBind",                   fnWinBind,                   3);
    add("winBindInternal",           fnWinBindInternal,           3);
    add("winUnbind",                 fnWinUnbind,                 2);
    add("winCallJsArgs",             fnWinCallJsArgs,             3);
    add("winCallJsAsyncArgs",        fnWinCallJsAsyncArgs,        3);
    add("winSetTrustedOrigins",      fnWinSetTrustedOrigins,      2);
    add("winSetAllowedUrls",         fnWinSetAllowedUrls,         2);
    add("winSetBlockExternal",       fnWinSetBlockExternal,       2);
    add("winSetSafeErrors",          fnWinSetSafeErrors,          2);
    add("winResolveBind",            fnWinResolveBind,            4);
    add("winEmit",                   fnWinEmit,                   -1);
    add("winOnEvent",                fnWinOnEvent,                3);
    add("winRun",                    fnWinRun,                    1);
    add("winRunAsync",               fnWinRunAsync,               1);
    add("appRun",                    fnAppRun,                    0);
    add("appRunAsync",               fnAppRunAsync,               0);
    add("appQuit",                   fnAppQuit,                   0);
    add("version",                   fnVersion,                   0);
}

} // namespace zwv
