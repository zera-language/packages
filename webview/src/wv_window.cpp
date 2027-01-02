#include "wv_runtime.h"
#include "wv_security.h"
#include "wv_win32_frameless.h"

#ifdef _WIN32
#include <commctrl.h>
#include <dwmapi.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <windowsx.h>
#include "vendor/WebView2.h"
#elif defined(__linux__)
#include <gtk/gtk.h>
#include <webkit2/webkit2.h>
#include <limits.h>
#include <unistd.h>
#elif defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <limits.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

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

static bool isNavigationAllowed(WinEntry* e, const std::string& url) {
    if (!e) return false;
    if (e->internalHtmlPending &&
        (url == "about:blank" || sec::startsWithInsensitive(url, "data:text/html"))) {
        e->internalHtmlPending = false;
        return true;
    }
    return sec::isNavigationAllowedUrl(e->blockExternal,
                                       e->allowFileNavigation,
                                       e->allowDataNavigation,
                                       e->allowedUrls,
                                       collectMappedHosts(e),
                                       url);
}

static std::string getCurrentDocumentUrl(WinEntry* e);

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

            if (sec::startsWithInsensitive(hName, "content-type") && hName.size() == 12) {
                hasCustomContentType = true;
            } else if (sec::startsWithInsensitive(hName, "access-control-allow-origin") && hName.size() == 27) {
                hasCustomCors = true;
            }
            extraHeaders += hName + ": " + hVal + "\r\n";
        }
    }

    std::string hdrs;
    if (!hasCustomContentType) {
        hdrs = "Content-Type: " + ctype + "\r\n";
    }
    // Only allow cross-origin reads implicitly when the active document is an inline local page (`setHtml`).
    if (!hasCustomCors && win) {
        std::string cur = getCurrentDocumentUrl(win);
        if ((cur.empty() || cur == "about:blank" || sec::startsWithInsensitive(cur, "data:text/html")) &&
            (!win->trustedOriginsEnabled || isOriginAllowed(win, cur))) {
            hdrs += "Access-Control-Allow-Origin: *\r\n";
        }
    }
    hdrs += extraHeaders;
    return hdrs;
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

static void executeScriptWithFuture(WinEntry* e, const std::string& js, int futurePin);

static void markWindowReadyAndDrain(WinEntry* e) {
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
            executeScriptWithFuture(e, pe.script, pe.futurePin);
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

static void enqueueOrRunEval(WinEntry* e, std::string js, int futurePin) {
    if (!e || e->closed) {
        wvRejectMsgAndUnpin(rt().vm, futurePin, "Window closed.");
        return;
    }
#ifdef _WIN32
    bool canRunNow = (e->ready && e->coreWebView != nullptr);
#else
    bool canRunNow = e->ready;
#endif
    if (canRunNow) {
        executeScriptWithFuture(e, js, futurePin);
    } else {
        e->queuedEvals.push_back(PendingEval{ 0, std::move(js), futurePin });
    }
}

#ifdef _WIN32

// Lightweight COM adapter matching Win32/WebView2 2-arg Invoke signatures.
template <typename Interface, typename Arg1, typename Arg2, typename Fn>
class W2Callback final : public Interface {
public:
    W2Callback(const IID& iid, Fn fn)
        : iid_(iid), fn_(std::move(fn)), ref_(1) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, iid_)) {
            *ppv = static_cast<Interface*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --ref_;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE Invoke(Arg1 a, Arg2 b) override {
        return fn_(a, b);
    }

private:
    IID                iid_;
    Fn                 fn_;
    std::atomic<ULONG> ref_;
};

template <typename Interface, typename Arg1, typename Arg2, typename Fn>
static Interface* makeW2Callback(const IID& iid, Fn fn) {
    return new W2Callback<Interface, Arg1, Arg2, Fn>(iid, std::move(fn));
}

template <typename Interface, typename Arg1, typename Fn>
class W1Callback final : public Interface {
public:
    W1Callback(const IID& iid, Fn fn)
        : iid_(iid), fn_(std::move(fn)), ref_(1) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, iid_)) {
            *ppv = static_cast<Interface*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --ref_;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE Invoke(Arg1 a) override {
        return fn_(a);
    }

private:
    IID                iid_;
    Fn                 fn_;
    std::atomic<ULONG> ref_;
};

template <typename Interface, typename Arg1, typename Fn>
static Interface* makeW1Callback(const IID& iid, Fn fn) {
    return new W1Callback<Interface, Arg1, Fn>(iid, std::move(fn));
}

static std::string permissionKindToStr(COREWEBVIEW2_PERMISSION_KIND k) {
    switch (k) {
        case COREWEBVIEW2_PERMISSION_KIND_MICROPHONE:                   return "microphone";
        case COREWEBVIEW2_PERMISSION_KIND_CAMERA:                       return "camera";
        case COREWEBVIEW2_PERMISSION_KIND_GEOLOCATION:                  return "geolocation";
        case COREWEBVIEW2_PERMISSION_KIND_NOTIFICATIONS:                return "notifications";
        case COREWEBVIEW2_PERMISSION_KIND_OTHER_SENSORS:                return "sensors";
        case COREWEBVIEW2_PERMISSION_KIND_CLIPBOARD_READ:               return "clipboard";
        case COREWEBVIEW2_PERMISSION_KIND_MULTIPLE_AUTOMATIC_DOWNLOADS: return "downloads";
        case COREWEBVIEW2_PERMISSION_KIND_FILE_READ_WRITE:              return "files";
        case COREWEBVIEW2_PERMISSION_KIND_AUTOPLAY:                     return "autoplay";
        case COREWEBVIEW2_PERMISSION_KIND_LOCAL_FONTS:                  return "fonts";
        case COREWEBVIEW2_PERMISSION_KIND_MIDI_SYSTEM_EXCLUSIVE_MESSAGES: return "midi";
        case COREWEBVIEW2_PERMISSION_KIND_WINDOW_MANAGEMENT:            return "windowManagement";
        case COREWEBVIEW2_PERMISSION_KIND_PERSISTENT_STORAGE:           return "persistentStorage";
        default:                                                        return "unknown";
    }
}

// ---------- Win32 Style / State Helpers ----------

static constexpr UINT_PTR kSubclassId = 0x5A575601u;

static void applyDarkMode(HWND hwnd, bool enabled) {
    if (!hwnd) return;
    BOOL val = enabled ? TRUE : FALSE;
    // DWMWA_USE_IMMERSIVE_DARK_MODE (20 on Windows 10 2004+/11, 19 on 1903/1909).
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &val, sizeof(val)))) {
        DwmSetWindowAttribute(hwnd, 19, &val, sizeof(val));
    }
}

static void syncWindowFrameStyle(HWND hwnd, bool frameless, bool resizable) {
    if (!hwnd) return;
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    LONG_PTR next = win32::computeWindowStyle(style, frameless, resizable);
    SetWindowLongPtrW(hwnd, GWL_STYLE, next);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

static void applyAlwaysOnTop(HWND hwnd, bool onTop) {
    if (!hwnd) return;
    SetWindowPos(hwnd, onTop ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void applyFullscreen(WinEntry* e, bool enable) {
    if (!e || !e->hwnd || e->fullscreen == enable) return;
    if (enable) {
        e->savedStyle = static_cast<DWORD>(GetWindowLongPtrW(e->hwnd, GWL_STYLE));
        e->savedExStyle = static_cast<DWORD>(GetWindowLongPtrW(e->hwnd, GWL_EXSTYLE));
        GetWindowRect(e->hwnd, &e->savedRect);

        HMONITOR mon = MonitorFromWindow(e->hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(mon, &mi);

        SetWindowLongPtrW(e->hwnd, GWL_STYLE,
                          (e->savedStyle & ~(WS_CAPTION | WS_THICKFRAME)) | WS_POPUP);
        SetWindowPos(e->hwnd, HWND_TOP,
                     mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        e->fullscreen = true;
    } else {
        SetWindowLongPtrW(e->hwnd, GWL_STYLE, e->savedStyle);
        SetWindowLongPtrW(e->hwnd, GWL_EXSTYLE, e->savedExStyle);
        SetWindowPos(e->hwnd, nullptr,
                     e->savedRect.left, e->savedRect.top,
                     e->savedRect.right - e->savedRect.left,
                     e->savedRect.bottom - e->savedRect.top,
                     SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        e->fullscreen = false;
    }
}

static void centerOnScreen(HWND hwnd) {
    if (!hwnd) return;
    RECT wr{};
    GetWindowRect(hwnd, &wr);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    int wx = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
    int wy = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - h) / 2;
    SetWindowPos(hwnd, nullptr, wx, wy, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static LRESULT CALLBACK wvSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                       UINT_PTR /*uIdSubclass*/, DWORD_PTR dwRefData) {
    int64_t winId = static_cast<int64_t>(dwRefData);
    WinEntry* e = wvFindWindow(winId);
    if (!e || e->closed) {
        return DefSubclassProc(hwnd, msg, wParam, lParam);
    }

    zeraVM* vm = rt().vm;
    switch (msg) {
        case WM_NCCALCSIZE: {
            if (e->frameless && !e->fullscreen && wParam == TRUE) {
                auto* ncp = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam);
                if (IsZoomed(hwnd)) {
                    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                    MONITORINFO mi{};
                    mi.cbSize = sizeof(mi);
                    if (GetMonitorInfoW(mon, &mi)) {
                        ncp->rgrc[0] = mi.rcWork;
                    }
                }
                return 0;
            }
            break;
        }
        case WM_NCHITTEST: {
            if (e->frameless && e->resizable && !e->fullscreen && !IsZoomed(hwnd)) {
                RECT wr{};
                if (GetWindowRect(hwnd, &wr)) {
                    int border = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                    if (border < 6) border = 6;
                    LONG x = GET_X_LPARAM(lParam);
                    LONG y = GET_Y_LPARAM(lParam);
                    LRESULT hit = win32::framelessEdgeHitTest(x, y, wr, border);
                    if (hit != HTCLIENT) return hit;
                }
            }
            break;
        }
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            if (e->frameless && !e->fullscreen) {
                HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi{};
                mi.cbSize = sizeof(mi);
                if (GetMonitorInfoW(mon, &mi)) {
                    win32::computeWorkAreaMaxBounds(mi.rcMonitor, mi.rcWork,
                                                    mmi->ptMaxPosition, mmi->ptMaxSize);
                }
            } else {
                DefSubclassProc(hwnd, msg, wParam, lParam);
            }
            if (e->minWidth > 0) mmi->ptMinTrackSize.x = e->minWidth;
            if (e->minHeight > 0) mmi->ptMinTrackSize.y = e->minHeight;
            if (e->maxWidth > 0) mmi->ptMaxTrackSize.x = e->maxWidth;
            if (e->maxHeight > 0) mmi->ptMaxTrackSize.y = e->maxHeight;
            return 0;
        }
        case WM_MOVE: {
            if (vm && e->onMovePin >= 0) {
                RECT rc{};
                GetWindowRect(hwnd, &rc);
                zeraValue args[2] = { zera_valInt(vm, rc.left), zera_valInt(vm, rc.top) };
                wvCallPin(vm, e->onMovePin, 2, args);
            }
            break;
        }
        case WM_SIZE: {
            int w = LOWORD(lParam);
            int h = HIWORD(lParam);
            e->width = w;
            e->height = h;
            if (vm) {
                if (wParam == SIZE_MAXIMIZED && e->onMaximizePin >= 0) {
                    wvCallPin(vm, e->onMaximizePin, 0, nullptr);
                } else if (wParam == SIZE_MINIMIZED && e->onMinimizePin >= 0) {
                    wvCallPin(vm, e->onMinimizePin, 0, nullptr);
                } else if (wParam == SIZE_RESTORED && e->onRestorePin >= 0) {
                    wvCallPin(vm, e->onRestorePin, 0, nullptr);
                }
                if (e->onResizePin >= 0 && wParam != SIZE_MINIMIZED) {
                    zeraValue args[2] = { zera_valInt(vm, w), zera_valInt(vm, h) };
                    wvCallPin(vm, e->onResizePin, 2, args);
                }
            }
            break;
        }
        case WM_SETFOCUS:
            if (vm && e->onFocusPin >= 0) wvCallPin(vm, e->onFocusPin, 0, nullptr);
            break;
        case WM_KILLFOCUS:
            if (vm && e->onBlurPin >= 0) wvCallPin(vm, e->onBlurPin, 0, nullptr);
            break;
        case WM_DROPFILES: {
            HDROP hDrop = reinterpret_cast<HDROP>(wParam);
            if (hDrop) {
                UINT count = DragQueryFileW(hDrop, 0xFFFFFFFFu, nullptr, 0);
                if (vm && e->onFileDropPin >= 0 && count > 0) {
                    zeraValue arr = zera_valArray(vm);
                    zera_push(vm, arr);
                    for (UINT i = 0; i < count; i++) {
                        UINT needed = DragQueryFileW(hDrop, i, nullptr, 0);
                        std::wstring buf(static_cast<size_t>(needed + 1), L'\0');
                        if (DragQueryFileW(hDrop, i, &buf[0], needed + 1) > 0) {
                            buf.resize(needed);
                            std::string utf8 = wvWideToUtf8(buf);
                            zeraValue sv = zera_valString(vm, utf8.data(), static_cast<int>(utf8.size()));
                            zera_push(vm, sv);
                            zera_arrayAppend(vm, arr, sv);
                            zera_pop(vm);
                        }
                    }
                    wvCallPin(vm, e->onFileDropPin, 1, &arr);
                    zera_pop(vm);
                }
                DragFinish(hDrop);
            }
            return 0;
        }
        case WM_CLOSE: {
            if (vm && e->onClosePin >= 0) {
                zeraValue res = ZERA_NULL_VAL;
                wvCallPin(vm, e->onClosePin, 0, nullptr, &res);
                if (zera_isBool(res) && !zera_asBool(res)) {
                    return 0; // Cancelled by Zera handler.
                }
            }
            e->deferredDestroy = true;
            return 0;
        }
        case WM_NCDESTROY: {
            RemoveWindowSubclass(hwnd, wvSubclassProc, kSubclassId);
            e->subclassInstalled = false;
            e->hwnd = nullptr;
            break;
        }
        default:
            break;
    }

    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

// ---------- WebView2 COM Setup & Eval ----------

static void applyControllerSettings(WinEntry* e) {
    if (!e || !e->coreWebView) return;

    ICoreWebView2Settings* settings = nullptr;
    if (SUCCEEDED(e->coreWebView->get_Settings(&settings)) && settings) {
        settings->put_AreDefaultContextMenusEnabled(e->contextMenuEnabled ? TRUE : FALSE);
        settings->put_AreDevToolsEnabled(e->devToolsEnabled ? TRUE : FALSE);
        settings->put_IsStatusBarEnabled(e->statusBarEnabled ? TRUE : FALSE);
        if (!e->userAgent.empty()) {
            ICoreWebView2Settings2* s2 = nullptr;
            if (SUCCEEDED(settings->QueryInterface(IID_ICoreWebView2Settings2,
                                                   reinterpret_cast<void**>(&s2))) && s2) {
                std::wstring ua = wvUtf8ToWide(e->userAgent);
                s2->put_UserAgent(ua.c_str());
                s2->Release();
            }
        }
        ICoreWebView2Settings3* s3 = nullptr;
        if (SUCCEEDED(settings->QueryInterface(IID_ICoreWebView2Settings3,
                                               reinterpret_cast<void**>(&s3))) && s3) {
            s3->put_AreBrowserAcceleratorKeysEnabled(e->acceleratorKeysEnabled ? TRUE : FALSE);
            s3->Release();
        }
        settings->Release();
    }

    ICoreWebView2_8* core8 = nullptr;
    if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_8,
                                                 reinterpret_cast<void**>(&core8))) && core8) {
        core8->put_IsMuted(e->muted ? TRUE : FALSE);
        core8->Release();
    }

    if (e->controller) {
        e->controller->put_ZoomFactor(e->zoomFactor);
        if (e->hasBgColor) {
            ICoreWebView2Controller2* c2 = nullptr;
            if (SUCCEEDED(e->controller->QueryInterface(IID_ICoreWebView2Controller2,
                                                        reinterpret_cast<void**>(&c2))) && c2) {
                COREWEBVIEW2_COLOR col{ e->bgA, e->bgR, e->bgG, e->bgB };
                c2->put_DefaultBackgroundColor(col);
                c2->Release();
            }
        }
    }
}

static void executeScriptWithFuture(WinEntry* e, const std::string& js, int futurePin) {
    if (!e || e->closed || !e->coreWebView) {
        wvRejectMsgAndUnpin(rt().vm, futurePin, "Window is not ready or closed.");
        return;
    }

    std::wstring wjs = wvUtf8ToWide(js);
    auto* handler = makeW2Callback<
        ICoreWebView2ExecuteScriptCompletedHandler, HRESULT, LPCWSTR>(
        IID_ICoreWebView2ExecuteScriptCompletedHandler,
        [futurePin](HRESULT err, LPCWSTR resultJson) mutable -> HRESULT {
            zeraVM* vm = rt().vm;
            if (!vm) return S_OK;
            int pin = futurePin;
            if (FAILED(err)) {
                wvRejectMsgAndUnpin(vm, pin, "JavaScript evaluation failed.");
                return S_OK;
            }
            std::string jsonStr = resultJson ? wvWideToUtf8(resultJson) : "null";
            zeraValue val = ZERA_NULL_VAL;
            if (!wvJsonParseToZera(vm, jsonStr, &val)) {
                val = zera_valString(vm, jsonStr.data(), static_cast<int>(jsonStr.size()));
            }
            zera_push(vm, val);
            wvResolveAndUnpin(vm, pin, val);
            zera_pop(vm);
            return S_OK;
        });

    HRESULT hr = e->coreWebView->ExecuteScript(wjs.c_str(), handler);
    handler->Release();
    if (FAILED(hr)) {
        wvRejectMsgAndUnpin(rt().vm, futurePin, "ExecuteScript() call failed.");
    }
}

static void attachWebView2Events(WinEntry* e) {
    if (!e || e->closed || !e->wv || e->comEventsAttached) return;

    auto* ctrl = static_cast<ICoreWebView2Controller*>(
        webview_get_native_handle(e->wv, WEBVIEW_NATIVE_HANDLE_KIND_BROWSER_CONTROLLER));
    if (!ctrl) return;

    ICoreWebView2* core = nullptr;
    if (FAILED(ctrl->get_CoreWebView2(&core)) || !core) return;

    ctrl->AddRef();
    e->controller = ctrl;
    e->coreWebView = core;
    e->comEventsAttached = true;

    int64_t winId = e->id;

    // NavigationStarting (cancelable when Zera `onNavigate` returns False)
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2NavigationStartingEventHandler,
            ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs*>(
            IID_ICoreWebView2NavigationStartingEventHandler,
            [winId](ICoreWebView2* /*sender*/, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                zeraVM* vm = rt().vm;
                if (!win || win->closed) return S_OK;

                LPWSTR uri = nullptr;
                std::string url;
                if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                    url = wvWideToUtf8(uri);
                    CoTaskMemFree(uri);
                }

                if (!isNavigationAllowed(win, url)) {
                    args->put_Cancel(TRUE);
                    return S_OK;
                }

                if (!vm || win->onNavigatePin < 0) return S_OK;
                zeraValue arg = zera_valString(vm, url.data(), static_cast<int>(url.size()));
                zera_push(vm, arg);
                zeraValue res = ZERA_NULL_VAL;
                wvCallPin(vm, win->onNavigatePin, 1, &arg, &res);
                zera_pop(vm);
                if (zera_isBool(res) && !zera_asBool(res)) {
                    args->put_Cancel(TRUE);
                }
                return S_OK;
            });
        core->add_NavigationStarting(h, &tok);
        h->Release();
        e->navStartingToken = tok.value;
    }

    // NavigationCompleted -> onLoad(url, isSuccess)
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2NavigationCompletedEventHandler,
            ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*>(
            IID_ICoreWebView2NavigationCompletedEventHandler,
            [winId](ICoreWebView2* sender, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                zeraVM* vm = rt().vm;
                if (!win || win->closed || !vm || win->onLoadPin < 0) return S_OK;

                BOOL ok = FALSE;
                args->get_IsSuccess(&ok);
                LPWSTR uri = nullptr;
                std::string url;
                if (sender && SUCCEEDED(sender->get_Source(&uri)) && uri) {
                    url = wvWideToUtf8(uri);
                    CoTaskMemFree(uri);
                }
                zeraValue urlVal = zera_valString(vm, url.data(), static_cast<int>(url.size()));
                zera_push(vm, urlVal);
                zeraValue callArgs[2] = { urlVal, zera_valBool(ok != FALSE) };
                wvCallPin(vm, win->onLoadPin, 2, callArgs);
                zera_pop(vm);
                return S_OK;
            });
        core->add_NavigationCompleted(h, &tok);
        h->Release();
        e->navCompletedToken = tok.value;
    }

    // DocumentTitleChanged -> onTitleChange(title)
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2DocumentTitleChangedEventHandler,
            ICoreWebView2*, IUnknown*>(
            IID_ICoreWebView2DocumentTitleChangedEventHandler,
            [winId](ICoreWebView2* sender, IUnknown* /*args*/) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                zeraVM* vm = rt().vm;
                if (!win || win->closed || !vm || win->onTitlePin < 0) return S_OK;

                LPWSTR wtitle = nullptr;
                std::string title;
                if (sender && SUCCEEDED(sender->get_DocumentTitle(&wtitle)) && wtitle) {
                    title = wvWideToUtf8(wtitle);
                    CoTaskMemFree(wtitle);
                }
                zeraValue tVal = zera_valString(vm, title.data(), static_cast<int>(title.size()));
                zera_push(vm, tVal);
                wvCallPin(vm, win->onTitlePin, 1, &tVal);
                zera_pop(vm);
                return S_OK;
            });
        core->add_DocumentTitleChanged(h, &tok);
        h->Release();
        e->titleChangedToken = tok.value;
    }

    // WebResourceRequested -> real request interception for `win.onRequest(pattern, handler)`
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2WebResourceRequestedEventHandler,
            ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs*>(
            IID_ICoreWebView2WebResourceRequestedEventHandler,
            [winId](ICoreWebView2* sender, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                zeraVM* vm = rt().vm;
                if (!win || win->closed || !vm || win->requestRoutes.empty()) return S_OK;

                ICoreWebView2WebResourceRequest* req = nullptr;
                if (FAILED(args->get_Request(&req)) || !req) return S_OK;

                LPWSTR wUri = nullptr, wMethod = nullptr;
                std::string uri, method = "GET";
                if (SUCCEEDED(req->get_Uri(&wUri)) && wUri) {
                    uri = wvWideToUtf8(wUri);
                    CoTaskMemFree(wUri);
                }
                if (SUCCEEDED(req->get_Method(&wMethod)) && wMethod) {
                    method = wvWideToUtf8(wMethod);
                    CoTaskMemFree(wMethod);
                }
                req->Release();

                int matchedPin = -1;
                for (const auto& r : win->requestRoutes) {
                    if (wildcardMatch(r.pattern, uri)) {
                        matchedPin = r.callbackPin;
                        break;
                    }
                }
                if (matchedPin < 0) return S_OK;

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

                if (!zera_isMap(respVal)) return S_OK;
                zera_push(vm, respVal);

                int status = sec::clampHttpStatus(wvMapInt(respVal, "status", 200));
                std::string ctype = wvMapStr(respVal, "contentType", "text/plain; charset=utf-8");
                std::string body = wvMapStr(respVal, "body", "");

                ICoreWebView2_2* core2 = nullptr;
                if (sender && SUCCEEDED(sender->QueryInterface(IID_ICoreWebView2_2,
                                                                reinterpret_cast<void**>(&core2))) && core2) {
                    ICoreWebView2Environment* env = nullptr;
                    if (SUCCEEDED(core2->get_Environment(&env)) && env) {
                        IStream* stream = SHCreateMemStream(
                            reinterpret_cast<const BYTE*>(body.data()),
                            static_cast<UINT>(body.size()));
                        std::string hdrs = buildSafeHttpResponseHeaders(win, respVal, ctype);
                        std::wstring whdrs = wvUtf8ToWide(hdrs);
                        ICoreWebView2WebResourceResponse* webResp = nullptr;
                        if (SUCCEEDED(env->CreateWebResourceResponse(
                                stream, status, L"OK", whdrs.c_str(), &webResp)) && webResp) {
                            args->put_Response(webResp);
                            webResp->Release();
                        }
                        if (stream) stream->Release();
                        env->Release();
                    }
                    core2->Release();
                }

                zera_pop(vm);
                return S_OK;
            });
        core->add_WebResourceRequested(h, &tok);
        h->Release();
        e->webResourceToken = tok.value;

        // Register any filters queued before WebView2 became ready.
        for (const auto& r : e->requestRoutes) {
            std::wstring wp = wvUtf8ToWide(r.pattern.empty() ? "*" : r.pattern);
            core->AddWebResourceRequestedFilter(wp.c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        }
    }

    // NewWindowRequested -> onNewWindow({ url, isUserInitiated })
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2NewWindowRequestedEventHandler,
            ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs*>(
            IID_ICoreWebView2NewWindowRequestedEventHandler,
            [winId](ICoreWebView2* sender, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                zeraVM* vm = rt().vm;
                if (!win || win->closed) return S_OK;
                if (win->onNewWindowPin < 0) {
                    if (win->sandbox) args->put_Handled(TRUE);
                    return S_OK;
                }

                LPWSTR wUri = nullptr;
                std::string url;
                if (SUCCEEDED(args->get_Uri(&wUri)) && wUri) {
                    url = wvWideToUtf8(wUri);
                    CoTaskMemFree(wUri);
                }
                BOOL userInit = FALSE;
                args->get_IsUserInitiated(&userInit);

                zeraValue reqMap = zera_valMap(vm);
                zera_push(vm, reqMap);
                zeraValue uVal = zera_valString(vm, url.data(), static_cast<int>(url.size()));
                zera_push(vm, uVal);
                zera_mapSetStr(vm, reqMap, "url", uVal);
                zera_pop(vm);
                zera_mapSetStr(vm, reqMap, "isUserInitiated", zera_valBool(userInit != FALSE));

                zeraValue res = ZERA_NULL_VAL;
                wvCallPin(vm, win->onNewWindowPin, 1, &reqMap, &res);
                zera_pop(vm);

                if (zera_isBool(res) && !zera_asBool(res)) {
                    args->put_Handled(TRUE);
                } else if (zera_isString(res)) {
                    const char* s = zera_asCString(res);
                    if (s && std::strcmp(s, "navigate") == 0 && sender && !url.empty()) {
                        args->put_Handled(TRUE);
                        sender->Navigate(wvUtf8ToWide(url).c_str());
                    } else if (s && std::strcmp(s, "cancel") == 0) {
                        args->put_Handled(TRUE);
                    }
                }
                return S_OK;
            });
        core->add_NewWindowRequested(h, &tok);
        h->Release();
        e->newWindowToken = tok.value;
    }

    // PermissionRequested -> onPermission({ url, kind, isUserInitiated })
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2PermissionRequestedEventHandler,
            ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs*>(
            IID_ICoreWebView2PermissionRequestedEventHandler,
            [winId](ICoreWebView2* /*sender*/, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                zeraVM* vm = rt().vm;
                if (!win || win->closed) return S_OK;
                if (win->onPermissionPin < 0) {
                    if (win->sandbox) args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
                    return S_OK;
                }

                LPWSTR wUri = nullptr;
                std::string url;
                if (SUCCEEDED(args->get_Uri(&wUri)) && wUri) {
                    url = wvWideToUtf8(wUri);
                    CoTaskMemFree(wUri);
                }
                COREWEBVIEW2_PERMISSION_KIND kind = COREWEBVIEW2_PERMISSION_KIND_UNKNOWN_PERMISSION;
                args->get_PermissionKind(&kind);
                std::string kindStr = permissionKindToStr(kind);
                BOOL userInit = FALSE;
                args->get_IsUserInitiated(&userInit);

                zeraValue reqMap = zera_valMap(vm);
                zera_push(vm, reqMap);
                zeraValue uVal = zera_valString(vm, url.data(), static_cast<int>(url.size()));
                zera_push(vm, uVal);
                zera_mapSetStr(vm, reqMap, "url", uVal);
                zera_pop(vm);
                zeraValue kVal = zera_valString(vm, kindStr.data(), static_cast<int>(kindStr.size()));
                zera_push(vm, kVal);
                zera_mapSetStr(vm, reqMap, "kind", kVal);
                zera_pop(vm);
                zera_mapSetStr(vm, reqMap, "isUserInitiated", zera_valBool(userInit != FALSE));

                zeraValue res = ZERA_NULL_VAL;
                wvCallPin(vm, win->onPermissionPin, 1, &reqMap, &res);
                zera_pop(vm);

                if (zera_isBool(res)) {
                    args->put_State(zera_asBool(res)
                                        ? COREWEBVIEW2_PERMISSION_STATE_ALLOW
                                        : COREWEBVIEW2_PERMISSION_STATE_DENY);
                } else if (zera_isString(res)) {
                    const char* s = zera_asCString(res);
                    if (s && std::strcmp(s, "allow") == 0) {
                        args->put_State(COREWEBVIEW2_PERMISSION_STATE_ALLOW);
                    } else if (s && std::strcmp(s, "deny") == 0) {
                        args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
                    } else if (s && std::strcmp(s, "default") == 0) {
                        args->put_State(COREWEBVIEW2_PERMISSION_STATE_DEFAULT);
                    }
                }
                return S_OK;
            });
        core->add_PermissionRequested(h, &tok);
        h->Release();
        e->permissionToken = tok.value;
    }

    // DownloadStarting (ICoreWebView2_4) -> onDownload({ url, path, totalBytes, mimeType, contentDisposition })
    {
        ICoreWebView2_4* core4 = nullptr;
        if (SUCCEEDED(core->QueryInterface(IID_ICoreWebView2_4,
                                           reinterpret_cast<void**>(&core4))) && core4) {
            EventRegistrationToken tok{};
            auto* h = makeW2Callback<
                ICoreWebView2DownloadStartingEventHandler,
                ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs*>(
                IID_ICoreWebView2DownloadStartingEventHandler,
                [winId](ICoreWebView2* /*sender*/, ICoreWebView2DownloadStartingEventArgs* args) -> HRESULT {
                    WinEntry* win = wvFindWindow(winId);
                    zeraVM* vm = rt().vm;
                    if (!win || win->closed || !vm || win->onDownloadPin < 0) return S_OK;

                    std::string url, defPath, mime, disp;
                    INT64 totalBytes = 0;

                    LPWSTR wDef = nullptr;
                    if (SUCCEEDED(args->get_ResultFilePath(&wDef)) && wDef) {
                        defPath = wvWideToUtf8(wDef);
                        CoTaskMemFree(wDef);
                    }

                    ICoreWebView2DownloadOperation* op = nullptr;
                    if (SUCCEEDED(args->get_DownloadOperation(&op)) && op) {
                        LPWSTR wUrl = nullptr, wMime = nullptr, wDisp = nullptr;
                        if (SUCCEEDED(op->get_Uri(&wUrl)) && wUrl) {
                            url = wvWideToUtf8(wUrl);
                            CoTaskMemFree(wUrl);
                        }
                        if (SUCCEEDED(op->get_MimeType(&wMime)) && wMime) {
                            mime = wvWideToUtf8(wMime);
                            CoTaskMemFree(wMime);
                        }
                        if (SUCCEEDED(op->get_ContentDisposition(&wDisp)) && wDisp) {
                            disp = wvWideToUtf8(wDisp);
                            CoTaskMemFree(wDisp);
                        }
                        op->get_TotalBytesToReceive(&totalBytes);
                        op->Release();
                    }

                    zeraValue info = zera_valMap(vm);
                    zera_push(vm, info);
                    auto setS = [&](const char* k, const std::string& val) {
                        zeraValue sv = zera_valString(vm, val.data(), static_cast<int>(val.size()));
                        zera_push(vm, sv);
                        zera_mapSetStr(vm, info, k, sv);
                        zera_pop(vm);
                    };
                    setS("url", url);
                    setS("path", defPath);
                    setS("mimeType", mime);
                    setS("contentDisposition", disp);
                    zera_mapSetStr(vm, info, "totalBytes", zera_valInt(vm, static_cast<int64_t>(totalBytes)));

                    zeraValue res = ZERA_NULL_VAL;
                    wvCallPin(vm, win->onDownloadPin, 1, &info, &res);
                    zera_pop(vm);

                    if (zera_isBool(res) && !zera_asBool(res)) {
                        args->put_Cancel(TRUE);
                    } else if (zera_isString(res)) {
                        const char* p = zera_asCString(res);
                        if (p && *p) {
                            args->put_ResultFilePath(wvUtf8ToWide(p).c_str());
                            args->put_Handled(TRUE);
                        }
                    } else if (zera_isMap(res)) {
                        if (wvMapBool(res, "cancel", false)) {
                            args->put_Cancel(TRUE);
                        }
                        std::string newPath = wvMapStr(res, "path", "");
                        if (!newPath.empty()) {
                            args->put_ResultFilePath(wvUtf8ToWide(newPath).c_str());
                        }
                        if (wvMapBool(res, "handled", false)) {
                            args->put_Handled(TRUE);
                        }
                    }
                    return S_OK;
                });
            core4->add_DownloadStarting(h, &tok);
            h->Release();
            e->downloadToken = tok.value;
            core4->Release();
        }
    }

    applyControllerSettings(e);

    // Apply any virtual host -> local folder mappings queued before ready.
    if (!e->folderMappings.empty()) {
        ICoreWebView2_3* core3 = nullptr;
        if (SUCCEEDED(core->QueryInterface(IID_ICoreWebView2_3,
                                           reinterpret_cast<void**>(&core3))) && core3) {
            for (const auto& fm : e->folderMappings) {
                core3->SetVirtualHostNameToFolderMapping(
                    wvUtf8ToWide(fm.host).c_str(),
                    wvUtf8ToWide(fm.folder).c_str(),
                    COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
            }
            core3->Release();
        }
    }

    // WebMessageReceived -> handles HTML5 dropped files via ICoreWebView2File (`__zeraDrop`)
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2WebMessageReceivedEventHandler,
            ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*>(
            IID_ICoreWebView2WebMessageReceivedEventHandler,
            [winId](ICoreWebView2* /*sender*/, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                zeraVM* vm = rt().vm;
                if (!win || win->closed || !vm || win->onFileDropPin < 0) return S_OK;

                LPWSTR wMsg = nullptr;
                std::string msgStr;
                if (SUCCEEDED(args->TryGetWebMessageAsString(&wMsg)) && wMsg) {
                    msgStr = wvWideToUtf8(wMsg);
                    CoTaskMemFree(wMsg);
                }
                if (msgStr != "__zeraDrop") return S_OK;

                ICoreWebView2WebMessageReceivedEventArgs2* args2 = nullptr;
                if (FAILED(args->QueryInterface(IID_ICoreWebView2WebMessageReceivedEventArgs2,
                                                reinterpret_cast<void**>(&args2))) || !args2) {
                    return S_OK;
                }
                ICoreWebView2ObjectCollectionView* objs = nullptr;
                if (SUCCEEDED(args2->get_AdditionalObjects(&objs)) && objs) {
                    UINT32 count = 0;
                    objs->get_Count(&count);
                    if (count > 0) {
                        zeraValue arr = zera_valArray(vm);
                        zera_push(vm, arr);
                        for (UINT32 i = 0; i < count; i++) {
                            IUnknown* item = nullptr;
                            if (SUCCEEDED(objs->GetValueAtIndex(i, &item)) && item) {
                                ICoreWebView2File* f = nullptr;
                                if (SUCCEEDED(item->QueryInterface(IID_ICoreWebView2File,
                                                                   reinterpret_cast<void**>(&f))) && f) {
                                    LPWSTR wp = nullptr;
                                    if (SUCCEEDED(f->get_Path(&wp)) && wp) {
                                        std::string utf8 = wvWideToUtf8(wp);
                                        zeraValue sv = zera_valString(vm, utf8.data(), static_cast<int>(utf8.size()));
                                        zera_push(vm, sv);
                                        zera_arrayAppend(vm, arr, sv);
                                        zera_pop(vm);
                                        CoTaskMemFree(wp);
                                    }
                                    f->Release();
                                }
                                item->Release();
                            }
                        }
                        if (zera_arrayLength(arr) > 0) {
                            wvCallPin(vm, win->onFileDropPin, 1, &arr);
                        }
                        zera_pop(vm);
                    }
                    objs->Release();
                }
                args2->Release();
                return S_OK;
            });
        core->add_WebMessageReceived(h, &tok);
        h->Release();
        e->webMessageToken = tok.value;
    }

    markWindowReadyAndDrain(e);
}

#else // !_WIN32 (Linux GTK3/WebKitGTK & macOS Cocoa/WKWebView)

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

static void executeScriptWithFuture(WinEntry* e, const std::string& js, int futurePin) {
    if (!e || e->closed || !e->wv) {
        wvRejectMsgAndUnpin(rt().vm, futurePin, "Window is not ready or closed.");
        return;
    }
    int64_t evalId = e->nextEvalSeq++;
    e->pendingEvalPins[evalId] = futurePin;

    // Evaluate arbitrary JS expression/statement and return JSON-encoded completion or rejection.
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

#ifdef __linux__
static WebKitWebView* getLinuxWebView(WinEntry* e) {
    if (!e || !e->wv) return nullptr;
    return WEBKIT_WEB_VIEW(webview_get_native_handle(e->wv, WEBVIEW_NATIVE_HANDLE_KIND_BROWSER_CONTROLLER));
}

static GtkWidget* getLinuxWidget(WinEntry* e) {
    if (!e || !e->wv) return nullptr;
    return GTK_WIDGET(webview_get_window(e->wv));
}

static GtkWindow* getLinuxWindow(WinEntry* e) {
    GtkWidget* gw = getLinuxWidget(e);
    return gw ? GTK_WINDOW(gw) : nullptr;
}

static void applyLinuxWebViewSettings(WinEntry* e) {
    WebKitWebView* wv = getLinuxWebView(e);
    if (!wv) return;
    WebKitSettings* settings = webkit_web_view_get_settings(wv);
    if (settings) {
        if (!e->userAgent.empty()) {
            webkit_settings_set_user_agent(settings, e->userAgent.c_str());
        }
        webkit_settings_set_enable_developer_extras(settings, e->devToolsEnabled ? TRUE : FALSE);
    }
    webkit_web_view_set_zoom_level(wv, e->zoomFactor);
#if WEBKIT_CHECK_VERSION(2, 30, 0)
    webkit_web_view_set_is_muted(wv, e->muted ? TRUE : FALSE);
#endif
}

static gboolean onGtkDeleteEvent(GtkWidget* /*w*/, GdkEvent* /*ev*/, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    if (!win || win->closed) return FALSE;

    zeraVM* vm = rt().vm;
    if (vm && win->onClosePin >= 0) {
        zeraValue res = ZERA_NULL_VAL;
        wvCallPin(vm, win->onClosePin, 0, nullptr, &res);
        if (zera_isBool(res) && !zera_asBool(res)) {
            return TRUE; // Prevent close
        }
    }
    wvFinalizeWindowCleanup(win);
    return TRUE;
}

static gboolean onGtkConfigureEvent(GtkWidget* /*w*/, GdkEventConfigure* ev, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm || !ev) return FALSE;
    if (win->onResizePin >= 0) {
        zeraValue args[2] = { zera_valInt(vm, ev->width), zera_valInt(vm, ev->height) };
        wvCallPin(vm, win->onResizePin, 2, args);
    }
    if (win->onMovePin >= 0) {
        zeraValue args[2] = { zera_valInt(vm, ev->x), zera_valInt(vm, ev->y) };
        wvCallPin(vm, win->onMovePin, 2, args);
    }
    return FALSE;
}

static void onGtkActiveNotify(GObject* obj, GParamSpec* /*ps*/, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm) return;
    gboolean active = gtk_window_is_active(GTK_WINDOW(obj));
    int pin = active ? win->onFocusPin : win->onBlurPin;
    if (pin >= 0) wvCallPin(vm, pin, 0, nullptr);
}

static gboolean onGtkWindowStateEvent(GtkWidget* /*w*/, GdkEventWindowState* ev, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm || !ev) return FALSE;
    if (ev->changed_mask & GDK_WINDOW_STATE_ICONIFIED) {
        if (ev->new_window_state & GDK_WINDOW_STATE_ICONIFIED) {
            if (win->onMinimizePin >= 0) wvCallPin(vm, win->onMinimizePin, 0, nullptr);
        } else {
            if (win->onRestorePin >= 0) wvCallPin(vm, win->onRestorePin, 0, nullptr);
        }
    }
    if (ev->changed_mask & GDK_WINDOW_STATE_MAXIMIZED) {
        if (ev->new_window_state & GDK_WINDOW_STATE_MAXIMIZED) {
            if (win->onMaximizePin >= 0) wvCallPin(vm, win->onMaximizePin, 0, nullptr);
        } else {
            if (win->onRestorePin >= 0) wvCallPin(vm, win->onRestorePin, 0, nullptr);
        }
    }
    return FALSE;
}

static gboolean onWebKitDecidePolicy(WebKitWebView* /*wv*/, WebKitPolicyDecision* decision,
                                     WebKitPolicyDecisionType type, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    if (!win || win->closed) return FALSE;

    if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION ||
        type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
        auto* navDec = WEBKIT_NAVIGATION_POLICY_DECISION(decision);
        WebKitNavigationAction* action = webkit_navigation_policy_decision_get_navigation_action(navDec);
        WebKitURIRequest* req = action ? webkit_navigation_action_get_request(action) : nullptr;
        const gchar* rawUri = req ? webkit_uri_request_get_uri(req) : nullptr;
        std::string url = rawUri ? rawUri : "";

        if (type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
            zeraVM* vm = rt().vm;
            if (vm && win->onNewWindowPin >= 0) {
                zeraValue reqMap = zera_valMap(vm);
                zera_push(vm, reqMap);
                zeraValue u = zera_valString(vm, url.data(), static_cast<int>(url.size()));
                zera_push(vm, u);
                zera_mapSetStr(vm, reqMap, "url", u);
                zera_pop(vm);
                zera_mapSetStr(vm, reqMap, "isUserInitiated", zera_valBool(true));

                zeraValue res = ZERA_NULL_VAL;
                wvCallPin(vm, win->onNewWindowPin, 1, &reqMap, &res);
                zera_pop(vm);
                if (zera_isString(res)) {
                    const char* s = zera_asCString(res);
                    if (s && std::strcmp(s, "navigate") == 0 && !url.empty() && isNavigationAllowed(win, url)) {
                        webview_navigate(win->wv, url.c_str());
                    }
                }
            }
            webkit_policy_decision_ignore(decision);
            return TRUE;
        }

        if (!isNavigationAllowed(win, url)) {
            webkit_policy_decision_ignore(decision);
            return TRUE;
        }
        zeraVM* vm = rt().vm;
        if (vm && win->onNavigatePin >= 0) {
            zeraValue u = zera_valString(vm, url.data(), static_cast<int>(url.size()));
            zera_push(vm, u);
            zeraValue res = ZERA_NULL_VAL;
            wvCallPin(vm, win->onNavigatePin, 1, &u, &res);
            zera_pop(vm);
            if (zera_isBool(res) && !zera_asBool(res)) {
                webkit_policy_decision_ignore(decision);
                return TRUE;
            }
        }
    }
    return FALSE;
}

static void onWebKitLoadChanged(WebKitWebView* wv, WebKitLoadEvent ev, gpointer data) {
    if (ev != WEBKIT_LOAD_FINISHED) return;
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm || win->onLoadPin < 0) return;
    const gchar* raw = webkit_web_view_get_uri(wv);
    std::string url = raw ? raw : "";
    zeraValue u = zera_valString(vm, url.data(), static_cast<int>(url.size()));
    zera_push(vm, u);
    zeraValue args[2] = { u, zera_valBool(true) };
    wvCallPin(vm, win->onLoadPin, 2, args);
    zera_pop(vm);
}

static gboolean onWebKitLoadFailed(WebKitWebView* /*wv*/, WebKitLoadEvent /*ev*/,
                                   gchar* failingUri, GError* /*err*/, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm || win->onLoadPin < 0) return FALSE;
    std::string url = failingUri ? failingUri : "";
    zeraValue u = zera_valString(vm, url.data(), static_cast<int>(url.size()));
    zera_push(vm, u);
    zeraValue args[2] = { u, zera_valBool(false) };
    wvCallPin(vm, win->onLoadPin, 2, args);
    zera_pop(vm);
    return FALSE;
}

static void onWebKitTitleNotify(WebKitWebView* wv, GParamSpec* /*ps*/, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    zeraVM* vm = rt().vm;
    if (!win || win->closed || !vm || win->onTitlePin < 0) return;
    const gchar* raw = webkit_web_view_get_title(wv);
    std::string t = raw ? raw : "";
    zeraValue tv = zera_valString(vm, t.data(), static_cast<int>(t.size()));
    zera_push(vm, tv);
    wvCallPin(vm, win->onTitlePin, 1, &tv);
    zera_pop(vm);
}

static gboolean onWebKitContextMenu(WebKitWebView* /*wv*/, WebKitContextMenu* /*menu*/,
                                    GdkEvent* /*ev*/, WebKitHitTestResult* /*hit*/, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    return (win && !win->contextMenuEnabled) ? TRUE : FALSE;
}

static gboolean onWebKitPermissionRequest(WebKitWebView* wv, WebKitPermissionRequest* req, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    zeraVM* vm = rt().vm;
    if (!win || win->closed) return FALSE;
    if (!vm || win->onPermissionPin < 0) {
        if (win->sandbox) {
            webkit_permission_request_deny(req);
            return TRUE;
        }
        return FALSE;
    }

    const char* kind = "unknown";
    if (WEBKIT_IS_GEOLOCATION_PERMISSION_REQUEST(req)) kind = "geolocation";
    else if (WEBKIT_IS_NOTIFICATION_PERMISSION_REQUEST(req)) kind = "notifications";
    else if (WEBKIT_IS_USER_MEDIA_PERMISSION_REQUEST(req)) {
        auto* um = WEBKIT_USER_MEDIA_PERMISSION_REQUEST(req);
        kind = webkit_user_media_permission_is_for_audio_device(um) ? "microphone" : "camera";
    }
    const gchar* uri = webkit_web_view_get_uri(wv);
    std::string origin = uri ? uri : "";
    zeraValue reqMap = zera_valMap(vm);
    zera_push(vm, reqMap);
    zeraValue uVal = zera_valString(vm, origin.data(), static_cast<int>(origin.size()));
    zera_push(vm, uVal);
    zera_mapSetStr(vm, reqMap, "url", uVal);
    zera_pop(vm);
    zeraValue kVal = zera_valString(vm, kind, static_cast<int>(std::strlen(kind)));
    zera_push(vm, kVal);
    zera_mapSetStr(vm, reqMap, "kind", kVal);
    zera_pop(vm);
    zera_mapSetStr(vm, reqMap, "isUserInitiated", zera_valBool(false));

    zeraValue res = ZERA_NULL_VAL;
    wvCallPin(vm, win->onPermissionPin, 1, &reqMap, &res);
    zera_pop(vm);
    if (zera_isBool(res) && zera_asBool(res)) {
        webkit_permission_request_allow(req);
    } else if (zera_isString(res) && std::strcmp(zera_asCString(res) ? zera_asCString(res) : "", "allow") == 0) {
        webkit_permission_request_allow(req);
    } else {
        webkit_permission_request_deny(req);
    }
    return TRUE;
}
#endif // __linux__

static void attachPosixEvents(WinEntry* e) {
    if (!e || e->closed || !e->wv || e->ready) return;
    webview_bind(e->wv, "__zeraEvalRet", onPosixEvalReturn,
                 reinterpret_cast<void*>(static_cast<intptr_t>(e->id)));

#ifdef __linux__
    gpointer ud = reinterpret_cast<gpointer>(static_cast<intptr_t>(e->id));
    if (GtkWidget* gw = getLinuxWidget(e)) {
        g_signal_connect(gw, "delete-event", G_CALLBACK(onGtkDeleteEvent), ud);
        g_signal_connect(gw, "configure-event", G_CALLBACK(onGtkConfigureEvent), ud);
        g_signal_connect(gw, "notify::is-active", G_CALLBACK(onGtkActiveNotify), ud);
        g_signal_connect(gw, "window-state-event", G_CALLBACK(onGtkWindowStateEvent), ud);
    }
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        applyLinuxWebViewSettings(e);
        g_signal_connect(wv, "decide-policy", G_CALLBACK(onWebKitDecidePolicy), ud);
        g_signal_connect(wv, "load-changed", G_CALLBACK(onWebKitLoadChanged), ud);
        g_signal_connect(wv, "load-failed", G_CALLBACK(onWebKitLoadFailed), ud);
        g_signal_connect(wv, "notify::title", G_CALLBACK(onWebKitTitleNotify), ud);
        g_signal_connect(wv, "context-menu", G_CALLBACK(onWebKitContextMenu), ud);
        g_signal_connect(wv, "permission-request", G_CALLBACK(onWebKitPermissionRequest), ud);
    }
#endif

    markWindowReadyAndDrain(e);
}

#endif // _WIN32

static void onWebViewReadyDispatch(webview_t /*w*/, void* arg) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(arg));
    WinEntry* e = wvFindWindow(id);
    if (e && !e->closed) {
#ifdef _WIN32
        attachWebView2Events(e);
#else
        attachPosixEvents(e);
#endif
    }
}

// ---------- Window Cleanup & Disposal ----------

void wvFinalizeWindowCleanup(WinEntry* e) {
    if (!e || e->closed || e->destroying) return;
    e->destroying = true;
    e->closed = true;
    e->deferredDestroy = false;

    int64_t winId = e->id;
    zeraVM* vm = rt().vm;

    // Reject pending evals & ready futures, resolve pending `runAsync` futures.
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

#ifdef _WIN32
    if (e->coreWebView) {
        if (e->navStartingToken) {
            EventRegistrationToken t{ e->navStartingToken };
            e->coreWebView->remove_NavigationStarting(t);
            e->navStartingToken = 0;
        }
        if (e->navCompletedToken) {
            EventRegistrationToken t{ e->navCompletedToken };
            e->coreWebView->remove_NavigationCompleted(t);
            e->navCompletedToken = 0;
        }
        if (e->titleChangedToken) {
            EventRegistrationToken t{ e->titleChangedToken };
            e->coreWebView->remove_DocumentTitleChanged(t);
            e->titleChangedToken = 0;
        }
        if (e->webResourceToken) {
            EventRegistrationToken t{ e->webResourceToken };
            e->coreWebView->remove_WebResourceRequested(t);
            e->webResourceToken = 0;
        }
        if (e->newWindowToken) {
            EventRegistrationToken t{ e->newWindowToken };
            e->coreWebView->remove_NewWindowRequested(t);
            e->newWindowToken = 0;
        }
        if (e->permissionToken) {
            EventRegistrationToken t{ e->permissionToken };
            e->coreWebView->remove_PermissionRequested(t);
            e->permissionToken = 0;
        }
        if (e->downloadToken) {
            ICoreWebView2_4* core4 = nullptr;
            if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_4,
                                                         reinterpret_cast<void**>(&core4))) && core4) {
                EventRegistrationToken t{ e->downloadToken };
                core4->remove_DownloadStarting(t);
                core4->Release();
            }
            e->downloadToken = 0;
        }
        if (e->webMessageToken) {
            EventRegistrationToken t{ e->webMessageToken };
            e->coreWebView->remove_WebMessageReceived(t);
            e->webMessageToken = 0;
        }
        e->coreWebView->Release();
        e->coreWebView = nullptr;
    }
    if (e->controller) {
        e->controller->Release();
        e->controller = nullptr;
    }
    if (e->hwnd) {
        if (e->subclassInstalled) {
            RemoveWindowSubclass(e->hwnd, wvSubclassProc, kSubclassId);
            e->subclassInstalled = false;
        }
        rt().hwndToWinId.erase(e->hwnd);
        e->hwnd = nullptr;
    }
    if (e->customIcon) {
        DestroyIcon(e->customIcon);
        e->customIcon = nullptr;
    }
    if (e->watchHandle != INVALID_HANDLE_VALUE) {
        FindCloseChangeNotification(e->watchHandle);
        e->watchHandle = INVALID_HANDLE_VALUE;
    }
#endif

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
    return wvExpectIntArg(vm, arg, fnName, outId);
}

// ---------- JS <-> Zera `webview_bind` Bridge ----------

static std::string getCurrentDocumentUrl(WinEntry* e) {
    std::string url;
    if (!e || e->closed) return url;
#ifdef _WIN32
    if (e->coreWebView) {
        LPWSTR u = nullptr;
        if (SUCCEEDED(e->coreWebView->get_Source(&u)) && u) {
            url = wvWideToUtf8(u);
            CoTaskMemFree(u);
        }
    }
#elif defined(__linux__)
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        if (const gchar* u = webkit_web_view_get_uri(wv)) url = u;
    }
#endif
    return url;
}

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

    // Enforce trusted origin policy before executing any bound Zera handler.
    if (e->trustedOriginsEnabled) {
        std::string currentUrl = getCurrentDocumentUrl(e);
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

    // If the Zera wrapper returned `{ "__wvError": message }`, report exception (or redacted message in safeErrors mode).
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

    // Seamless `async fn` support: if the Zera callback returned a Task/Future, hand off to `asyncBindHelper`.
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
    if (!js.empty()) {
        rt().bridgeJs = std::move(js);
    }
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

#ifdef _WIN32
    bool hadPrevUdf = false;
    std::wstring prevUdf;
    if (!userData.empty()) {
        DWORD need = GetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", nullptr, 0);
        if (need > 0) {
            hadPrevUdf = true;
            prevUdf.resize(need, L'\0');
            GetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", &prevUdf[0], need);
        }
        SetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", wvUtf8ToWide(userData).c_str());
    }
#endif

    webview_t w = webview_create(debug ? 1 : 0, nullptr);

#ifdef _WIN32
    if (!userData.empty()) {
        SetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER",
                                hadPrevUdf ? prevUdf.c_str() : nullptr);
    }
#endif

    if (!w) {
        return zera_throwError(vm, ZERA_ERR_RUNTIME,
                               "Failed to initialize native WebView (ensure WebView2 runtime is installed).");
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
    }

    if (zera_isMap(opts)) {
        zeraValue bg = ZERA_NULL_VAL;
        if (zera_mapGetStr(opts, "background", &bg) && zera_isMap(bg)) {
            entry->hasBgColor = true;
            entry->bgR = static_cast<uint8_t>(std::max(0, std::min(255, wvMapInt(bg, "r", 255))));
            entry->bgG = static_cast<uint8_t>(std::max(0, std::min(255, wvMapInt(bg, "g", 255))));
            entry->bgB = static_cast<uint8_t>(std::max(0, std::min(255, wvMapInt(bg, "b", 255))));
            entry->bgA = static_cast<uint8_t>(std::max(0, std::min(255, wvMapInt(bg, "a", 255))));
        }
    }

    webview_set_title(w, title.c_str());
    webview_set_size(w, width, height, resizable ? WEBVIEW_HINT_NONE : WEBVIEW_HINT_FIXED);
    if (!rt().bridgeJs.empty()) {
        webview_init(w, rt().bridgeJs.c_str());
    }

#ifdef _WIN32
    HWND hwnd = static_cast<HWND>(webview_get_window(w));
    entry->hwnd = hwnd;
    if (hwnd) {
        rt().hwndToWinId[hwnd] = entry->id;
        entry->subclassInstalled =
            (SetWindowSubclass(hwnd, wvSubclassProc, kSubclassId, static_cast<DWORD_PTR>(entry->id)) == TRUE);
        DragAcceptFiles(hwnd, TRUE);

        if (frameless || !resizable) syncWindowFrameStyle(hwnd, frameless, resizable);
        if (darkMode) applyDarkMode(hwnd, true);
        if (alwaysOnTop) applyAlwaysOnTop(hwnd, true);

        zeraValue xVal = ZERA_NULL_VAL, yVal = ZERA_NULL_VAL;
        int64_t posX = 0, posY = 0;
        if (zera_isMap(opts) && zera_mapGetStr(opts, "x", &xVal) && zera_mapGetStr(opts, "y", &yVal) &&
            zera_tryAsInt(xVal, &posX) && zera_tryAsInt(yVal, &posY)) {
            SetWindowPos(hwnd, nullptr, static_cast<int>(posX), static_cast<int>(posY),
                         0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        } else if (wvMapBool(opts, "center", true)) {
            centerOnScreen(hwnd);
        }

        double opacity = wvMapDouble(opts, "opacity", 1.0);
        if (opacity < 1.0) {
            BYTE alpha = static_cast<BYTE>(std::max(0.0, std::min(1.0, opacity)) * 255.0);
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
            SetLayeredWindowAttributes(hwnd, 0, alpha, LWA_ALPHA);
        }

        if (fullscreen) {
            applyFullscreen(entry.get(), true);
        }
        ShowWindow(hwnd, visible ? SW_SHOW : SW_HIDE);
    }
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(entry.get())) {
        if (minW > 0 || minH > 0 || maxW > 0 || maxH > 0) {
            GdkGeometry hints{};
            int mask = 0;
            if (minW > 0 || minH > 0) {
                hints.min_width = minW > 0 ? minW : 1;
                hints.min_height = minH > 0 ? minH : 1;
                mask |= GDK_HINT_MIN_SIZE;
            }
            if (maxW > 0 || maxH > 0) {
                hints.max_width = maxW > 0 ? maxW : 32767;
                hints.max_height = maxH > 0 ? maxH : 32767;
                mask |= GDK_HINT_MAX_SIZE;
            }
            gtk_window_set_geometry_hints(gw, nullptr, &hints, static_cast<GdkWindowHints>(mask));
        }
        if (frameless) gtk_window_set_decorated(gw, FALSE);
        gtk_window_set_resizable(gw, resizable ? TRUE : FALSE);
        if (darkMode) {
            if (GtkSettings* gs = gtk_settings_get_default()) {
                g_object_set(gs, "gtk-application-prefer-dark-theme", TRUE, nullptr);
            }
        }
        if (alwaysOnTop) gtk_window_set_keep_above(gw, TRUE);

        zeraValue xVal = ZERA_NULL_VAL, yVal = ZERA_NULL_VAL;
        int64_t posX = 0, posY = 0;
        if (zera_isMap(opts) && zera_mapGetStr(opts, "x", &xVal) && zera_mapGetStr(opts, "y", &yVal) &&
            zera_tryAsInt(xVal, &posX) && zera_tryAsInt(yVal, &posY)) {
            gtk_window_move(gw, static_cast<gint>(posX), static_cast<gint>(posY));
        } else if (wvMapBool(opts, "center", true)) {
            gtk_window_set_position(gw, GTK_WIN_POS_CENTER);
        }

        double opacity = wvMapDouble(opts, "opacity", 1.0);
        if (opacity < 1.0) {
            gtk_widget_set_opacity(GTK_WIDGET(gw), std::max(0.0, std::min(1.0, opacity)));
        }
        if (fullscreen) gtk_window_fullscreen(gw);
        if (visible) gtk_widget_show_all(GTK_WIDGET(gw));
        else gtk_widget_hide(GTK_WIDGET(gw));
    }
#endif

    int64_t id = entry->id;
    rt().windows[id] = std::move(entry);

    // Schedule WebView2 controller hookup + onReady notification cleanly via dispatcher.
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

static bool fnWinShow(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "show expects window.");
    WinEntry* e = requireOpenWin(vm, args[0], "show");
    if (!e) return false;
#ifdef _WIN32
    if (e->hwnd) { ShowWindow(e->hwnd, SW_SHOW); e->visible = true; }
#elif defined(__linux__)
    if (GtkWidget* gw = getLinuxWidget(e)) { gtk_widget_show_all(gw); e->visible = true; }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinHide(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "hide expects window.");
    WinEntry* e = requireOpenWin(vm, args[0], "hide");
    if (!e) return false;
#ifdef _WIN32
    if (e->hwnd) { ShowWindow(e->hwnd, SW_HIDE); e->visible = false; }
#elif defined(__linux__)
    if (GtkWidget* gw = getLinuxWidget(e)) { gtk_widget_hide(gw); e->visible = false; }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinFocus(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "focus expects window.");
    WinEntry* e = requireOpenWin(vm, args[0], "focus");
    if (!e) return false;
#ifdef _WIN32
    if (e->hwnd) {
        if (IsIconic(e->hwnd)) ShowWindow(e->hwnd, SW_RESTORE);
        ShowWindow(e->hwnd, SW_SHOW);
        SetForegroundWindow(e->hwnd);
        SetFocus(e->hwnd);
    }
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) {
        gtk_window_deiconify(gw);
        gtk_window_present(gw);
    }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinClose(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "close expects window.");
    int64_t id = 0;
    if (!extractWinId(vm, args[0], "close", &id)) return false;
    if (WinEntry* e = wvFindWindow(id)) {
        wvFinalizeWindowCleanup(e);
    }
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinIsClosed(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 1) return zera_throwError(vm, ZERA_ERR_TYPE, "isClosed expects window.");
    int64_t id = 0;
    if (!extractWinId(vm, args[0], "isClosed", &id)) return false;
    WinEntry* e = wvFindWindow(id);
    *out = zera_valBool(e == nullptr || e->closed);
    return true;
}

static bool fnWinIsVisible(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isVisible");
    if (!e) return false;
    bool vis = false;
#ifdef _WIN32
    if (e->hwnd) vis = (IsWindowVisible(e->hwnd) != FALSE);
#elif defined(__linux__)
    if (GtkWidget* gw = getLinuxWidget(e)) vis = (gtk_widget_get_visible(gw) != FALSE);
    else vis = e->visible;
#else
    vis = e->visible;
#endif
    *out = zera_valBool(vis);
    return true;
}

static bool fnWinIsFocused(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isFocused");
    if (!e) return false;
    bool foc = false;
#ifdef _WIN32
    if (e->hwnd) foc = (GetForegroundWindow() == e->hwnd);
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) foc = (gtk_window_is_active(gw) != FALSE);
#endif
    *out = zera_valBool(foc);
    return true;
}

static bool fnWinGetTitle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "title");
    if (!e) return false;
#ifdef _WIN32
    if (e->hwnd) {
        int len = GetWindowTextLengthW(e->hwnd);
        if (len >= 0) {
            std::wstring buf(static_cast<size_t>(len + 1), L'\0');
            GetWindowTextW(e->hwnd, &buf[0], len + 1);
            buf.resize(static_cast<size_t>(len));
            e->title = wvWideToUtf8(buf);
        }
    }
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) {
        const gchar* gt = gtk_window_get_title(gw);
        if (gt) e->title = gt;
    }
#endif
    *out = zera_valString(vm, e->title.data(), static_cast<int>(e->title.size()));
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

static bool fnWinGetSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "size");
    if (!e) return false;
    int w = e->width, h = e->height;
#ifdef _WIN32
    if (e->hwnd) {
        RECT r{};
        GetClientRect(e->hwnd, &r);
        w = r.right - r.left;
        h = r.bottom - r.top;
    }
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) {
        gtk_window_get_size(gw, &w, &h);
    }
#endif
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
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinGetPosition(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "position");
    if (!e) return false;
    int x = 0, y = 0;
#ifdef _WIN32
    if (e->hwnd) {
        RECT r{};
        GetWindowRect(e->hwnd, &r);
        x = r.left;
        y = r.top;
    }
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) {
        gtk_window_get_position(gw, &x, &y);
    }
#endif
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
#ifdef _WIN32
    if (e->hwnd) {
        SetWindowPos(e->hwnd, nullptr, static_cast<int>(x), static_cast<int>(y),
                     0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) {
        gtk_window_move(gw, static_cast<gint>(x), static_cast<gint>(y));
    }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinCenter(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "center");
    if (!e) return false;
#ifdef _WIN32
    centerOnScreen(e->hwnd);
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) {
        GdkDisplay* disp = gdk_display_get_default();
        GdkWindow* gdkw = gtk_widget_get_window(GTK_WIDGET(gw));
        GdkMonitor* mon = (disp && gdkw) ? gdk_display_get_monitor_at_window(disp, gdkw)
                                       : (disp ? gdk_display_get_primary_monitor(disp) : nullptr);
        if (mon) {
            GdkRectangle work{};
            gdk_monitor_get_workarea(mon, &work);
            int w = e->width, h = e->height;
            gtk_window_get_size(gw, &w, &h);
            int tx = work.x + std::max(0, (work.width - w) / 2);
            int ty = work.y + std::max(0, (work.height - h) / 2);
            gtk_window_move(gw, tx, ty);
        } else {
            gtk_window_set_position(gw, GTK_WIN_POS_CENTER);
        }
    }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetResizable(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setResizable expects (window, Bool).");
    WinEntry* e = requireOpenWin(vm, args[0], "setResizable");
    if (!e) return false;
    if (!zera_isBool(args[1])) return zera_throwError(vm, ZERA_ERR_TYPE, "setResizable expects Bool.");
    e->resizable = zera_asBool(args[1]);
#ifdef _WIN32
    syncWindowFrameStyle(e->hwnd, e->frameless, e->resizable);
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) gtk_window_set_resizable(gw, e->resizable ? TRUE : FALSE);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinMinimize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "minimize");
    if (!e) return false;
#ifdef _WIN32
    if (e->hwnd) ShowWindow(e->hwnd, SW_MINIMIZE);
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) gtk_window_iconify(gw);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinMaximize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "maximize");
    if (!e) return false;
#ifdef _WIN32
    if (e->hwnd) ShowWindow(e->hwnd, SW_MAXIMIZE);
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) gtk_window_maximize(gw);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinRestore(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "restore");
    if (!e) return false;
#ifdef _WIN32
    if (e->hwnd) ShowWindow(e->hwnd, SW_RESTORE);
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) {
        gtk_window_deiconify(gw);
        gtk_window_unmaximize(gw);
    }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinIsMinimized(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isMinimized");
    if (!e) return false;
    bool res = false;
#ifdef _WIN32
    if (e->hwnd) res = (IsIconic(e->hwnd) != FALSE);
#elif defined(__linux__)
    if (GtkWidget* gw = getLinuxWidget(e)) {
        if (GdkWindow* gdkw = gtk_widget_get_window(gw)) {
            res = (gdk_window_get_state(gdkw) & GDK_WINDOW_STATE_ICONIFIED) != 0;
        }
    }
#endif
    *out = zera_valBool(res);
    return true;
}

static bool fnWinIsMaximized(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isMaximized");
    if (!e) return false;
    bool res = false;
#ifdef _WIN32
    if (e->hwnd) res = (IsZoomed(e->hwnd) != FALSE);
#elif defined(__linux__)
    if (GtkWidget* gw = getLinuxWidget(e)) {
        if (GdkWindow* gdkw = gtk_widget_get_window(gw)) {
            res = (gdk_window_get_state(gdkw) & GDK_WINDOW_STATE_MAXIMIZED) != 0;
        }
    }
#endif
    *out = zera_valBool(res);
    return true;
}

static bool fnWinSetFullscreen(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2 || !zera_isBool(args[1])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setFullscreen expects (window, Bool).");
    }
    WinEntry* e = requireOpenWin(vm, args[0], "setFullscreen");
    if (!e) return false;
#ifdef _WIN32
    applyFullscreen(e, zera_asBool(args[1]));
#elif defined(__linux__)
    e->fullscreen = zera_asBool(args[1]);
    if (GtkWindow* gw = getLinuxWindow(e)) {
        if (e->fullscreen) gtk_window_fullscreen(gw);
        else gtk_window_unfullscreen(gw);
    }
#else
    e->fullscreen = zera_asBool(args[1]);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinIsFullscreen(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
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
#ifdef _WIN32
    applyAlwaysOnTop(e->hwnd, e->alwaysOnTop);
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) gtk_window_set_keep_above(gw, e->alwaysOnTop ? TRUE : FALSE);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinIsAlwaysOnTop(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isAlwaysOnTop");
    if (!e) return false;
    *out = zera_valBool(e->alwaysOnTop);
    return true;
}

static bool fnWinFlash(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "flash");
    if (!e) return false;
    bool active = (argc >= 2 && zera_isBool(args[1])) ? zera_asBool(args[1]) : true;
#ifdef _WIN32
    if (e->hwnd) {
        FLASHWINFO fw{};
        fw.cbSize = sizeof(fw);
        fw.hwnd = e->hwnd;
        fw.dwFlags = active ? (FLASHW_TRAY | FLASHW_TIMERNOFG) : FLASHW_STOP;
        fw.uCount = active ? 3 : 0;
        FlashWindowEx(&fw);
    }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinStartDrag(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "startDrag");
    if (!e) return false;
#ifdef _WIN32
    if (e->hwnd) {
        ReleaseCapture();
        PostMessageW(e->hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinScreen(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "screen");
    if (!e) return false;
    int sw = 1920, sh = 1080;
    int ww = sw, wh = sh;
#ifdef _WIN32
    sw = GetSystemMetrics(SM_CXSCREEN);
    sh = GetSystemMetrics(SM_CYSCREEN);
    ww = sw;
    wh = sh;
    if (e->hwnd) {
        HMONITOR mon = MonitorFromWindow(e->hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(mon, &mi)) {
            sw = mi.rcMonitor.right - mi.rcMonitor.left;
            sh = mi.rcMonitor.bottom - mi.rcMonitor.top;
            ww = mi.rcWork.right - mi.rcWork.left;
            wh = mi.rcWork.bottom - mi.rcWork.top;
        }
    }
#elif defined(__linux__)
    GdkDisplay* disp = gdk_display_get_default();
    GdkWindow* gdkw = getLinuxWidget(e) ? gtk_widget_get_window(getLinuxWidget(e)) : nullptr;
    GdkMonitor* mon = (disp && gdkw) ? gdk_display_get_monitor_at_window(disp, gdkw)
                                   : (disp ? gdk_display_get_primary_monitor(disp) : nullptr);
    if (mon) {
        GdkRectangle geo{}, work{};
        gdk_monitor_get_geometry(mon, &geo);
        gdk_monitor_get_workarea(mon, &work);
        sw = geo.width;
        sh = geo.height;
        ww = work.width;
        wh = work.height;
    }
#endif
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
#ifdef _WIN32
    applyDarkMode(e->hwnd, e->darkMode);
#elif defined(__linux__)
    if (GtkSettings* gs = gtk_settings_get_default()) {
        g_object_set(gs, "gtk-application-prefer-dark-theme", e->darkMode ? TRUE : FALSE, nullptr);
    }
#endif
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
#ifdef _WIN32
    if (e->hwnd) {
        LONG_PTR ex = GetWindowLongPtrW(e->hwnd, GWL_EXSTYLE);
        SetWindowLongPtrW(e->hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
        SetLayeredWindowAttributes(e->hwnd, 0, static_cast<BYTE>(alpha * 255.0), LWA_ALPHA);
    }
#elif defined(__linux__)
    if (GtkWidget* gw = getLinuxWidget(e)) gtk_widget_set_opacity(gw, alpha);
#endif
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
#ifdef _WIN32
    applyControllerSettings(e);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetIcon(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setIcon expects (window, path).");
    WinEntry* e = requireOpenWin(vm, args[0], "setIcon");
    if (!e) return false;
    std::string path;
    if (!wvExpectStrArg(vm, args[1], "setIcon", path)) return false;
#ifdef _WIN32
    if (e->hwnd) {
        std::wstring wp = wvUtf8ToWide(path);
        HICON hIcon = static_cast<HICON>(LoadImageW(nullptr, wp.c_str(), IMAGE_ICON, 0, 0,
                                                   LR_LOADFROMFILE | LR_DEFAULTSIZE));
        if (!hIcon) {
            return zera_throwError(vm, ZERA_ERR_RUNTIME, "Failed to load .ico icon: %s", path.c_str());
        }
        if (e->customIcon) DestroyIcon(e->customIcon);
        e->customIcon = hIcon;
        SendMessageW(e->hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hIcon));
        SendMessageW(e->hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hIcon));
    }
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) {
        GError* gerr = nullptr;
        if (!gtk_window_set_icon_from_file(gw, path.c_str(), &gerr)) {
            std::string msg = gerr && gerr->message ? gerr->message : "unknown error";
            if (gerr) g_error_free(gerr);
            return zera_throwError(vm, ZERA_ERR_RUNTIME, "Failed to load icon '%s': %s",
                                   path.c_str(), msg.c_str());
        }
    }
#endif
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
#ifdef _WIN32
    if (e->coreWebView) {
        ICoreWebView2_3* core3 = nullptr;
        if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_3,
                                                     reinterpret_cast<void**>(&core3))) && core3) {
            core3->SetVirtualHostNameToFolderMapping(
                wvUtf8ToWide(host).c_str(),
                wvUtf8ToWide(dir).c_str(),
                COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
            core3->Release();
        }
    }
#endif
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

    int pin = wvPin(vm, args[2]);
    e->requestRoutes.push_back(RequestRoute{ pat, pin });
#ifdef _WIN32
    if (e->coreWebView) {
        std::wstring wp = wvUtf8ToWide(pat.empty() ? "*" : pat);
        e->coreWebView->AddWebResourceRequestedFilter(wp.c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinReload(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "reload");
    if (!e) return false;
#ifdef _WIN32
    if (e->coreWebView) e->coreWebView->Reload();
    else webview_eval(e->wv, "location.reload();");
#elif defined(__linux__)
    if (WebKitWebView* wv = getLinuxWebView(e)) webkit_web_view_reload(wv);
    else webview_eval(e->wv, "location.reload();");
#else
    webview_eval(e->wv, "location.reload();");
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinStop(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "stop");
    if (!e) return false;
#ifdef _WIN32
    if (e->coreWebView) e->coreWebView->Stop();
#elif defined(__linux__)
    if (WebKitWebView* wv = getLinuxWebView(e)) webkit_web_view_stop_loading(wv);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinBack(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "back");
    if (!e) return false;
#ifdef _WIN32
    if (e->coreWebView) e->coreWebView->GoBack();
#elif defined(__linux__)
    if (WebKitWebView* wv = getLinuxWebView(e)) webkit_web_view_go_back(wv);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinForward(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "forward");
    if (!e) return false;
#ifdef _WIN32
    if (e->coreWebView) e->coreWebView->GoForward();
#elif defined(__linux__)
    if (WebKitWebView* wv = getLinuxWebView(e)) webkit_web_view_go_forward(wv);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinCanGoBack(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "canGoBack");
    if (!e) return false;
    bool can = false;
#ifdef _WIN32
    BOOL b = FALSE;
    if (e->coreWebView && SUCCEEDED(e->coreWebView->get_CanGoBack(&b))) can = (b != FALSE);
#elif defined(__linux__)
    if (WebKitWebView* wv = getLinuxWebView(e)) can = (webkit_web_view_can_go_back(wv) != FALSE);
#endif
    *out = zera_valBool(can);
    return true;
}

static bool fnWinCanGoForward(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "canGoForward");
    if (!e) return false;
    bool can = false;
#ifdef _WIN32
    BOOL b = FALSE;
    if (e->coreWebView && SUCCEEDED(e->coreWebView->get_CanGoForward(&b))) can = (b != FALSE);
#elif defined(__linux__)
    if (WebKitWebView* wv = getLinuxWebView(e)) can = (webkit_web_view_can_go_forward(wv) != FALSE);
#endif
    *out = zera_valBool(can);
    return true;
}

static bool fnWinUrl(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "url");
    if (!e) return false;
    std::string url = getCurrentDocumentUrl(e);
    *out = zera_valString(vm, url.data(), static_cast<int>(url.size()));
    return true;
}

static bool fnWinPageTitle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "pageTitle");
    if (!e) return false;
    std::string t;
#ifdef _WIN32
    if (e->coreWebView) {
        LPWSTR w = nullptr;
        if (SUCCEEDED(e->coreWebView->get_DocumentTitle(&w)) && w) {
            t = wvWideToUtf8(w);
            CoTaskMemFree(w);
        }
    }
#elif defined(__linux__)
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        if (const gchar* s = webkit_web_view_get_title(wv)) t = s;
    }
#endif
    *out = zera_valString(vm, t.data(), static_cast<int>(t.size()));
    return true;
}

static bool fnWinZoom(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "zoom");
    if (!e) return false;
    double z = e->zoomFactor;
#ifdef _WIN32
    if (e->controller) e->controller->get_ZoomFactor(&z);
#elif defined(__linux__)
    if (WebKitWebView* wv = getLinuxWebView(e)) z = webkit_web_view_get_zoom_level(wv);
#endif
    *out = zera_valFloat(z);
    return true;
}

static bool fnWinSetZoom(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setZoom expects (window, factor).");
    WinEntry* e = requireOpenWin(vm, args[0], "setZoom");
    if (!e) return false;
    double z = 1.0;
    if (!wvExpectNumArg(vm, args[1], "setZoom", &z)) return false;
    e->zoomFactor = std::max(0.25, std::min(5.0, z));
#ifdef _WIN32
    if (e->controller) e->controller->put_ZoomFactor(e->zoomFactor);
#elif defined(__linux__)
    if (WebKitWebView* wv = getLinuxWebView(e)) webkit_web_view_set_zoom_level(wv, e->zoomFactor);
#endif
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
#ifdef _WIN32
    applyControllerSettings(e);
#elif defined(__linux__)
    applyLinuxWebViewSettings(e);
#endif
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
#ifdef _WIN32
    applyControllerSettings(e);
#endif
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
#ifdef _WIN32
    applyControllerSettings(e);
#elif defined(__linux__)
    applyLinuxWebViewSettings(e);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinOpenDevTools(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "openDevTools");
    if (!e) return false;
#ifdef _WIN32
    if (e->coreWebView) e->coreWebView->OpenDevToolsWindow();
#elif defined(__linux__)
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        if (WebKitWebInspector* ins = webkit_web_view_get_inspector(wv)) {
            webkit_web_inspector_show(ins);
        }
    }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinClearCache(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "clearCache");
    if (!e) return false;
#ifdef _WIN32
    if (e->coreWebView) {
        std::wstring js = L"if (window.caches) { caches.keys().then(ks => ks.forEach(k => caches.delete(k))); }";
        e->coreWebView->ExecuteScript(js.c_str(), nullptr);
    }
#elif defined(__linux__)
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        if (WebKitWebContext* ctx = webkit_web_view_get_context(wv)) {
            webkit_web_context_clear_cache(ctx);
        }
    }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinClearCookies(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "clearCookies");
    if (!e) return false;
#ifdef _WIN32
    if (e->coreWebView) {
        ICoreWebView2_2* core2 = nullptr;
        if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_2,
                                                     reinterpret_cast<void**>(&core2))) && core2) {
            ICoreWebView2CookieManager* mgr = nullptr;
            if (SUCCEEDED(core2->get_CookieManager(&mgr)) && mgr) {
                mgr->DeleteAllCookies();
                mgr->Release();
            }
            core2->Release();
        }
    }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinPrintPage(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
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
#ifdef _WIN32
    applyControllerSettings(e);
#endif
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
#ifdef _WIN32
    applyControllerSettings(e);
#endif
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
#ifdef _WIN32
    applyControllerSettings(e);
#elif defined(__linux__)
    applyLinuxWebViewSettings(e);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinIsMuted(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "isMuted");
    if (!e) return false;
    bool res = e->muted;
#ifdef _WIN32
    if (e->coreWebView) {
        ICoreWebView2_8* core8 = nullptr;
        if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_8,
                                                     reinterpret_cast<void**>(&core8))) && core8) {
            BOOL m = FALSE;
            if (SUCCEEDED(core8->get_IsMuted(&m))) res = (m != FALSE);
            core8->Release();
        }
    }
#endif
    *out = zera_valBool(res);
    return true;
}

static bool fnWinScreenshotAsync(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "screenshot expects (window, path[, format]).");
    WinEntry* e = requireOpenWin(vm, args[0], "screenshot");
    if (!e) return false;
    std::string path;
    if (!wvExpectStrArg(vm, args[1], "screenshot(path)", path)) return false;
    std::string fmt = "png";
    if (argc >= 3 && zera_isString(args[2])) {
        wvExpectStrArg(vm, args[2], "screenshot(format)", fmt);
    }

    zeraValue fut = zera_newFuture(vm);
    zera_push(vm, fut);
    int futPin = wvPin(vm, fut);
    zera_pop(vm);

#ifdef _WIN32
    if (!e->coreWebView) {
        wvRejectMsgAndUnpin(vm, futPin, "WebView2 is not ready yet; await win.ready() first.");
        *out = fut;
        return true;
    }

    std::wstring wp = wvUtf8ToWide(path);
    wchar_t absBuf[2048] = {};
    DWORD absLen = GetFullPathNameW(wp.c_str(), static_cast<DWORD>(sizeof(absBuf) / sizeof(absBuf[0])), absBuf, nullptr);
    std::wstring absPath = (absLen > 0 && absLen < 2048) ? std::wstring(absBuf, absLen) : wp;

    IStream* fileStream = nullptr;
    HRESULT hr = SHCreateStreamOnFileEx(
        absPath.c_str(),
        STGM_CREATE | STGM_WRITE | STGM_SHARE_DENY_WRITE,
        FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &fileStream);
    if (FAILED(hr) || !fileStream) {
        wvRejectMsgAndUnpin(vm, futPin, "Failed to open screenshot output file.");
        *out = fut;
        return true;
    }

    COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT imgFmt =
        (fmt == "jpeg" || fmt == "jpg")
            ? COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_JPEG
            : COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG;

    auto* handler = makeW1Callback<ICoreWebView2CapturePreviewCompletedHandler, HRESULT>(
        IID_ICoreWebView2CapturePreviewCompletedHandler,
        [futPin, fileStream, path](HRESULT err) mutable -> HRESULT {
            if (fileStream) fileStream->Release();
            zeraVM* v = rt().vm;
            if (!v) return S_OK;
            int pin = futPin;
            if (FAILED(err)) {
                wvRejectMsgAndUnpin(v, pin, "CapturePreview failed.");
            } else {
                zeraValue pVal = zera_valString(v, path.data(), static_cast<int>(path.size()));
                zera_push(v, pVal);
                wvResolveAndUnpin(v, pin, pVal);
                zera_pop(v);
            }
            return S_OK;
        });

    hr = e->coreWebView->CapturePreview(imgFmt, fileStream, handler);
    handler->Release();
    if (FAILED(hr)) {
        fileStream->Release();
        wvRejectMsgAndUnpin(vm, futPin, "CapturePreview call failed.");
    }
#else
    wvRejectMsgAndUnpin(vm, futPin, "screenshot() is currently supported on Windows WebView2.");
#endif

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

    zeraValue fut = zera_newFuture(vm);
    zera_push(vm, fut);
    int futPin = wvPin(vm, fut);
    zera_pop(vm);

#ifdef _WIN32
    if (!e->coreWebView) {
        wvRejectMsgAndUnpin(vm, futPin, "WebView2 is not ready yet; await win.ready() first.");
        *out = fut;
        return true;
    }

    ICoreWebView2_7* core7 = nullptr;
    if (FAILED(e->coreWebView->QueryInterface(IID_ICoreWebView2_7,
                                              reinterpret_cast<void**>(&core7))) || !core7) {
        wvRejectMsgAndUnpin(vm, futPin, "PrintToPdf is unavailable on this WebView2 runtime.");
        *out = fut;
        return true;
    }

    ICoreWebView2PrintSettings* printSettings = nullptr;
    if (zera_isMap(opts)) {
        ICoreWebView2_2* core2 = nullptr;
        ICoreWebView2Environment* env = nullptr;
        ICoreWebView2Environment6* env6 = nullptr;
        if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_2, reinterpret_cast<void**>(&core2))) &&
            core2 && SUCCEEDED(core2->get_Environment(&env)) && env &&
            SUCCEEDED(env->QueryInterface(IID_ICoreWebView2Environment6, reinterpret_cast<void**>(&env6))) &&
            env6) {
            if (SUCCEEDED(env6->CreatePrintSettings(&printSettings)) && printSettings) {
                if (wvMapBool(opts, "landscape", false)) {
                    printSettings->put_Orientation(COREWEBVIEW2_PRINT_ORIENTATION_LANDSCAPE);
                }
                double scale = wvMapDouble(opts, "scale", 1.0);
                if (scale > 0.05) printSettings->put_ScaleFactor(scale);
                zeraValue tmp = ZERA_NULL_VAL;
                if (zera_mapGetStr(opts, "printBackgrounds", &tmp) && zera_isBool(tmp)) {
                    printSettings->put_ShouldPrintBackgrounds(zera_asBool(tmp) ? TRUE : FALSE);
                }
                if (zera_mapGetStr(opts, "headerFooter", &tmp) && zera_isBool(tmp)) {
                    printSettings->put_ShouldPrintHeaderAndFooter(zera_asBool(tmp) ? TRUE : FALSE);
                }
                if (zera_mapGetStr(opts, "marginTop", &tmp) && zera_isNumber(tmp)) {
                    printSettings->put_MarginTop(zera_asNumber(tmp));
                }
                if (zera_mapGetStr(opts, "marginBottom", &tmp) && zera_isNumber(tmp)) {
                    printSettings->put_MarginBottom(zera_asNumber(tmp));
                }
                if (zera_mapGetStr(opts, "marginLeft", &tmp) && zera_isNumber(tmp)) {
                    printSettings->put_MarginLeft(zera_asNumber(tmp));
                }
                if (zera_mapGetStr(opts, "marginRight", &tmp) && zera_isNumber(tmp)) {
                    printSettings->put_MarginRight(zera_asNumber(tmp));
                }
            }
        }
        if (env6) env6->Release();
        if (env) env->Release();
        if (core2) core2->Release();
    }

    auto* handler = makeW2Callback<ICoreWebView2PrintToPdfCompletedHandler, HRESULT, BOOL>(
        IID_ICoreWebView2PrintToPdfCompletedHandler,
        [futPin](HRESULT err, BOOL isSuccessful) mutable -> HRESULT {
            zeraVM* v = rt().vm;
            if (!v) return S_OK;
            int pin = futPin;
            if (FAILED(err)) {
                wvRejectMsgAndUnpin(v, pin, "PrintToPdf failed.");
            } else {
                wvResolveAndUnpin(v, pin, zera_valBool(isSuccessful != FALSE));
            }
            return S_OK;
        });

    std::wstring wp = wvUtf8ToWide(path);
    wchar_t absBuf[2048] = {};
    DWORD absLen = GetFullPathNameW(wp.c_str(), static_cast<DWORD>(sizeof(absBuf) / sizeof(absBuf[0])), absBuf, nullptr);
    std::wstring absPath = (absLen > 0 && absLen < 2048) ? std::wstring(absBuf, absLen) : wp;

    HRESULT hr = core7->PrintToPdf(absPath.c_str(), printSettings, handler);
    if (printSettings) printSettings->Release();
    handler->Release();
    core7->Release();
    if (FAILED(hr)) {
        wvRejectMsgAndUnpin(vm, futPin, "PrintToPdf call failed.");
    }
#else
    wvRejectMsgAndUnpin(vm, futPin, "printToPdf() is currently supported on Windows WebView2.");
#endif

    *out = fut;
    return true;
}

static bool fnWinClearBrowsingDataAsync(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "clearBrowsingData");
    if (!e) return false;
    std::string kind = "all";
    if (argc >= 2 && zera_isString(args[1])) {
        wvExpectStrArg(vm, args[1], "clearBrowsingData(kind)", kind);
    }

    zeraValue fut = zera_newFuture(vm);
    zera_push(vm, fut);
    int futPin = wvPin(vm, fut);
    zera_pop(vm);

#ifdef _WIN32
    if (!e->coreWebView) {
        wvRejectMsgAndUnpin(vm, futPin, "WebView2 is not ready yet; await win.ready() first.");
        *out = fut;
        return true;
    }

    COREWEBVIEW2_BROWSING_DATA_KINDS flags = COREWEBVIEW2_BROWSING_DATA_KINDS_ALL_PROFILE;
    if      (kind == "cache")   flags = static_cast<COREWEBVIEW2_BROWSING_DATA_KINDS>(
        COREWEBVIEW2_BROWSING_DATA_KINDS_DISK_CACHE | COREWEBVIEW2_BROWSING_DATA_KINDS_CACHE_STORAGE);
    else if (kind == "cookies") flags = COREWEBVIEW2_BROWSING_DATA_KINDS_COOKIES;
    else if (kind == "history") flags = static_cast<COREWEBVIEW2_BROWSING_DATA_KINDS>(
        COREWEBVIEW2_BROWSING_DATA_KINDS_BROWSING_HISTORY | COREWEBVIEW2_BROWSING_DATA_KINDS_DOWNLOAD_HISTORY);
    else if (kind == "storage") flags = static_cast<COREWEBVIEW2_BROWSING_DATA_KINDS>(
        COREWEBVIEW2_BROWSING_DATA_KINDS_ALL_DOM_STORAGE | COREWEBVIEW2_BROWSING_DATA_KINDS_INDEXED_DB |
        COREWEBVIEW2_BROWSING_DATA_KINDS_LOCAL_STORAGE);

    ICoreWebView2_13* core13 = nullptr;
    ICoreWebView2Profile* prof = nullptr;
    ICoreWebView2Profile2* prof2 = nullptr;
    if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_13, reinterpret_cast<void**>(&core13))) &&
        core13 && SUCCEEDED(core13->get_Profile(&prof)) && prof &&
        SUCCEEDED(prof->QueryInterface(IID_ICoreWebView2Profile2, reinterpret_cast<void**>(&prof2))) && prof2) {
        auto* handler = makeW1Callback<ICoreWebView2ClearBrowsingDataCompletedHandler, HRESULT>(
            IID_ICoreWebView2ClearBrowsingDataCompletedHandler,
            [futPin](HRESULT err) mutable -> HRESULT {
                zeraVM* v = rt().vm;
                if (!v) return S_OK;
                int pin = futPin;
                if (FAILED(err)) wvRejectMsgAndUnpin(v, pin, "ClearBrowsingData failed.");
                else wvResolveAndUnpin(v, pin, zera_valBool(true));
                return S_OK;
            });
        HRESULT hr = prof2->ClearBrowsingData(flags, handler);
        handler->Release();
        prof2->Release();
        prof->Release();
        core13->Release();
        if (FAILED(hr)) wvRejectMsgAndUnpin(vm, futPin, "ClearBrowsingData call failed.");
    } else {
        if (prof2) prof2->Release();
        if (prof) prof->Release();
        if (core13) core13->Release();
        wvResolveAndUnpin(vm, futPin, zera_valBool(false));
    }
#else
    wvResolveAndUnpin(vm, futPin, zera_valBool(false));
#endif

    *out = fut;
    return true;
}

static bool fnWinCookiesAsync(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "cookies");
    if (!e) return false;
    std::string url;
    if (argc >= 2 && zera_isString(args[1])) {
        wvExpectStrArg(vm, args[1], "cookies(url)", url);
    }

    zeraValue fut = zera_newFuture(vm);
    zera_push(vm, fut);
    int futPin = wvPin(vm, fut);
    zera_pop(vm);

#ifdef _WIN32
    if (!e->coreWebView) {
        wvRejectMsgAndUnpin(vm, futPin, "WebView2 is not ready yet; await win.ready() first.");
        *out = fut;
        return true;
    }
    ICoreWebView2_2* core2 = nullptr;
    ICoreWebView2CookieManager* mgr = nullptr;
    if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_2, reinterpret_cast<void**>(&core2))) &&
        core2 && SUCCEEDED(core2->get_CookieManager(&mgr)) && mgr) {
        auto* handler = makeW2Callback<ICoreWebView2GetCookiesCompletedHandler, HRESULT, ICoreWebView2CookieList*>(
            IID_ICoreWebView2GetCookiesCompletedHandler,
            [futPin](HRESULT err, ICoreWebView2CookieList* list) mutable -> HRESULT {
                zeraVM* v = rt().vm;
                if (!v) return S_OK;
                int pin = futPin;
                if (FAILED(err) || !list) {
                    wvRejectMsgAndUnpin(v, pin, "GetCookies failed.");
                    return S_OK;
                }
                zeraValue arr = zera_valArray(v);
                zera_push(v, arr);
                UINT32 count = 0;
                list->get_Count(&count);
                for (UINT32 i = 0; i < count; i++) {
                    ICoreWebView2Cookie* ck = nullptr;
                    if (FAILED(list->GetValueAtIndex(i, &ck)) || !ck) continue;
                    zeraValue m = zera_valMap(v);
                    zera_push(v, m);

                    auto setW = [&](const char* k, LPWSTR w) {
                        std::string s = w ? wvWideToUtf8(w) : "";
                        if (w) CoTaskMemFree(w);
                        zeraValue sv = zera_valString(v, s.data(), static_cast<int>(s.size()));
                        zera_push(v, sv);
                        zera_mapSetStr(v, m, k, sv);
                        zera_pop(v);
                    };
                    LPWSTR wn = nullptr, wv = nullptr, wd = nullptr, wp = nullptr;
                    ck->get_Name(&wn);   setW("name", wn);
                    ck->get_Value(&wv);  setW("value", wv);
                    ck->get_Domain(&wd); setW("domain", wd);
                    ck->get_Path(&wp);   setW("path", wp);

                    BOOL httpOnly = FALSE, secure = FALSE, sess = FALSE;
                    ck->get_IsHttpOnly(&httpOnly);
                    ck->get_IsSecure(&secure);
                    ck->get_IsSession(&sess);
                    zera_mapSetStr(v, m, "isHttpOnly", zera_valBool(httpOnly != FALSE));
                    zera_mapSetStr(v, m, "isSecure", zera_valBool(secure != FALSE));
                    zera_mapSetStr(v, m, "isSession", zera_valBool(sess != FALSE));

                    zera_arrayAppend(v, arr, m);
                    zera_pop(v); // m
                    ck->Release();
                }
                wvResolveAndUnpin(v, pin, arr);
                zera_pop(v); // arr
                return S_OK;
            });
        HRESULT hr = mgr->GetCookies(url.empty() ? nullptr : wvUtf8ToWide(url).c_str(), handler);
        handler->Release();
        mgr->Release();
        core2->Release();
        if (FAILED(hr)) wvRejectMsgAndUnpin(vm, futPin, "GetCookies call failed.");
    } else {
        if (mgr) mgr->Release();
        if (core2) core2->Release();
        wvRejectMsgAndUnpin(vm, futPin, "CookieManager is unavailable.");
    }
#else
    wvResolveAndUnpin(vm, futPin, zera_valArray(vm));
#endif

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

#ifdef _WIN32
    if (e->coreWebView) {
        ICoreWebView2_2* core2 = nullptr;
        ICoreWebView2CookieManager* mgr = nullptr;
        if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_2, reinterpret_cast<void**>(&core2))) &&
            core2 && SUCCEEDED(core2->get_CookieManager(&mgr)) && mgr) {
            ICoreWebView2Cookie* ck = nullptr;
            if (SUCCEEDED(mgr->CreateCookie(
                    wvUtf8ToWide(name).c_str(),
                    wvUtf8ToWide(value).c_str(),
                    wvUtf8ToWide(domain).c_str(),
                    wvUtf8ToWide(path).c_str(), &ck)) && ck) {
                ck->put_IsHttpOnly(wvMapBool(args[1], "httpOnly", false) ? TRUE : FALSE);
                ck->put_IsSecure(wvMapBool(args[1], "secure", false) ? TRUE : FALSE);
                mgr->AddOrUpdateCookie(ck);
                ck->Release();
            }
            mgr->Release();
        }
        if (core2) core2->Release();
    }
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinDeleteCookies(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "deleteCookies expects (window, name[, url]).");
    WinEntry* e = requireOpenWin(vm, args[0], "deleteCookies");
    if (!e) return false;
    std::string name, url;
    if (!wvExpectStrArg(vm, args[1], "deleteCookies(name)", name)) return false;
    if (argc >= 3 && zera_isString(args[2])) {
        wvExpectStrArg(vm, args[2], "deleteCookies(url)", url);
    }

#ifdef _WIN32
    if (e->coreWebView) {
        ICoreWebView2_2* core2 = nullptr;
        ICoreWebView2CookieManager* mgr = nullptr;
        if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_2, reinterpret_cast<void**>(&core2))) &&
            core2 && SUCCEEDED(core2->get_CookieManager(&mgr)) && mgr) {
            mgr->DeleteCookies(wvUtf8ToWide(name).c_str(),
                               url.empty() ? nullptr : wvUtf8ToWide(url).c_str());
            mgr->Release();
        }
        if (core2) core2->Release();
    }
#endif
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

    zeraValue fut = zera_newFuture(vm);
    zera_push(vm, fut);
    int futPin = wvPin(vm, fut);
    zera_pop(vm);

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

    zeraValue fut = zera_newFuture(vm);
    zera_push(vm, fut);
    int futPin = wvPin(vm, fut);
    zera_pop(vm);

    enqueueOrRunEval(e, std::move(js), futPin);
    *out = fut;
    return true;
}

static bool fnWinSetTrustedOrigins(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setTrustedOrigins expects (window, ArrayOrNull).");
    WinEntry* e = requireOpenWin(vm, args[0], "setTrustedOrigins");
    if (!e) return false;
    if (zera_isNull(args[1])) {
        e->trustedOriginsEnabled = false;
        e->trustedOrigins.clear();
    } else if (zera_isArray(args[1])) {
        e->trustedOriginsEnabled = true;
        e->trustedOrigins.clear();
        int n = zera_arrayLength(args[1]);
        for (int i = 0; i < n; i++) {
            zeraValue item = zera_arrayGet(args[1], i);
            if (!zera_isString(item)) {
                return zera_throwError(vm, ZERA_ERR_TYPE, "setTrustedOrigins entries must be strings.");
            }
            const char* s = zera_asCString(item);
            int len = zera_stringLength(item);
            e->trustedOrigins.emplace_back(s ? s : "", len > 0 ? static_cast<size_t>(len) : 0);
        }
    } else {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setTrustedOrigins expects an Array of URL patterns or Null.");
    }
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinSetAllowedUrls(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (argc < 2) return zera_throwError(vm, ZERA_ERR_TYPE, "setAllowedUrls expects (window, ArrayOrNull).");
    WinEntry* e = requireOpenWin(vm, args[0], "setAllowedUrls");
    if (!e) return false;
    if (zera_isNull(args[1])) {
        e->allowedUrls.clear();
    } else if (zera_isArray(args[1])) {
        e->allowedUrls.clear();
        int n = zera_arrayLength(args[1]);
        for (int i = 0; i < n; i++) {
            zeraValue item = zera_arrayGet(args[1], i);
            if (!zera_isString(item)) {
                return zera_throwError(vm, ZERA_ERR_TYPE, "setAllowedUrls entries must be strings.");
            }
            const char* s = zera_asCString(item);
            int len = zera_stringLength(item);
            e->allowedUrls.emplace_back(s ? s : "", len > 0 ? static_cast<size_t>(len) : 0);
        }
    } else {
        return zera_throwError(vm, ZERA_ERR_TYPE, "setAllowedUrls expects an Array of URL patterns or Null.");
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
    if      (ev == "ready")    slot = &e->onReadyPin;
    else if (ev == "load")     slot = &e->onLoadPin;
    else if (ev == "navigate") slot = &e->onNavigatePin;
    else if (ev == "title")    slot = &e->onTitlePin;
    else if (ev == "move")     slot = &e->onMovePin;
    else if (ev == "resize")   slot = &e->onResizePin;
    else if (ev == "focus")    slot = &e->onFocusPin;
    else if (ev == "blur")     slot = &e->onBlurPin;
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

static bool fnWinInfo(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "info");
    if (!e) return false;

    int cw = e->width, ch = e->height, px = 0, py = 0;
    bool vis = false, foc = false, minz = false, maxz = false;
    std::string title = e->title, url, pageTitle;
    double z = e->zoomFactor;

#ifdef _WIN32
    if (e->hwnd) {
        RECT cr{}, wr{};
        GetClientRect(e->hwnd, &cr);
        GetWindowRect(e->hwnd, &wr);
        cw = cr.right - cr.left;
        ch = cr.bottom - cr.top;
        px = wr.left;
        py = wr.top;
        vis  = (IsWindowVisible(e->hwnd) != FALSE);
        foc  = (GetForegroundWindow() == e->hwnd);
        minz = (IsIconic(e->hwnd) != FALSE);
        maxz = (IsZoomed(e->hwnd) != FALSE);
    }
    if (e->coreWebView) {
        LPWSTR u = nullptr, pt = nullptr;
        if (SUCCEEDED(e->coreWebView->get_Source(&u)) && u) {
            url = wvWideToUtf8(u);
            CoTaskMemFree(u);
        }
        if (SUCCEEDED(e->coreWebView->get_DocumentTitle(&pt)) && pt) {
            pageTitle = wvWideToUtf8(pt);
            CoTaskMemFree(pt);
        }
    }
    if (e->controller) e->controller->get_ZoomFactor(&z);
#elif defined(__linux__)
    if (GtkWindow* gw = getLinuxWindow(e)) {
        gtk_window_get_size(gw, &cw, &ch);
        gtk_window_get_position(gw, &px, &py);
        vis = (gtk_widget_get_visible(GTK_WIDGET(gw)) != FALSE);
        foc = (gtk_window_is_active(gw) != FALSE);
        if (GdkWindow* gdkw = gtk_widget_get_window(GTK_WIDGET(gw))) {
            GdkWindowState st = gdk_window_get_state(gdkw);
            minz = (st & GDK_WINDOW_STATE_ICONIFIED) != 0;
            maxz = (st & GDK_WINDOW_STATE_MAXIMIZED) != 0;
        }
    }
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        if (const gchar* u = webkit_web_view_get_uri(wv)) url = u;
        if (const gchar* t = webkit_web_view_get_title(wv)) pageTitle = t;
        z = webkit_web_view_get_zoom_level(wv);
    }
#else
    vis = e->visible;
#endif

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

bool wvPlatformTick() {
#ifdef __linux__
    int n = 0;
    while (n < 128 && gtk_events_pending()) {
        gtk_main_iteration_do(FALSE);
        n++;
    }
    return n > 0;
#elif defined(__APPLE__)
    CFRunLoopRunResult res = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.005, true);
    return res == kCFRunLoopRunHandledSource;
#else
    return false;
#endif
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

#ifdef _WIN32
    if (e->watchHandle != INVALID_HANDLE_VALUE) {
        FindCloseChangeNotification(e->watchHandle);
        e->watchHandle = INVALID_HANDLE_VALUE;
    }
    HANDLE h = FindFirstChangeNotificationW(
        wvUtf8ToWide(dir).c_str(), TRUE,
        FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE);
    if (h == INVALID_HANDLE_VALUE) {
        return zera_throwError(vm, ZERA_ERR_VALUE, "watchFolder(): failed to watch directory '%s'.", dir.c_str());
    }
    e->watchHandle = h;
    e->watchFolderPath = dir;
    e->watchLastMs = 0;
    wvReplacePin(vm, e->watchCallbackPin, cb);
#else
    (void)dir;
    wvReplacePin(vm, e->watchCallbackPin, cb);
#endif
    *out = ZERA_NULL_VAL;
    return true;
}

static bool fnWinUnwatchFolder(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    WinEntry* e = requireOpenWin(vm, args[0], "unwatchFolder");
    if (!e) return false;
#ifdef _WIN32
    if (e->watchHandle != INVALID_HANDLE_VALUE) {
        FindCloseChangeNotification(e->watchHandle);
        e->watchHandle = INVALID_HANDLE_VALUE;
    }
    e->watchFolderPath.clear();
#endif
    wvUnpin(vm, e->watchCallbackPin);
    *out = ZERA_NULL_VAL;
    return true;
}

#ifdef _WIN32
static bool detectWebView2Version(std::string& outVer) {
    const wchar_t* paths[2] = {
        L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}",
        L"SOFTWARE\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}"
    };
    HKEY roots[2] = { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER };
    for (HKEY root : roots) {
        for (const wchar_t* sub : paths) {
            HKEY hKey = nullptr;
            if (RegOpenKeyExW(root, sub, 0, KEY_READ, &hKey) == ERROR_SUCCESS && hKey) {
                wchar_t buf[128] = {};
                DWORD bytes = sizeof(buf);
                DWORD type = 0;
                if (RegQueryValueExW(hKey, L"pv", nullptr, &type,
                                     reinterpret_cast<LPBYTE>(buf), &bytes) == ERROR_SUCCESS &&
                    (type == REG_SZ || type == REG_EXPAND_SZ) && buf[0] != L'\0') {
                    std::wstring wv(buf);
                    std::string sv = wvWideToUtf8(wv);
                    RegCloseKey(hKey);
                    if (!sv.empty() && sv != "0.0.0.0") {
                        outVer = std::move(sv);
                        return true;
                    }
                } else {
                    RegCloseKey(hKey);
                }
            }
        }
    }
    return false;
}
#endif

static bool fnIsAvailable(zeraVM* vm, int /*argc*/, zeraValue* /*args*/, zeraValue* out) {
    (void)vm;
    bool avail = false;
#ifdef _WIN32
    std::string ver;
    avail = detectWebView2Version(ver);
#elif defined(__linux__)
    avail = (webkit_get_major_version() >= 2);
#elif defined(__APPLE__)
    avail = true;
#endif
    *out = zera_valBool(avail);
    return true;
}

static bool fnRuntimeInfo(zeraVM* vm, int /*argc*/, zeraValue* /*args*/, zeraValue* out) {
    bool avail = false;
    std::string rtVer;
    std::string engine = "unknown";
    std::string plat = "unknown";
#ifdef _WIN32
    plat = "windows";
    engine = "webview2";
    avail = detectWebView2Version(rtVer);
#elif defined(__linux__)
    plat = "linux";
    engine = "webkitgtk";
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%u.%u.%u",
                  webkit_get_major_version(), webkit_get_minor_version(), webkit_get_micro_version());
    rtVer = buf;
    avail = true;
#elif defined(__APPLE__)
    plat = "macos";
    engine = "wkwebview";
    rtVer = "system";
    avail = true;
#endif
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
    add("setRuntimeHelpers",    fnSetRuntimeHelpers,    2);
    add("winCreate",            fnWinCreate,            -1);
    add("winSetAsyncBindHelper",fnWinSetAsyncBindHelper,2);
    add("winReadyFuture",       fnWinReadyFuture,       1);
    add("winShow",              fnWinShow,              1);
    add("winHide",              fnWinHide,              1);
    add("winFocus",             fnWinFocus,             1);
    add("winClose",             fnWinClose,             1);
    add("winIsClosed",          fnWinIsClosed,          1);
    add("winIsVisible",         fnWinIsVisible,         1);
    add("winIsFocused",         fnWinIsFocused,         1);
    add("winGetTitle",          fnWinGetTitle,          1);
    add("winSetTitle",          fnWinSetTitle,          2);
    add("winGetSize",           fnWinGetSize,           1);
    add("winSetSize",           fnWinSetSize,           3);
    add("winSetMinSize",        fnWinSetMinSize,        3);
    add("winSetMaxSize",        fnWinSetMaxSize,        3);
    add("winGetPosition",       fnWinGetPosition,       1);
    add("winSetPosition",       fnWinSetPosition,       3);
    add("winCenter",            fnWinCenter,            1);
    add("winSetResizable",      fnWinSetResizable,      2);
    add("winMinimize",          fnWinMinimize,          1);
    add("winMaximize",          fnWinMaximize,          1);
    add("winRestore",           fnWinRestore,           1);
    add("winIsMinimized",       fnWinIsMinimized,       1);
    add("winIsMaximized",       fnWinIsMaximized,       1);
    add("winSetFullscreen",     fnWinSetFullscreen,     2);
    add("winIsFullscreen",      fnWinIsFullscreen,      1);
    add("winSetAlwaysOnTop",    fnWinSetAlwaysOnTop,    2);
    add("winIsAlwaysOnTop",     fnWinIsAlwaysOnTop,     1);
    add("winFlash",             fnWinFlash,             -1);
    add("winStartDrag",         fnWinStartDrag,         1);
    add("winScreen",            fnWinScreen,            1);
    add("winSetDarkMode",       fnWinSetDarkMode,       2);
    add("winSetOpacity",        fnWinSetOpacity,        2);
    add("winSetBackground",     fnWinSetBackground,     -1);
    add("winSetIcon",           fnWinSetIcon,           2);
    add("winSetHtml",           fnWinSetHtml,           2);
    add("winNavigate",          fnWinNavigate,          2);
    add("winServeFolder",       fnWinServeFolder,       3);
    add("winOnRequest",         fnWinOnRequest,         3);
    add("winReload",            fnWinReload,            1);
    add("winStop",              fnWinStop,              1);
    add("winBack",              fnWinBack,              1);
    add("winForward",           fnWinForward,           1);
    add("winCanGoBack",         fnWinCanGoBack,         1);
    add("winCanGoForward",      fnWinCanGoForward,      1);
    add("winUrl",               fnWinUrl,               1);
    add("winPageTitle",         fnWinPageTitle,         1);
    add("winZoom",              fnWinZoom,              1);
    add("winSetZoom",           fnWinSetZoom,           2);
    add("winSetUserAgent",      fnWinSetUserAgent,      2);
    add("winSetContextMenu",    fnWinSetContextMenu,    2);
    add("winSetDevTools",       fnWinSetDevTools,       2);
    add("winOpenDevTools",      fnWinOpenDevTools,      1);
    add("winClearCache",        fnWinClearCache,        1);
    add("winClearCookies",      fnWinClearCookies,      1);
    add("winPrintPage",         fnWinPrintPage,         1);
    add("winSetStatusBar",      fnWinSetStatusBar,      2);
    add("winSetAcceleratorKeys",fnWinSetAcceleratorKeys,2);
    add("winSetMuted",          fnWinSetMuted,          2);
    add("winIsMuted",           fnWinIsMuted,           1);
    add("winScreenshotAsync",   fnWinScreenshotAsync,   -1);
    add("winPrintToPdfAsync",   fnWinPrintToPdfAsync,  -1);
    add("winClearBrowsingDataAsync", fnWinClearBrowsingDataAsync, -1);
    add("winCookiesAsync",      fnWinCookiesAsync,      -1);
    add("winSetCookie",         fnWinSetCookie,         2);
    add("winDeleteCookies",     fnWinDeleteCookies,     -1);
    add("winLoadFile",          fnWinLoadFile,          2);
    add("winInjectCss",         fnWinInjectCss,         2);
    add("winWatchFolder",       fnWinWatchFolder,      -1);
    add("winUnwatchFolder",     fnWinUnwatchFolder,     1);
    add("winInfo",              fnWinInfo,              1);
    add("appWindowIds",         fnAppWindowIds,         0);
    add("isAvailable",          fnIsAvailable,          0);
    add("runtimeInfo",          fnRuntimeInfo,          0);
    add("winInitScript",        fnWinInitScript,        2);
    add("winExec",              fnWinExec,              2);
    add("winEvalAsync",         fnWinEvalAsync,         2);
    add("winBind",              fnWinBind,              3);
    add("winBindInternal",      fnWinBindInternal,      3);
    add("winUnbind",            fnWinUnbind,            2);
    add("winCallJsArgs",        fnWinCallJsArgs,        3);
    add("winCallJsAsyncArgs",   fnWinCallJsAsyncArgs,   3);
    add("winSetTrustedOrigins", fnWinSetTrustedOrigins, 2);
    add("winSetAllowedUrls",    fnWinSetAllowedUrls,    2);
    add("winSetBlockExternal",  fnWinSetBlockExternal,  2);
    add("winSetSafeErrors",     fnWinSetSafeErrors,     2);
    add("winResolveBind",       fnWinResolveBind,       4);
    add("winEmit",              fnWinEmit,              -1);
    add("winOnEvent",           fnWinOnEvent,           3);
    add("winRun",               fnWinRun,               1);
    add("winRunAsync",          fnWinRunAsync,          1);
    add("appRun",               fnAppRun,               0);
    add("appRunAsync",          fnAppRunAsync,          0);
    add("appQuit",              fnAppQuit,              0);
    add("version",              fnVersion,              0);
}

} // namespace zwv
