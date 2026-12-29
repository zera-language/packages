#include "wv_common.h"

std::mutex g_wvCtxMutex;
std::unordered_map<int, WvWindowContext*> g_wvContexts;
int g_wvNextWinId = 100;
int g_wvActiveRunId = -1;

#ifdef _WIN32
std::wstring wv_utf8ToWide(const char* utf8Str) {
    if (utf8Str == NULL || utf8Str[0] == '\0') return std::wstring();
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8Str, -1, NULL, 0);
    if (len <= 1) return std::wstring();
    std::wstring out((size_t)(len - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8Str, -1, &out[0], len);
    return out;
}

std::string wv_wideToUtf8(const wchar_t* wideStr) {
    if (wideStr == NULL || wideStr[0] == L'\0') return std::string();
    int len = WideCharToMultiByte(CP_UTF8, 0, wideStr, -1, NULL, 0, NULL, NULL);
    if (len <= 1) return std::string();
    std::string out((size_t)(len - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wideStr, -1, &out[0], len, NULL, NULL);
    return out;
}

void wv_pumpMessages(void) {
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

HWND wv_getHwnd(webview_t wv) {
    return wv != NULL ? (HWND)webview_get_window(wv) : NULL;
}
#endif

bool wv_getWindow(zeraVM* vm, zeraValue handleVal, WvWindowContext** outCtx) {
    if (!zera_isHandle(handleVal, "webview.Window")) {
        zera_throwError(vm, ZERA_ERR_TYPE, "Expected a valid webview.Window handle.");
        return false;
    }
    WvWindowContext* ctx = (WvWindowContext*)zera_asHandleData(handleVal);
    if (ctx == NULL || ctx->destroyed || ctx->wv == NULL) {
        zera_throwError(vm, ZERA_ERR_VALUE, "WebView window handle has been closed.");
        return false;
    }
    *outCtx = ctx;
    return true;
}

void wv_clearPin(zeraVM* vm, int* pinSlot) {
    if (pinSlot != NULL && *pinSlot >= 0) {
        if (vm != NULL) zera_unpinValue(vm, *pinSlot);
        *pinSlot = -1;
    }
}

void wv_setPin(zeraVM* vm, int* pinSlot, zeraValue callback) {
    wv_clearPin(vm, pinSlot);
    if (!zera_isNull(callback)) {
        *pinSlot = zera_pinValue(vm, callback);
    }
}

bool wv_invoke0(WvWindowContext* ctx, int pinId, zeraValue* out) {
    if (ctx == NULL || ctx->vm == NULL || pinId < 0) return true;
    zeraValue cb = zera_getPinnedValue(ctx->vm, pinId);
    if (zera_isNull(cb) || !zera_isCallable(cb)) return true;
    zeraValue res = zera_valNull();
    zera_push(ctx->vm, cb);
    bool ok = zera_callFromC(ctx->vm, cb, 0, NULL, &res);
    zera_pop(ctx->vm);
    if (out != NULL) *out = res;
    return ok;
}

void wv_invoke2Num(WvWindowContext* ctx, int pinId, double a, double b) {
    if (ctx == NULL || ctx->vm == NULL || pinId < 0) return;
    zeraValue cb = zera_getPinnedValue(ctx->vm, pinId);
    if (zera_isNull(cb) || !zera_isCallable(cb)) return;
    zeraValue args[2] = { zera_valFloat(a), zera_valFloat(b) };
    zeraValue res = zera_valNull();
    zera_push(ctx->vm, cb);
    zera_callFromC(ctx->vm, cb, 2, args, &res);
    zera_pop(ctx->vm);
}

void wv_invokeStr(WvWindowContext* ctx, int pinId, const char* text) {
    if (ctx == NULL || ctx->vm == NULL || pinId < 0) return;
    zeraValue cb = zera_getPinnedValue(ctx->vm, pinId);
    if (zera_isNull(cb) || !zera_isCallable(cb)) return;
    zera_push(ctx->vm, cb);
    zeraValue strVal = zera_valCString(ctx->vm, text != NULL ? text : "");
    zera_push(ctx->vm, strVal);
    zeraValue res = zera_valNull();
    zera_callFromC(ctx->vm, cb, 1, &strVal, &res);
    zera_pop(ctx->vm);
    zera_pop(ctx->vm);
}

static std::string wv_jsonEscape(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 2);
    out += '"';
    for (unsigned char c : raw) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", (unsigned int)c);
                    out += buf;
                } else {
                    out += (char)c;
                }
                break;
        }
    }
    out += '"';
    return out;
}

std::string wv_valueToJson(zeraVM* vm, zeraValue val) {
    (void)vm;
    if (zera_isNull(val)) return "null";
    if (zera_isBool(val)) return zera_asBool(val) ? "true" : "false";
    if (zera_isInt(val)) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%lld", (long long)zera_asInt(val));
        return std::string(buf);
    }
    if (zera_isNumber(val)) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.17g", zera_asNumber(val));
        return std::string(buf);
    }
    if (zera_isString(val)) {
        const char* s = zera_asCString(val);
        if (s == NULL) return "null";
        std::string raw(s);
        bool looksJson = !raw.empty() && (
            raw.front() == '{' || raw.front() == '[' || raw.front() == '"' ||
            raw == "null" || raw == "true" || raw == "false" ||
            (raw.front() >= '0' && raw.front() <= '9') || raw.front() == '-'
        );
        return looksJson ? raw : wv_jsonEscape(raw);
    }
    return "null";
}

void wv_windowFinalizer(zeraVM* vm, void* data) {
    (void)vm;
    WvWindowContext* ctx = (WvWindowContext*)data;
    if (ctx != NULL && !ctx->destroyed) {
        wv_destroyWindowContext(ctx);
    }
    delete ctx;
}
