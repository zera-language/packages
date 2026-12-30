#define _CRT_SECURE_NO_WARNINGS
#include <zera.h>
#include <curl/curl.h>

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char*  data;
    size_t len;
    size_t cap;
    size_t maxBytes;
    bool   overflow;
} CurlBuf;

typedef struct CurlTask {
    CURL*               easy;
    struct curl_slist*  headersList;
    char*               postBody;
    size_t              postLen;
    FILE*               outFile;
    CurlBuf             respBody;
    CurlBuf             respHeaders;
    int                 futurePin;
    char                errBuf[CURL_ERROR_SIZE];
    bool                aborted;
    struct CurlTask*    next;
} CurlTask;

static zeraVM*   g_vm = NULL;
static CURLM*    g_multi = NULL;
static CurlTask* g_tasks = NULL;
static int       g_loopHookId = -1;
static bool      g_curlInited = false;
static int       g_mapKeysHelperPin = -1;
static int       g_wrapResponsePin = -1;

static void curl_ensureGlobalInit(void) {
    if (!g_curlInited) {
        curl_global_init(CURL_GLOBAL_DEFAULT);
        g_curlInited = true;
    }
    if (g_multi == NULL) {
        g_multi = curl_multi_init();
    }
}

static bool buf_append(CurlBuf* b, const char* ptr, size_t n) {
    if (b->maxBytes > 0 && b->len + n > b->maxBytes) {
        b->overflow = true;
        return false;
    }
    if (b->len + n + 1 > b->cap) {
        size_t newCap = b->cap == 0 ? 4096 : b->cap * 2;
        while (newCap < b->len + n + 1) newCap *= 2;
        char* nb = (char*)realloc(b->data, newCap);
        if (!nb) return false;
        b->data = nb;
        b->cap = newCap;
    }
    if (n > 0) memcpy(b->data + b->len, ptr, n);
    b->len += n;
    b->data[b->len] = '\0';
    return true;
}

static size_t write_body_cb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    CurlTask* t = (CurlTask*)userdata;
    size_t total = size * nmemb;
    if (total == 0) return 0;
    if (t->outFile != NULL) {
        if (t->respBody.maxBytes > 0 && t->respBody.len + total > t->respBody.maxBytes) {
            t->respBody.overflow = true;
            return 0;
        }
        size_t written = fwrite(ptr, 1, total, t->outFile);
        t->respBody.len += written;
        return written;
    }
    if (!buf_append(&t->respBody, ptr, total)) {
        return 0;
    }
    return total;
}

static size_t write_header_cb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    CurlTask* t = (CurlTask*)userdata;
    size_t total = size * nmemb;
    if (total == 0) return 0;
    if (!buf_append(&t->respHeaders, ptr, total)) {
        return 0;
    }
    return total;
}

static zeraValue parse_headers_map(zeraVM* vm, const char* raw, size_t len) {
    zeraValue map = zera_valMap(vm);
    zera_push(vm, map);
    if (!raw || len == 0) {
        zera_pop(vm);
        return map;
    }

    size_t i = 0;
    while (i < len) {
        size_t lineStart = i;
        while (i < len && raw[i] != '\n' && raw[i] != '\r') i++;
        size_t lineEnd = i;
        while (i < len && (raw[i] == '\r' || raw[i] == '\n')) i++;

        // Skip empty lines and HTTP status lines ("HTTP/...").
        if (lineEnd == lineStart) continue;
        if (lineEnd - lineStart >= 5 && strncmp(raw + lineStart, "HTTP/", 5) == 0) {
            // Reset headers on redirect so final response headers win.
            zera_mapClearVal(map);
            continue;
        }
        const char* colon = (const char*)memchr(raw + lineStart, ':', lineEnd - lineStart);
        if (!colon) continue;

        size_t klen = (size_t)(colon - (raw + lineStart));
        while (klen > 0 && (raw[lineStart + klen - 1] == ' ' || raw[lineStart + klen - 1] == '\t')) {
            klen--;
        }
        if (klen == 0) continue;

        char* lowerKey = (char*)malloc(klen + 1);
        if (!lowerKey) continue;
        for (size_t j = 0; j < klen; j++) {
            lowerKey[j] = (char)tolower((unsigned char)raw[lineStart + j]);
        }
        lowerKey[klen] = '\0';

        size_t vstart = (size_t)(colon - raw) + 1;
        while (vstart < lineEnd && (raw[vstart] == ' ' || raw[vstart] == '\t')) vstart++;
        size_t vend = lineEnd;
        while (vend > vstart && (raw[vend - 1] == ' ' || raw[vend - 1] == '\t')) vend--;

        zeraValue kv = zera_valString(vm, lowerKey, (int)klen);
        free(lowerKey);
        zera_push(vm, kv);
        zeraValue vv = zera_valString(vm, raw + vstart, (int)(vend - vstart));
        zera_push(vm, vv);
        zera_mapSetVal(vm, map, kv, vv);
        zera_pop(vm);
        zera_pop(vm);
    }

    zera_pop(vm);
    return map;
}

static zeraValue build_response_value(zeraVM* vm, CurlTask* t) {
    long status = 0;
    double elapsedSec = 0.0;
    const char* effUrl = NULL;
    const char* ctype = NULL;

    curl_easy_getinfo(t->easy, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_getinfo(t->easy, CURLINFO_TOTAL_TIME, &elapsedSec);
    curl_easy_getinfo(t->easy, CURLINFO_EFFECTIVE_URL, &effUrl);
    curl_easy_getinfo(t->easy, CURLINFO_CONTENT_TYPE, &ctype);

    zeraValue map = zera_valMap(vm);
    zera_push(vm, map);

    zera_mapSetStr(vm, map, "status", zera_valInt(vm, (int64_t)status));
    zera_mapSetStr(vm, map, "ok", zera_valBool(status >= 200 && status < 300));
    zera_mapSetStr(vm, map, "elapsedMs", zera_valFloat(elapsedSec * 1000.0));
    zera_mapSetStr(vm, map, "bytes", zera_valInt(vm, (int64_t)t->respBody.len));

    zeraValue urlVal = zera_valCString(vm, effUrl ? effUrl : "");
    zera_push(vm, urlVal);
    zera_mapSetStr(vm, map, "url", urlVal);
    zera_pop(vm);

    zeraValue ctVal = zera_valCString(vm, ctype ? ctype : "");
    zera_push(vm, ctVal);
    zera_mapSetStr(vm, map, "contentType", ctVal);
    zera_pop(vm);

    zeraValue hdrs = parse_headers_map(vm, t->respHeaders.data, t->respHeaders.len);
    zera_push(vm, hdrs);
    zera_mapSetStr(vm, map, "headers", hdrs);
    zera_pop(vm);

    zeraValue bodyVal = t->outFile != NULL
        ? zera_valString(vm, "", 0)
        : zera_valString(vm, t->respBody.data ? t->respBody.data : "", (int)t->respBody.len);
    zera_push(vm, bodyVal);
    zera_mapSetStr(vm, map, "body", bodyVal);
    zera_pop(vm);

    // Optional Zera Response class wrapper registered at module init.
    if (g_wrapResponsePin >= 0) {
        zeraValue wrapFn = zera_getPinnedValue(vm, g_wrapResponsePin);
        if (zera_isCallable(wrapFn)) {
            zeraValue wrapped = ZERA_NULL_VAL;
            if (zera_callFromC(vm, wrapFn, 1, &map, &wrapped)) {
                zera_pop(vm);
                return wrapped;
            }
        }
    }

    zera_pop(vm);
    return map;
}

static void free_task_resources(CurlTask* t) {
    if (!t) return;
    if (t->outFile) {
        fclose(t->outFile);
        t->outFile = NULL;
    }
    if (t->headersList) {
        curl_slist_free_all(t->headersList);
        t->headersList = NULL;
    }
    if (t->easy) {
        if (g_multi) curl_multi_remove_handle(g_multi, t->easy);
        curl_easy_cleanup(t->easy);
        t->easy = NULL;
    }
    free(t->postBody);
    free(t->respBody.data);
    free(t->respHeaders.data);
    if (g_vm && t->futurePin >= 0) {
        zera_unpinValue(g_vm, t->futurePin);
        t->futurePin = -1;
    }
    free(t);
}

static void remove_task_from_list(CurlTask* target) {
    CurlTask** pp = &g_tasks;
    while (*pp) {
        if (*pp == target) {
            *pp = target->next;
            return;
        }
        pp = &(*pp)->next;
    }
}

static void complete_multi_task(CurlTask* t, CURLcode res) {
    if (t->outFile) {
        fclose(t->outFile);
        t->outFile = NULL;
    }
    zeraVM* vm = g_vm;
    if (vm && t->futurePin >= 0) {
        zeraValue fut = zera_getPinnedValue(vm, t->futurePin);
        zera_unpinValue(vm, t->futurePin);
        t->futurePin = -1;

        if (zera_isTask(fut)) {
            if (t->respBody.overflow) {
                zera_rejectFutureError(vm, fut, ZERA_ERR_RUNTIME,
                                       "Response exceeded maxBytes limit.");
            } else if (res != CURLE_OK) {
                const char* detail = t->errBuf[0] ? t->errBuf : curl_easy_strerror(res);
                zera_rejectFutureError(vm, fut, ZERA_ERR_RUNTIME, "curl error (%d): %s",
                                       (int)res, detail);
            } else {
                zeraValue resp = build_response_value(vm, t);
                zera_push(vm, resp);
                zera_resolveFuture(vm, fut, resp);
                zera_pop(vm);
            }
        }
    }
    remove_task_from_list(t);
    free_task_resources(t);
}

static void curl_tick_fn(zeraVM* vm, void* userData, int maxWaitMs, bool* outDidWork) {
    (void)vm;
    (void)userData;
    bool didWork = false;

    if (g_multi && g_tasks != NULL) {
        if (maxWaitMs > 0) {
            int slice = maxWaitMs > 20 ? 20 : maxWaitMs;
            int numfds = 0;
            curl_multi_wait(g_multi, NULL, 0, slice, &numfds);
            if (numfds > 0) didWork = true;
        }

        int stillRunning = 0;
        curl_multi_perform(g_multi, &stillRunning);

        int msgsLeft = 0;
        CURLMsg* msg = NULL;
        while ((msg = curl_multi_info_read(g_multi, &msgsLeft)) != NULL) {
            if (msg->msg == CURLMSG_DONE) {
                didWork = true;
                CURL* easy = msg->easy_handle;
                CURLcode res = msg->data.result;
                CurlTask* match = NULL;
                for (CurlTask* cur = g_tasks; cur != NULL; cur = cur->next) {
                    if (cur->easy == easy) {
                        match = cur;
                        break;
                    }
                }
                if (match) {
                    complete_multi_task(match, res);
                }
            }
        }
    }

    if (outDidWork) *outDidWork = didWork;
}

static bool curl_has_pending_fn(void* userData) {
    (void)userData;
    return g_tasks != NULL;
}

static void curl_cleanup_fn(void* userData) {
    (void)userData;
    while (g_tasks != NULL) {
        CurlTask* t = g_tasks;
        g_tasks = t->next;
        if (g_vm && t->futurePin >= 0) {
            zeraValue fut = zera_getPinnedValue(g_vm, t->futurePin);
            if (zera_isTask(fut)) {
                zera_rejectFutureError(g_vm, fut, ZERA_ERR_RUNTIME, "curl shut down before completion.");
            }
        }
        free_task_resources(t);
    }
    if (g_multi) {
        curl_multi_cleanup(g_multi);
        g_multi = NULL;
    }
    if (g_vm && g_mapKeysHelperPin >= 0) {
        zera_unpinValue(g_vm, g_mapKeysHelperPin);
        g_mapKeysHelperPin = -1;
    }
    if (g_vm && g_wrapResponsePin >= 0) {
        zera_unpinValue(g_vm, g_wrapResponsePin);
        g_wrapResponsePin = -1;
    }
    g_loopHookId = -1;
}

static void curl_ensure_hook(zeraVM* vm) {
    g_vm = vm;
    curl_ensureGlobalInit();
    if (vm && g_loopHookId < 0) {
        g_loopHookId = zera_loopAddHook(vm, curl_tick_fn, curl_has_pending_fn, curl_cleanup_fn, NULL);
    }
}

static bool map_bool_or(zeraValue map, const char* key, bool fallback) {
    zeraValue v = ZERA_NULL_VAL;
    if (zera_isMap(map) && zera_mapGetStr(map, key, &v) && zera_isBool(v)) {
        return zera_asBool(v);
    }
    return fallback;
}

static int64_t map_int_or(zeraValue map, const char* key, int64_t fallback) {
    zeraValue v = ZERA_NULL_VAL;
    int64_t out = 0;
    if (zera_isMap(map) && zera_mapGetStr(map, key, &v)) {
        if (zera_tryAsInt(v, &out)) return out;
        if (zera_isNumber(v)) return (int64_t)zera_asNumber(v);
    }
    return fallback;
}

static bool prepare_curl_task(zeraVM* vm, const char* method, const char* url,
                              zeraValue opts, CurlTask** outTask) {
    CurlTask* t = (CurlTask*)calloc(1, sizeof(CurlTask));
    if (!t) {
        zera_throwError(vm, ZERA_ERR_RUNTIME, "Out of memory allocating curl task.");
        return false;
    }
    t->futurePin = -1;
    t->respBody.maxBytes = (size_t)map_int_or(opts, "maxBytes", 64 * 1024 * 1024);

    // Optional file destination for streaming downloads.
    zeraValue saveVal = ZERA_NULL_VAL;
    if (zera_isMap(opts) && zera_mapGetStr(opts, "saveTo", &saveVal) && zera_isString(saveVal)) {
        const char* p = zera_asCString(saveVal);
        if (p && *p) {
            t->outFile = fopen(p, "wb");
            if (!t->outFile) {
                free_task_resources(t);
                zera_throwError(vm, ZERA_ERR_ACCESS, "Failed to open output file '%s' for writing.", p);
                return false;
            }
        }
    }

    CURL* easy = curl_easy_init();
    if (!easy) {
        free_task_resources(t);
        zera_throwError(vm, ZERA_ERR_RUNTIME, "curl_easy_init() failed.");
        return false;
    }
    t->easy = easy;

    curl_easy_setopt(easy, CURLOPT_ERRORBUFFER, t->errBuf);
    curl_easy_setopt(easy, CURLOPT_URL, url);
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, write_body_cb);
    curl_easy_setopt(easy, CURLOPT_WRITEDATA, t);
    curl_easy_setopt(easy, CURLOPT_HEADERFUNCTION, write_header_cb);
    curl_easy_setopt(easy, CURLOPT_HEADERDATA, t);
    curl_easy_setopt(easy, CURLOPT_USERAGENT, "Zera-curl/1.0");
    curl_easy_setopt(easy, CURLOPT_ACCEPT_ENCODING, "");

    // Secure TLS defaults; opt-out only via `insecure: True`.
    bool insecure = map_bool_or(opts, "insecure", false);
    curl_easy_setopt(easy, CURLOPT_SSL_VERIFYPEER, insecure ? 0L : 1L);
    curl_easy_setopt(easy, CURLOPT_SSL_VERIFYHOST, insecure ? 0L : 2L);

    bool follow = map_bool_or(opts, "followRedirects", true);
    curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, follow ? 1L : 0L);
    curl_easy_setopt(easy, CURLOPT_MAXREDIRS, (long)map_int_or(opts, "maxRedirects", 10));

    int64_t timeoutMs = map_int_or(opts, "timeoutMs", 30000);
    if (timeoutMs > 0) curl_easy_setopt(easy, CURLOPT_TIMEOUT_MS, (long)timeoutMs);
    int64_t connMs = map_int_or(opts, "connectTimeoutMs", 10000);
    if (connMs > 0) curl_easy_setopt(easy, CURLOPT_CONNECTTIMEOUT_MS, (long)connMs);

    // HTTP method setup
    if (strcmp(method, "GET") == 0) {
        curl_easy_setopt(easy, CURLOPT_HTTPGET, 1L);
    } else if (strcmp(method, "HEAD") == 0) {
        curl_easy_setopt(easy, CURLOPT_NOBODY, 1L);
    } else if (strcmp(method, "POST") == 0) {
        curl_easy_setopt(easy, CURLOPT_POST, 1L);
    } else {
        curl_easy_setopt(easy, CURLOPT_CUSTOMREQUEST, method);
    }

    // Headers passed via normalized `[ [key, val], ... ]` OR array `"Key: Value"` via `_headersList`.
    zeraValue hList = ZERA_NULL_VAL;
    if (zera_isMap(opts) && zera_mapGetStr(opts, "_headerLines", &hList) && zera_isArray(hList)) {
        int n = zera_arrayLength(hList);
        for (int i = 0; i < n; i++) {
            zeraValue item = zera_arrayGet(hList, i);
            if (zera_isString(item)) {
                const char* line = zera_asCString(item);
                if (line && *line) {
                    t->headersList = curl_slist_append(t->headersList, line);
                }
            }
        }
    }

    // Body string (`body` already JSON-encoded in Zera when `json` was passed).
    zeraValue bodyVal = ZERA_NULL_VAL;
    if (zera_isMap(opts) && zera_mapGetStr(opts, "body", &bodyVal) && zera_isString(bodyVal)) {
        const char* b = zera_asCString(bodyVal);
        int blen = zera_stringLength(bodyVal);
        if (b && blen >= 0) {
            t->postBody = (char*)malloc((size_t)blen + 1);
            if (t->postBody) {
                memcpy(t->postBody, b, (size_t)blen);
                t->postBody[blen] = '\0';
                t->postLen = (size_t)blen;
                curl_easy_setopt(easy, CURLOPT_POSTFIELDS, t->postBody);
                curl_easy_setopt(easy, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)t->postLen);
            }
        }
    } else if (strcmp(method, "POST") == 0) {
        curl_easy_setopt(easy, CURLOPT_POSTFIELDS, "");
        curl_easy_setopt(easy, CURLOPT_POSTFIELDSIZE, 0L);
    }

    if (t->headersList) {
        curl_easy_setopt(easy, CURLOPT_HTTPHEADER, t->headersList);
    }

    zeraValue proxyVal = ZERA_NULL_VAL;
    if (zera_isMap(opts) && zera_mapGetStr(opts, "proxy", &proxyVal) && zera_isString(proxyVal)) {
        const char* px = zera_asCString(proxyVal);
        if (px && *px) curl_easy_setopt(easy, CURLOPT_PROXY, px);
    }

    zeraValue uaVal = ZERA_NULL_VAL;
    if (zera_isMap(opts) && zera_mapGetStr(opts, "userAgent", &uaVal) && zera_isString(uaVal)) {
        const char* ua = zera_asCString(uaVal);
        if (ua && *ua) curl_easy_setopt(easy, CURLOPT_USERAGENT, ua);
    }

    zeraValue authVal = ZERA_NULL_VAL;
    if (zera_isMap(opts) && zera_mapGetStr(opts, "auth", &authVal) && zera_isMap(authVal)) {
        zeraValue u = ZERA_NULL_VAL, p = ZERA_NULL_VAL;
        const char* us = (zera_mapGetStr(authVal, "user", &u) && zera_isString(u)) ? zera_asCString(u) : "";
        const char* ps = (zera_mapGetStr(authVal, "password", &p) && zera_isString(p)) ? zera_asCString(p) : "";
        curl_easy_setopt(easy, CURLOPT_HTTPAUTH, CURLAUTH_BASIC);
        curl_easy_setopt(easy, CURLOPT_USERNAME, us ? us : "");
        curl_easy_setopt(easy, CURLOPT_PASSWORD, ps ? ps : "");
    }

    *outTask = t;
    return true;
}

static bool fnSetHelpers(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "setHelpers expects (wrapResponseFn).");
    curl_ensure_hook(vm);
    if (g_wrapResponsePin >= 0) zera_unpinValue(vm, g_wrapResponsePin);
    g_wrapResponsePin = zera_isCallable(args[0]) ? zera_pinValue(vm, args[0]) : -1;
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnRequestAsync(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isString(args[0]) || !zera_isString(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "request expects (method, url[, options]).");
    }
    curl_ensure_hook(vm);

    const char* method = zera_asCString(args[0]);
    const char* url = zera_asCString(args[1]);
    zeraValue opts = (argc >= 3 && zera_isMap(args[2])) ? args[2] : ZERA_NULL_VAL;

    CurlTask* t = NULL;
    if (!prepare_curl_task(vm, method, url, opts, &t)) return false;

    zeraValue fut = zera_newFuture(vm);
    zera_push(vm, fut);
    t->futurePin = zera_pinValue(vm, fut);

    CURLMcode mc = curl_multi_add_handle(g_multi, t->easy);
    if (mc != CURLM_OK) {
        zera_pop(vm);
        free_task_resources(t);
        return zera_throwError(vm, ZERA_ERR_RUNTIME, "curl_multi_add_handle failed: %s",
                               curl_multi_strerror(mc));
    }

    t->next = g_tasks;
    g_tasks = t;

    int running = 0;
    curl_multi_perform(g_multi, &running);

    zera_pop(vm);
    *out = fut;
    return true;
}

static bool fnRequestSync(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isString(args[0]) || !zera_isString(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "fetchSync expects (method, url[, options]).");
    }
    curl_ensure_hook(vm);

    const char* method = zera_asCString(args[0]);
    const char* url = zera_asCString(args[1]);
    zeraValue opts = (argc >= 3 && zera_isMap(args[2])) ? args[2] : ZERA_NULL_VAL;

    CurlTask* t = NULL;
    if (!prepare_curl_task(vm, method, url, opts, &t)) return false;

    CURLcode res = curl_easy_perform(t->easy);
    if (t->outFile) {
        fclose(t->outFile);
        t->outFile = NULL;
    }

    if (t->respBody.overflow) {
        free_task_resources(t);
        return zera_throwError(vm, ZERA_ERR_RUNTIME, "Response exceeded maxBytes limit.");
    }
    if (res != CURLE_OK) {
        char errCopy[CURL_ERROR_SIZE];
        snprintf(errCopy, sizeof(errCopy), "%s",
                 t->errBuf[0] ? t->errBuf : curl_easy_strerror(res));
        free_task_resources(t);
        return zera_throwError(vm, ZERA_ERR_RUNTIME, "curl error (%d): %s", (int)res, errCopy);
    }

    zeraValue resp = build_response_value(vm, t);
    free_task_resources(t);
    *out = resp;
    return true;
}

static bool fnUrlEncode(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1 || !zera_isString(args[0])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "urlEncode expects a string.");
    }
    curl_ensureGlobalInit();
    CURL* easy = curl_easy_init();
    if (!easy) return zera_throwError(vm, ZERA_ERR_RUNTIME, "curl_easy_init failed.");
    const char* s = zera_asCString(args[0]);
    int len = zera_stringLength(args[0]);
    char* esc = curl_easy_escape(easy, s ? s : "", len);
    *out = zera_valCString(vm, esc ? esc : "");
    if (esc) curl_free(esc);
    curl_easy_cleanup(easy);
    return true;
}

static bool fnVersion(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    (void)args;
    const char* v = curl_version();
    *out = zera_valCString(vm, v ? v : "libcurl");
    return true;
}

ZERA_EXPORT bool zera_plugin_init(zeraVM* vm, zeraObjModule* mod) {
    if (!vm || !mod) return false;
    curl_ensure_hook(vm);

    const zeraModuleEntry entries[] = {
        ZERA_MODULE_FN("setHelpers",   fnSetHelpers,   1),
        ZERA_MODULE_FN("requestAsync", fnRequestAsync, -1),
        ZERA_MODULE_FN("requestSync",  fnRequestSync,  -1),
        ZERA_MODULE_FN("urlEncode",    fnUrlEncode,    1),
        ZERA_MODULE_FN("version",      fnVersion,      0),
    };
    return zera_moduleExportEntries(vm, mod, entries, (int)(sizeof(entries) / sizeof(entries[0])));
}
