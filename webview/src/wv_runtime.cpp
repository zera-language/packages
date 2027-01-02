#include "wv_runtime.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace zwv {

static RuntimeState g_state;

RuntimeState& rt() {
    return g_state;
}

// ---------- UTF-8 / UTF-16 ----------

#ifdef _WIN32
std::wstring wvUtf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return std::wstring();
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], len);
    return out;
}

std::string wvWideToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return std::string();
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &out[0], len, nullptr, nullptr);
    return out;
}
#endif

// ---------- Pin & Safe Call Helpers ----------

int wvPin(zeraVM* vm, zeraValue val) {
    if (!vm || zera_isNull(val)) return -1;
    return zera_pinValue(vm, val);
}

void wvReplacePin(zeraVM* vm, int& slot, zeraValue val) {
    wvUnpin(vm, slot);
    if (!zera_isNull(val)) {
        slot = wvPin(vm, val);
    }
}

void wvUnpin(zeraVM* vm, int& slot) {
    if (vm && slot >= 0) {
        zera_unpinValue(vm, slot);
    }
    slot = -1;
}

zeraValue wvGetPin(zeraVM* vm, int slot) {
    if (!vm || slot < 0) return ZERA_NULL_VAL;
    return zera_getPinnedValue(vm, slot);
}

bool wvCall(zeraVM* vm, zeraValue callee, int argc, zeraValue* args, zeraValue* out) {
    if (!vm || !zera_isCallable(callee)) {
        if (out) *out = ZERA_NULL_VAL;
        return false;
    }
    // zera_callFromC always dereferences `out`; never pass NULL.
    zeraValue dummy = ZERA_NULL_VAL;
    zeraValue* target = out ? out : &dummy;
    return zera_callFromC(vm, callee, argc, args, target);
}

bool wvCallPin(zeraVM* vm, int pinId, int argc, zeraValue* args, zeraValue* out) {
    if (pinId < 0) {
        if (out) *out = ZERA_NULL_VAL;
        return true;
    }
    zeraValue fn = wvGetPin(vm, pinId);
    if (!zera_isCallable(fn)) {
        if (out) *out = ZERA_NULL_VAL;
        return true;
    }
    return wvCall(vm, fn, argc, args, out);
}

void wvResolveAndUnpin(zeraVM* vm, int& pinSlot, zeraValue val) {
    if (!vm || pinSlot < 0) {
        pinSlot = -1;
        return;
    }
    zeraValue fut = wvGetPin(vm, pinSlot);
    wvUnpin(vm, pinSlot);
    if (zera_isTask(fut)) {
        zera_resolveFuture(vm, fut, val);
    }
}

void wvRejectMsgAndUnpin(zeraVM* vm, int& pinSlot, const std::string& msg) {
    if (!vm || pinSlot < 0) {
        pinSlot = -1;
        return;
    }
    zeraValue fut = wvGetPin(vm, pinSlot);
    wvUnpin(vm, pinSlot);
    if (zera_isTask(fut)) {
        zera_rejectFutureError(vm, fut, ZERA_ERR_RUNTIME, "%s", msg.c_str());
    }
}

// ---------- Argument & Map Readers ----------

bool wvExpectIntArg(zeraVM* vm, zeraValue v, const char* name, int64_t* out) {
    if (!zera_tryAsInt(v, out)) {
        zera_throwError(vm, ZERA_ERR_TYPE, "%s expects an integer.", name);
        return false;
    }
    return true;
}

bool wvExpectNumArg(zeraVM* vm, zeraValue v, const char* name, double* out) {
    if (!zera_isNumber(v)) {
        zera_throwError(vm, ZERA_ERR_TYPE, "%s expects a number.", name);
        return false;
    }
    *out = zera_asNumber(v);
    return true;
}

bool wvExpectStrArg(zeraVM* vm, zeraValue v, const char* name, std::string& out) {
    if (!zera_isString(v)) {
        zera_throwError(vm, ZERA_ERR_TYPE, "%s expects a string.", name);
        return false;
    }
    const char* s = zera_asCString(v);
    int len = zera_stringLength(v);
    out.assign(s ? s : "", len > 0 ? static_cast<size_t>(len) : 0);
    return true;
}

bool wvMapBool(zeraValue map, const char* key, bool fallback) {
    if (!zera_isMap(map)) return fallback;
    zeraValue v = ZERA_NULL_VAL;
    if (zera_mapGetStr(map, key, &v) && zera_isBool(v)) {
        return zera_asBool(v);
    }
    return fallback;
}

int wvMapInt(zeraValue map, const char* key, int fallback) {
    if (!zera_isMap(map)) return fallback;
    zeraValue v = ZERA_NULL_VAL;
    int64_t i = 0;
    if (zera_mapGetStr(map, key, &v)) {
        if (zera_tryAsInt(v, &i)) return static_cast<int>(i);
        if (zera_isNumber(v)) return static_cast<int>(zera_asNumber(v));
    }
    return fallback;
}

double wvMapDouble(zeraValue map, const char* key, double fallback) {
    if (!zera_isMap(map)) return fallback;
    zeraValue v = ZERA_NULL_VAL;
    if (zera_mapGetStr(map, key, &v) && zera_isNumber(v)) {
        return zera_asNumber(v);
    }
    return fallback;
}

std::string wvMapStr(zeraValue map, const char* key, const std::string& fallback) {
    if (!zera_isMap(map)) return fallback;
    zeraValue v = ZERA_NULL_VAL;
    if (zera_mapGetStr(map, key, &v) && zera_isString(v)) {
        const char* s = zera_asCString(v);
        int len = zera_stringLength(v);
        return std::string(s ? s : "", len > 0 ? static_cast<size_t>(len) : 0);
    }
    return fallback;
}

// ---------- Strict RFC 8259 JSON <-> ZeraValue ----------

namespace {

class JsonParser {
public:
    JsonParser(zeraVM* vm, const std::string& src)
        : vm_(vm), src_(src), pos_(0) {}

    bool parseRoot(zeraValue* out) {
        skipWs();
        if (!parseValue(out)) return false;
        skipWs();
        return pos_ == src_.size();
    }

private:
    zeraVM*            vm_;
    const std::string& src_;
    size_t             pos_;

    void skipWs() {
        while (pos_ < src_.size()) {
            char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                pos_++;
            } else {
                break;
            }
        }
    }

    bool parseValue(zeraValue* out) {
        skipWs();
        if (pos_ >= src_.size()) return false;
        char c = src_[pos_];
        if (c == 'n') return parseLiteral("null", ZERA_NULL_VAL, out);
        if (c == 't') return parseLiteral("true", ZERA_BOOL_VAL(true), out);
        if (c == 'f') return parseLiteral("false", ZERA_BOOL_VAL(false), out);
        if (c == '"') {
            std::string s;
            if (!parseRawString(s)) return false;
            *out = zera_valString(vm_, s.data(), static_cast<int>(s.size()));
            return true;
        }
        if (c == '[') return parseArray(out);
        if (c == '{') return parseObject(out);
        if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out);
        return false;
    }

    bool parseLiteral(const char* lit, zeraValue val, zeraValue* out) {
        size_t len = std::strlen(lit);
        if (src_.compare(pos_, len, lit) != 0) return false;
        pos_ += len;
        *out = val;
        return true;
    }

    static void appendUtf8(std::string& dst, uint32_t cp) {
        if (cp <= 0x7F) {
            dst.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            dst.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            dst.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            dst.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            dst.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            dst.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0x10FFFF) {
            dst.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            dst.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            dst.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            dst.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseHex4(uint32_t& out) {
        if (pos_ + 4 > src_.size()) return false;
        uint32_t val = 0;
        for (int i = 0; i < 4; i++) {
            char c = src_[pos_++];
            val <<= 4;
            if (c >= '0' && c <= '9') val |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') val |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= static_cast<uint32_t>(c - 'A' + 10);
            else return false;
        }
        out = val;
        return true;
    }

    bool parseRawString(std::string& out) {
        if (pos_ >= src_.size() || src_[pos_] != '"') return false;
        pos_++;
        out.clear();
        while (pos_ < src_.size()) {
            char c = src_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= src_.size()) return false;
                char esc = src_[pos_++];
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!parseHex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF) {
                            if (pos_ + 2 <= src_.size() && src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
                                pos_ += 2;
                                uint32_t lo = 0;
                                if (!parseHex4(lo)) return false;
                                if (lo >= 0xDC00 && lo <= 0xDFFF) {
                                    cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                                }
                            }
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default:
                        return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parseNumber(zeraValue* out) {
        size_t start = pos_;
        bool isFloat = false;
        if (src_[pos_] == '-') pos_++;
        if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) return false;
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) pos_++;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            isFloat = true;
            pos_++;
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) return false;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) pos_++;
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            isFloat = true;
            pos_++;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) pos_++;
            if (pos_ >= src_.size() || !std::isdigit(static_cast<unsigned char>(src_[pos_]))) return false;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) pos_++;
        }

        std::string numStr = src_.substr(start, pos_ - start);
        if (!isFloat) {
            char* endp = nullptr;
            errno = 0;
            long long iv = std::strtoll(numStr.c_str(), &endp, 10);
            if (errno == 0 && endp && *endp == '\0') {
                *out = zera_valInt(vm_, static_cast<int64_t>(iv));
                return true;
            }
        }
        char* endp = nullptr;
        double dv = std::strtod(numStr.c_str(), &endp);
        *out = zera_valFloat(dv);
        return true;
    }

    bool parseArray(zeraValue* out) {
        pos_++; // '['
        zeraValue arr = zera_valArray(vm_);
        zera_push(vm_, arr); // GC root

        skipWs();
        if (pos_ < src_.size() && src_[pos_] == ']') {
            pos_++;
            *out = arr;
            zera_pop(vm_);
            return true;
        }

        for (;;) {
            zeraValue elem = ZERA_NULL_VAL;
            if (!parseValue(&elem)) {
                zera_pop(vm_);
                return false;
            }
            zera_push(vm_, elem);
            zera_arrayAppend(vm_, arr, elem);
            zera_pop(vm_);

            skipWs();
            if (pos_ >= src_.size()) {
                zera_pop(vm_);
                return false;
            }
            if (src_[pos_] == ']') {
                pos_++;
                *out = arr;
                zera_pop(vm_);
                return true;
            }
            if (src_[pos_] != ',') {
                zera_pop(vm_);
                return false;
            }
            pos_++;
        }
    }

    bool parseObject(zeraValue* out) {
        pos_++; // '{'
        zeraValue map = zera_valMap(vm_);
        zera_push(vm_, map); // GC root

        skipWs();
        if (pos_ < src_.size() && src_[pos_] == '}') {
            pos_++;
            *out = map;
            zera_pop(vm_);
            return true;
        }

        for (;;) {
            skipWs();
            std::string key;
            if (!parseRawString(key)) {
                zera_pop(vm_);
                return false;
            }
            skipWs();
            if (pos_ >= src_.size() || src_[pos_] != ':') {
                zera_pop(vm_);
                return false;
            }
            pos_++;
            zeraValue val = ZERA_NULL_VAL;
            if (!parseValue(&val)) {
                zera_pop(vm_);
                return false;
            }
            zera_push(vm_, val);
            zeraValue keyVal = zera_valString(vm_, key.data(), static_cast<int>(key.size()));
            zera_push(vm_, keyVal);
            zera_mapSetVal(vm_, map, keyVal, val);
            zera_pop(vm_);
            zera_pop(vm_);

            skipWs();
            if (pos_ >= src_.size()) {
                zera_pop(vm_);
                return false;
            }
            if (src_[pos_] == '}') {
                pos_++;
                *out = map;
                zera_pop(vm_);
                return true;
            }
            if (src_[pos_] != ',') {
                zera_pop(vm_);
                return false;
            }
            pos_++;
        }
    }
};

} // namespace

std::string wvJsonQuote(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
    return out;
}

bool wvJsonParseToZera(zeraVM* vm, const std::string& json, zeraValue* out) {
    if (!vm || !out) return false;
    JsonParser parser(vm, json);
    return parser.parseRoot(out);
}

std::string wvZeraToJson(zeraVM* vm, zeraValue val) {
    if (zera_isNull(val)) return "null";
    if (zera_isBool(val)) return zera_asBool(val) ? "true" : "false";
    if (zera_isInt(val)) {
        int64_t i = 0;
        if (zera_tryAsInt(val, &i)) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(i));
            return buf;
        }
    }
    if (zera_isNumber(val)) {
        double d = zera_asNumber(val);
        if (!std::isfinite(d)) return "null";
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.15g", d);
        return buf;
    }
    if (zera_isString(val)) {
        const char* s = zera_asCString(val);
        int len = zera_stringLength(val);
        return wvJsonQuote(std::string(s ? s : "", len > 0 ? static_cast<size_t>(len) : 0));
    }
    if (zera_isArray(val)) {
        std::string out = "[";
        int n = zera_arrayLength(val);
        for (int i = 0; i < n; i++) {
            if (i > 0) out.push_back(',');
            out += wvZeraToJson(vm, zera_arrayGet(val, i));
        }
        out.push_back(']');
        return out;
    }
    // Delegate Map or other objects to Zera's stdlib `json.encode` when registered.
    if (vm && rt().jsonEncodePin >= 0) {
        zeraValue encoded = ZERA_NULL_VAL;
        zeraValue arg = val;
        if (wvCallPin(vm, rt().jsonEncodePin, 1, &arg, &encoded) && zera_isString(encoded)) {
            const char* s = zera_asCString(encoded);
            int len = zera_stringLength(encoded);
            return std::string(s ? s : "", len > 0 ? static_cast<size_t>(len) : 0);
        }
    }
    return "null";
}

// ---------- Event Loop Hook & Message Pump ----------

static void wvLoopTickFn(zeraVM* vm, void* /*userData*/, int maxWaitMs, bool* outDidWork) {
    (void)vm;
    wvPumpTick(maxWaitMs, outDidWork);
}

static bool wvLoopHasPendingFn(void* /*userData*/) {
    return wvHasPendingWork();
}

static void wvLoopCleanupFn(void* /*userData*/) {
    wvCleanupAll();
}

void wvEnsureRuntime(zeraVM* vm) {
    auto& state = rt();
    state.vm = vm;
    state.quitRequested = false;
    if (vm && state.loopHookId < 0) {
        state.loopHookId = zera_loopAddHook(vm, wvLoopTickFn, wvLoopHasPendingFn, wvLoopCleanupFn, nullptr);
    }
}

void wvPumpTick(int maxWaitMs, bool* outDidWork) {
    bool didWork = false;
    auto& state = rt();

#ifdef _WIN32
    MSG msg;
    if (maxWaitMs > 0 && !PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE) && state.mainQueue.empty()) {
        DWORD slice = static_cast<DWORD>(std::min(maxWaitMs, 16));
        DWORD wr = MsgWaitForMultipleObjectsEx(0, nullptr, slice, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (wr == WAIT_OBJECT_0) didWork = true;
    }

    int pumped = 0;
    while (pumped < 256 && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        didWork = true;
        pumped++;
        if (msg.message == WM_QUIT) {
            state.quitRequested = true;
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    // Non-blocking check of watched dev folders (live reload).
    ULONGLONG nowTick = GetTickCount64();
    for (auto& kv : state.windows) {
        WinEntry* win = kv.second.get();
        if (!win || win->closed || win->watchHandle == INVALID_HANDLE_VALUE) continue;
        if (WaitForSingleObject(win->watchHandle, 0) == WAIT_OBJECT_0) {
            FindNextChangeNotification(win->watchHandle);
            if (win->watchLastMs == 0 || nowTick - win->watchLastMs >= 80) {
                win->watchLastMs = nowTick;
                didWork = true;
                if (state.vm && win->watchCallbackPin >= 0) {
                    zeraValue dirVal = zera_valString(state.vm, win->watchFolderPath.data(),
                                                      static_cast<int>(win->watchFolderPath.size()));
                    zera_push(state.vm, dirVal);
                    wvCallPin(state.vm, win->watchCallbackPin, 1, &dirVal);
                    zera_pop(state.vm);
                } else if (win->wv) {
                    webview_eval(win->wv, "location.reload();");
                }
            }
        }
    }
#elif defined(__linux__) || defined(__APPLE__)
    (void)maxWaitMs;
    if (wvPlatformTick()) didWork = true;
#else
    (void)maxWaitMs;
#endif

    // Flush queued VM-thread tasks.
    if (!state.mainQueue.empty()) {
        didWork = true;
        std::vector<std::function<void()>> batch;
        batch.swap(state.mainQueue);
        for (auto& fn : batch) {
            if (fn) fn();
        }
    }

    // Finalize any windows marked for deferred destroy after exiting nested callbacks.
    std::vector<int64_t> toFinalize;
    for (auto& kv : state.windows) {
        if (kv.second && kv.second->deferredDestroy && !kv.second->closed) {
            toFinalize.push_back(kv.first);
        }
    }
    for (int64_t id : toFinalize) {
        didWork = true;
        if (WinEntry* e = wvFindWindow(id)) {
            wvFinalizeWindowCleanup(e);
        }
    }

    // Resolve `webview.runAsync()` futures when no windows/trays keep the app running.
    if (state.windows.empty() && !wvHasActiveTrays() && !state.appRunFuturePins.empty() && state.vm) {
        didWork = true;
        auto pins = std::move(state.appRunFuturePins);
        state.appRunFuturePins.clear();
        for (int p : pins) {
            wvResolveAndUnpin(state.vm, p, ZERA_NULL_VAL);
        }
    }

    if (outDidWork) *outDidWork = didWork;
}

bool wvHasPendingWork() {
    auto& state = rt();
    if (!state.mainQueue.empty()) return true;
    for (const auto& kv : state.windows) {
        if (kv.second && !kv.second->closed) return true;
    }
    if (wvHasActiveTrays()) return true;
    return false;
}

WinEntry* wvFindWindow(int64_t id) {
    auto it = rt().windows.find(id);
    return it == rt().windows.end() ? nullptr : it->second.get();
}

void wvCloseAllWindows() {
    std::vector<int64_t> ids;
    for (const auto& kv : rt().windows) {
        if (kv.second && !kv.second->closed) ids.push_back(kv.first);
    }
    for (int64_t id : ids) {
        if (WinEntry* e = wvFindWindow(id)) {
            wvFinalizeWindowCleanup(e);
        }
    }
}

void wvCleanupAll() {
    auto& state = rt();
    wvCloseAllWindows();
    state.windows.clear();
    wvCleanupAllTrays();
    wvCleanupAllMenus();
    wvCleanupMutexes();

    if (state.vm) {
        wvUnpin(state.vm, state.jsonEncodePin);
        for (int& p : state.appRunFuturePins) {
            wvResolveAndUnpin(state.vm, p, ZERA_NULL_VAL);
        }
    }
    state.appRunFuturePins.clear();
    state.mainQueue.clear();
    state.loopHookId = -1;
}

} // namespace zwv
