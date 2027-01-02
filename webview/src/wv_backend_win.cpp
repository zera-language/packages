#ifdef _WIN32

#include "wv_backend.h"
#include "wv_security.h"
#include "wv_win32_frameless.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <windowsx.h>
#include "vendor/WebView2.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <vector>

namespace zwv {

namespace {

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

static constexpr UINT_PTR kSubclassId = 0x5A575601u;

static void applyDarkMode(HWND hwnd, bool enabled) {
    if (!hwnd) return;
    BOOL val = enabled ? TRUE : FALSE;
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
            RECT rc{};
            GetWindowRect(hwnd, &rc);
            wvBackendNotifyMove(e, rc.left, rc.top);
            break;
        }
        case WM_SIZE: {
            int w = LOWORD(lParam);
            int h = HIWORD(lParam);
            e->width = w;
            e->height = h;
            if (wParam == SIZE_MAXIMIZED) {
                wvBackendNotifyWindowState(e, "maximize");
            } else if (wParam == SIZE_MINIMIZED) {
                wvBackendNotifyWindowState(e, "minimize");
            } else if (wParam == SIZE_RESTORED) {
                wvBackendNotifyWindowState(e, "restore");
            }
            if (wParam != SIZE_MINIMIZED) {
                wvBackendNotifyResize(e, w, h);
            }
            break;
        }
        case WM_SETFOCUS:
            wvBackendNotifyFocus(e, true);
            break;
        case WM_KILLFOCUS:
            wvBackendNotifyFocus(e, false);
            break;
        case WM_DROPFILES: {
            HDROP hDrop = reinterpret_cast<HDROP>(wParam);
            if (hDrop) {
                UINT count = DragQueryFileW(hDrop, 0xFFFFFFFFu, nullptr, 0);
                if (count > 0) {
                    std::vector<std::string> paths;
                    paths.reserve(count);
                    for (UINT i = 0; i < count; i++) {
                        UINT needed = DragQueryFileW(hDrop, i, nullptr, 0);
                        std::wstring buf(static_cast<size_t>(needed + 1), L'\0');
                        if (DragQueryFileW(hDrop, i, &buf[0], needed + 1) > 0) {
                            buf.resize(needed);
                            paths.push_back(wvWideToUtf8(buf));
                        }
                    }
                    wvBackendNotifyFileDrop(e, paths);
                }
                DragFinish(hDrop);
            }
            return 0;
        }
        case WM_CLOSE: {
            if (!wvBackendNotifyClose(e)) {
                return 0;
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
                    std::string sv = wvWideToUtf8(std::wstring(buf));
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

    // NavigationStarting
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2NavigationStartingEventHandler,
            ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs*>(
            IID_ICoreWebView2NavigationStartingEventHandler,
            [winId](ICoreWebView2* /*sender*/, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                if (!win || win->closed) return S_OK;

                LPWSTR uri = nullptr;
                std::string url;
                if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                    url = wvWideToUtf8(uri);
                    CoTaskMemFree(uri);
                }
                if (!wvBackendCheckNavigation(win, url)) {
                    args->put_Cancel(TRUE);
                }
                return S_OK;
            });
        core->add_NavigationStarting(h, &tok);
        h->Release();
        e->navStartingToken = tok.value;
    }

    // NavigationCompleted
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2NavigationCompletedEventHandler,
            ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*>(
            IID_ICoreWebView2NavigationCompletedEventHandler,
            [winId](ICoreWebView2* sender, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                if (!win || win->closed) return S_OK;
                BOOL ok = FALSE;
                args->get_IsSuccess(&ok);
                LPWSTR uri = nullptr;
                std::string url;
                if (sender && SUCCEEDED(sender->get_Source(&uri)) && uri) {
                    url = wvWideToUtf8(uri);
                    CoTaskMemFree(uri);
                }
                wvBackendNotifyLoad(win, url, ok != FALSE);
                return S_OK;
            });
        core->add_NavigationCompleted(h, &tok);
        h->Release();
        e->navCompletedToken = tok.value;
    }

    // DocumentTitleChanged
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2DocumentTitleChangedEventHandler,
            ICoreWebView2*, IUnknown*>(
            IID_ICoreWebView2DocumentTitleChangedEventHandler,
            [winId](ICoreWebView2* sender, IUnknown* /*args*/) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                if (!win || win->closed) return S_OK;
                LPWSTR wtitle = nullptr;
                std::string title;
                if (sender && SUCCEEDED(sender->get_DocumentTitle(&wtitle)) && wtitle) {
                    title = wvWideToUtf8(wtitle);
                    CoTaskMemFree(wtitle);
                }
                wvBackendNotifyTitle(win, title);
                return S_OK;
            });
        core->add_DocumentTitleChanged(h, &tok);
        h->Release();
        e->titleChangedToken = tok.value;
    }

    // WebResourceRequested (`onRequest`)
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2WebResourceRequestedEventHandler,
            ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs*>(
            IID_ICoreWebView2WebResourceRequestedEventHandler,
            [winId](ICoreWebView2* sender, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                if (!win || win->closed || win->requestRoutes.empty()) return S_OK;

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

                int status = 200;
                std::string rawHeaders, ctype, body;
                if (!wvBackendDispatchRequest(win, method, uri, status, rawHeaders, ctype, body)) {
                    return S_OK;
                }

                ICoreWebView2_2* core2 = nullptr;
                if (sender && SUCCEEDED(sender->QueryInterface(IID_ICoreWebView2_2,
                                                                reinterpret_cast<void**>(&core2))) && core2) {
                    ICoreWebView2Environment* env = nullptr;
                    if (SUCCEEDED(core2->get_Environment(&env)) && env) {
                        IStream* stream = SHCreateMemStream(
                            reinterpret_cast<const BYTE*>(body.data()),
                            static_cast<UINT>(body.size()));
                        std::wstring whdrs = wvUtf8ToWide(rawHeaders);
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
                return S_OK;
            });
        core->add_WebResourceRequested(h, &tok);
        h->Release();
        e->webResourceToken = tok.value;

        for (const auto& r : e->requestRoutes) {
            std::wstring wp = wvUtf8ToWide(r.pattern.empty() ? "*" : r.pattern);
            core->AddWebResourceRequestedFilter(wp.c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        }
    }

    // NewWindowRequested
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2NewWindowRequestedEventHandler,
            ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs*>(
            IID_ICoreWebView2NewWindowRequestedEventHandler,
            [winId](ICoreWebView2* sender, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                if (!win || win->closed) return S_OK;
                LPWSTR wUri = nullptr;
                std::string url;
                if (SUCCEEDED(args->get_Uri(&wUri)) && wUri) {
                    url = wvWideToUtf8(wUri);
                    CoTaskMemFree(wUri);
                }
                BOOL userInit = FALSE;
                args->get_IsUserInitiated(&userInit);
                std::string action = wvBackendNotifyNewWindow(win, url, userInit != FALSE);
                if (action == "cancel") {
                    args->put_Handled(TRUE);
                } else if (action == "navigate" && sender && !url.empty()) {
                    args->put_Handled(TRUE);
                    sender->Navigate(wvUtf8ToWide(url).c_str());
                }
                return S_OK;
            });
        core->add_NewWindowRequested(h, &tok);
        h->Release();
        e->newWindowToken = tok.value;
    }

    // PermissionRequested
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2PermissionRequestedEventHandler,
            ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs*>(
            IID_ICoreWebView2PermissionRequestedEventHandler,
            [winId](ICoreWebView2* /*sender*/, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                if (!win || win->closed) return S_OK;
                LPWSTR wUri = nullptr;
                std::string url;
                if (SUCCEEDED(args->get_Uri(&wUri)) && wUri) {
                    url = wvWideToUtf8(wUri);
                    CoTaskMemFree(wUri);
                }
                COREWEBVIEW2_PERMISSION_KIND kind = COREWEBVIEW2_PERMISSION_KIND_UNKNOWN_PERMISSION;
                args->get_PermissionKind(&kind);
                BOOL userInit = FALSE;
                args->get_IsUserInitiated(&userInit);
                int decision = wvBackendCheckPermission(win, url, permissionKindToStr(kind), userInit != FALSE);
                if (decision == 1) args->put_State(COREWEBVIEW2_PERMISSION_STATE_ALLOW);
                else if (decision == 0) args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
                return S_OK;
            });
        core->add_PermissionRequested(h, &tok);
        h->Release();
        e->permissionToken = tok.value;
    }

    // DownloadStarting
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
                        if (SUCCEEDED(op->get_Uri(&wUrl)) && wUrl) { url = wvWideToUtf8(wUrl); CoTaskMemFree(wUrl); }
                        if (SUCCEEDED(op->get_MimeType(&wMime)) && wMime) { mime = wvWideToUtf8(wMime); CoTaskMemFree(wMime); }
                        if (SUCCEEDED(op->get_ContentDisposition(&wDisp)) && wDisp) { disp = wvWideToUtf8(wDisp); CoTaskMemFree(wDisp); }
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
                        if (wvMapBool(res, "cancel", false)) args->put_Cancel(TRUE);
                        std::string newPath = wvMapStr(res, "path", "");
                        if (!newPath.empty()) args->put_ResultFilePath(wvUtf8ToWide(newPath).c_str());
                        if (wvMapBool(res, "handled", false)) args->put_Handled(TRUE);
                    }
                    return S_OK;
                });
            core4->add_DownloadStarting(h, &tok);
            h->Release();
            e->downloadToken = tok.value;
            core4->Release();
        }
    }

    // WebMessageReceived -> OS-backed file drops (`__zeraDrop`) strictly from main frame when isolated.
    {
        EventRegistrationToken tok{};
        auto* h = makeW2Callback<
            ICoreWebView2WebMessageReceivedEventHandler,
            ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*>(
            IID_ICoreWebView2WebMessageReceivedEventHandler,
            [winId](ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                WinEntry* win = wvFindWindow(winId);
                if (!win || win->closed || win->onFileDropPin < 0) return S_OK;

                if (!win->allowSubframeIpc && sender) {
                    LPWSTR wMsgSrc = nullptr, wTopSrc = nullptr;
                    std::string msgSrc, topSrc;
                    if (SUCCEEDED(args->get_Source(&wMsgSrc)) && wMsgSrc) {
                        msgSrc = wvWideToUtf8(wMsgSrc);
                        CoTaskMemFree(wMsgSrc);
                    }
                    if (SUCCEEDED(sender->get_Source(&wTopSrc)) && wTopSrc) {
                        topSrc = wvWideToUtf8(wTopSrc);
                        CoTaskMemFree(wTopSrc);
                    }
                    if (!msgSrc.empty() && !topSrc.empty() && msgSrc != topSrc) {
                        return S_OK;
                    }
                }

                LPWSTR wMsg = nullptr;
                std::string msg;
                if (SUCCEEDED(args->TryGetWebMessageAsString(&wMsg)) && wMsg) {
                    msg = wvWideToUtf8(wMsg);
                    CoTaskMemFree(wMsg);
                }
                if (msg != "__zeraDrop") return S_OK;

                ICoreWebView2WebMessageReceivedEventArgs2* args2 = nullptr;
                if (FAILED(args->QueryInterface(IID_ICoreWebView2WebMessageReceivedEventArgs2,
                                                reinterpret_cast<void**>(&args2))) || !args2) {
                    return S_OK;
                }
                ICoreWebView2ObjectCollectionView* objs = nullptr;
                if (SUCCEEDED(args2->get_AdditionalObjects(&objs)) && objs) {
                    UINT32 cnt = 0;
                    objs->get_Count(&cnt);
                    if (cnt > 0) {
                        std::vector<std::string> paths;
                        paths.reserve(cnt);
                        for (UINT32 i = 0; i < cnt; i++) {
                            IUnknown* item = nullptr;
                            if (SUCCEEDED(objs->GetValueAtIndex(i, &item)) && item) {
                                ICoreWebView2File* f = nullptr;
                                if (SUCCEEDED(item->QueryInterface(IID_ICoreWebView2File,
                                                                   reinterpret_cast<void**>(&f))) && f) {
                                    LPWSTR wp = nullptr;
                                    if (SUCCEEDED(f->get_Path(&wp)) && wp) {
                                        paths.push_back(wvWideToUtf8(wp));
                                        CoTaskMemFree(wp);
                                    }
                                    f->Release();
                                }
                                item->Release();
                            }
                        }
                        wvBackendNotifyFileDrop(win, paths);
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

    wvBackendApplySettings(e);

    for (const auto& fm : e->folderMappings) {
        wvBackendServeFolder(e, fm.host, fm.folder);
    }

    wvBackendMarkReadyAndDrain(e);
}

} // namespace

// ---------- UserDataEnvGuard ----------

UserDataEnvGuard::UserDataEnvGuard(const std::string& userDataFolder) {
    if (userDataFolder.empty()) return;
    DWORD need = GetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", nullptr, 0);
    if (need > 0) {
        hadPrev = true;
        prevVal.resize(need, L'\0');
        GetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", &prevVal[0], need);
    }
    SetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", wvUtf8ToWide(userDataFolder).c_str());
    modified = true;
}

UserDataEnvGuard::~UserDataEnvGuard() {
    if (!modified) return;
    SetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", hadPrev ? prevVal.c_str() : nullptr);
}

// ---------- Platform Backend Interface Implementation ----------

void wvBackendInitWindow(WinEntry* entry, zeraValue opts, int /*minW*/, int /*minH*/,
                         int /*maxW*/, int /*maxH*/, bool frameless, bool resizable,
                         bool darkMode, bool alwaysOnTop, bool fullscreen, bool visible) {
    HWND hwnd = static_cast<HWND>(webview_get_window(entry->wv));
    entry->hwnd = hwnd;
    if (!hwnd) return;

    rt().hwndToWinId[hwnd] = entry->id;
    entry->subclassInstalled =
        (SetWindowSubclass(hwnd, wvSubclassProc, kSubclassId, static_cast<DWORD_PTR>(entry->id)) == TRUE);
    DragAcceptFiles(hwnd, TRUE);

    if (frameless || !resizable) syncWindowFrameStyle(hwnd, frameless, resizable);
    if (frameless) wvBackendSetSize(entry, entry->width, entry->height);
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
        wvBackendSetOpacity(entry, std::max(0.0, std::min(1.0, opacity)));
    }
    if (fullscreen) {
        applyFullscreen(entry, true);
    }
    ShowWindow(hwnd, visible ? SW_SHOW : SW_HIDE);
}

void wvBackendAttachReady(WinEntry* e) {
    attachWebView2Events(e);
}

void wvBackendCleanupWindow(WinEntry* e) {
    if (e->coreWebView) {
        if (e->navStartingToken) {
            e->coreWebView->remove_NavigationStarting(EventRegistrationToken{ e->navStartingToken });
            e->navStartingToken = 0;
        }
        if (e->navCompletedToken) {
            e->coreWebView->remove_NavigationCompleted(EventRegistrationToken{ e->navCompletedToken });
            e->navCompletedToken = 0;
        }
        if (e->titleChangedToken) {
            e->coreWebView->remove_DocumentTitleChanged(EventRegistrationToken{ e->titleChangedToken });
            e->titleChangedToken = 0;
        }
        if (e->webResourceToken) {
            e->coreWebView->remove_WebResourceRequested(EventRegistrationToken{ e->webResourceToken });
            e->webResourceToken = 0;
        }
        if (e->newWindowToken) {
            e->coreWebView->remove_NewWindowRequested(EventRegistrationToken{ e->newWindowToken });
            e->newWindowToken = 0;
        }
        if (e->permissionToken) {
            e->coreWebView->remove_PermissionRequested(EventRegistrationToken{ e->permissionToken });
            e->permissionToken = 0;
        }
        if (e->downloadToken) {
            ICoreWebView2_4* core4 = nullptr;
            if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_4,
                                                         reinterpret_cast<void**>(&core4))) && core4) {
                core4->remove_DownloadStarting(EventRegistrationToken{ e->downloadToken });
                core4->Release();
            }
            e->downloadToken = 0;
        }
        if (e->webMessageToken) {
            e->coreWebView->remove_WebMessageReceived(EventRegistrationToken{ e->webMessageToken });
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
    wvBackendUnwatchFolder(e);
}

void wvBackendExecuteScriptAsync(WinEntry* e, const std::string& js, int futurePin) {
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

std::string wvBackendGetUrl(WinEntry* e) {
    std::string url;
    if (e && e->coreWebView) {
        LPWSTR u = nullptr;
        if (SUCCEEDED(e->coreWebView->get_Source(&u)) && u) {
            url = wvWideToUtf8(u);
            CoTaskMemFree(u);
        }
    }
    return url;
}

std::string wvBackendGetPageTitle(WinEntry* e) {
    std::string t;
    if (e && e->coreWebView) {
        LPWSTR w = nullptr;
        if (SUCCEEDED(e->coreWebView->get_DocumentTitle(&w)) && w) {
            t = wvWideToUtf8(w);
            CoTaskMemFree(w);
        }
    }
    return t;
}

std::string wvBackendGetTitle(WinEntry* e) {
    if (e && e->hwnd) {
        int len = GetWindowTextLengthW(e->hwnd);
        if (len >= 0) {
            std::wstring buf(static_cast<size_t>(len + 1), L'\0');
            GetWindowTextW(e->hwnd, &buf[0], len + 1);
            buf.resize(static_cast<size_t>(len));
            e->title = wvWideToUtf8(buf);
        }
    }
    return e ? e->title : "";
}

void wvBackendShow(WinEntry* e) {
    if (e && e->hwnd) { ShowWindow(e->hwnd, SW_SHOW); e->visible = true; }
}
void wvBackendHide(WinEntry* e) {
    if (e && e->hwnd) { ShowWindow(e->hwnd, SW_HIDE); e->visible = false; }
}
void wvBackendFocus(WinEntry* e) {
    if (e && e->hwnd) {
        if (IsIconic(e->hwnd)) ShowWindow(e->hwnd, SW_RESTORE);
        ShowWindow(e->hwnd, SW_SHOW);
        SetForegroundWindow(e->hwnd);
        SetFocus(e->hwnd);
    }
}
bool wvBackendIsVisible(WinEntry* e) {
    return (e && e->hwnd) ? (IsWindowVisible(e->hwnd) != FALSE) : false;
}
bool wvBackendIsFocused(WinEntry* e) {
    return (e && e->hwnd) ? (GetForegroundWindow() == e->hwnd) : false;
}
void wvBackendGetSize(WinEntry* e, int& outW, int& outH) {
    outW = e->width;
    outH = e->height;
    if (e->hwnd) {
        RECT r{};
        GetClientRect(e->hwnd, &r);
        outW = r.right - r.left;
        outH = r.bottom - r.top;
    }
}
void wvBackendSetSize(WinEntry* e, int w, int h) {
    if (!e || !e->wv) return;
    if (e->frameless && e->hwnd && !e->fullscreen) {
        // WM_NCCALCSIZE removes non-client chrome on frameless windows, so outer == client rect.
        SetWindowPos(e->hwnd, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        webview_set_size(e->wv, w, h, e->resizable ? WEBVIEW_HINT_NONE : WEBVIEW_HINT_FIXED);
    }
}
void wvBackendSetMinMaxSize(WinEntry* /*e*/) {}
void wvBackendGetPosition(WinEntry* e, int& outX, int& outY) {
    outX = 0; outY = 0;
    if (e->hwnd) {
        RECT r{};
        GetWindowRect(e->hwnd, &r);
        outX = r.left;
        outY = r.top;
    }
}
void wvBackendSetPosition(WinEntry* e, int x, int y) {
    if (e->hwnd) {
        SetWindowPos(e->hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}
void wvBackendCenter(WinEntry* e) { centerOnScreen(e->hwnd); }
void wvBackendSetResizable(WinEntry* e) { syncWindowFrameStyle(e->hwnd, e->frameless, e->resizable); }
void wvBackendMinimize(WinEntry* e) { if (e->hwnd) ShowWindow(e->hwnd, SW_MINIMIZE); }
void wvBackendMaximize(WinEntry* e) { if (e->hwnd) ShowWindow(e->hwnd, SW_MAXIMIZE); }
void wvBackendRestore(WinEntry* e)  { if (e->hwnd) ShowWindow(e->hwnd, SW_RESTORE); }
bool wvBackendIsMinimized(WinEntry* e) { return e->hwnd && IsIconic(e->hwnd) != FALSE; }
bool wvBackendIsMaximized(WinEntry* e) { return e->hwnd && IsZoomed(e->hwnd) != FALSE; }
void wvBackendSetFullscreen(WinEntry* e, bool fs) { applyFullscreen(e, fs); }
void wvBackendSetAlwaysOnTop(WinEntry* e) { applyAlwaysOnTop(e->hwnd, e->alwaysOnTop); }
void wvBackendFlash(WinEntry* e, bool active) {
    if (!e->hwnd) return;
    FLASHWINFO fw{};
    fw.cbSize = sizeof(fw);
    fw.hwnd = e->hwnd;
    fw.dwFlags = active ? (FLASHW_TRAY | FLASHW_TIMERNOFG) : FLASHW_STOP;
    fw.uCount = active ? 3 : 0;
    FlashWindowEx(&fw);
}
void wvBackendStartDrag(WinEntry* e) {
    if (!e || !e->hwnd || e->fullscreen || IsZoomed(e->hwnd)) return;
    ReleaseCapture();
    POINT pt{};
    GetCursorPos(&pt);
    // SC_MOVE | HTCAPTION initiates Win32 window dragging reliably even from WebView2 child HWNDs.
    PostMessageW(e->hwnd, WM_SYSCOMMAND, static_cast<WPARAM>(SC_MOVE | 0x0002), MAKELPARAM(pt.x, pt.y));
}
void wvBackendScreen(WinEntry* e, int& sw, int& sh, int& ww, int& wh) {
    sw = GetSystemMetrics(SM_CXSCREEN);
    sh = GetSystemMetrics(SM_CYSCREEN);
    ww = sw; wh = sh;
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
}
void wvBackendSetDarkMode(WinEntry* e) { applyDarkMode(e->hwnd, e->darkMode); }
void wvBackendSetOpacity(WinEntry* e, double alpha) {
    if (!e->hwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(e->hwnd, GWL_EXSTYLE);
    SetWindowLongPtrW(e->hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
    SetLayeredWindowAttributes(e->hwnd, 0, static_cast<BYTE>(alpha * 255.0), LWA_ALPHA);
}
bool wvBackendSetIcon(WinEntry* e, const std::string& path, std::string& errOut) {
    if (!e->hwnd) return true;
    std::wstring wp = wvUtf8ToWide(path);
    HICON hIcon = static_cast<HICON>(LoadImageW(nullptr, wp.c_str(), IMAGE_ICON, 0, 0,
                                               LR_LOADFROMFILE | LR_DEFAULTSIZE));
    if (!hIcon) {
        errOut = "Failed to load .ico icon: " + path;
        return false;
    }
    if (e->customIcon) DestroyIcon(e->customIcon);
    e->customIcon = hIcon;
    SendMessageW(e->hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hIcon));
    SendMessageW(e->hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hIcon));
    return true;
}

void wvBackendServeFolder(WinEntry* e, const std::string& host, const std::string& dir) {
    if (!e->coreWebView) return;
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
void wvBackendAddRequestFilter(WinEntry* e, const std::string& pattern) {
    if (e->coreWebView) {
        std::wstring wp = wvUtf8ToWide(pattern.empty() ? "*" : pattern);
        e->coreWebView->AddWebResourceRequestedFilter(wp.c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    }
}
void wvBackendReload(WinEntry* e) {
    if (e->coreWebView) e->coreWebView->Reload();
    else webview_eval(e->wv, "location.reload();");
}
void wvBackendStop(WinEntry* e)    { if (e->coreWebView) e->coreWebView->Stop(); }
void wvBackendBack(WinEntry* e)    { if (e->coreWebView) e->coreWebView->GoBack(); }
void wvBackendForward(WinEntry* e) { if (e->coreWebView) e->coreWebView->GoForward(); }
bool wvBackendCanGoBack(WinEntry* e) {
    BOOL b = FALSE;
    if (e->coreWebView && SUCCEEDED(e->coreWebView->get_CanGoBack(&b))) return b != FALSE;
    return false;
}
bool wvBackendCanGoForward(WinEntry* e) {
    BOOL b = FALSE;
    if (e->coreWebView && SUCCEEDED(e->coreWebView->get_CanGoForward(&b))) return b != FALSE;
    return false;
}
double wvBackendGetZoom(WinEntry* e) {
    double z = e->zoomFactor;
    if (e->controller) e->controller->get_ZoomFactor(&z);
    return z;
}
void wvBackendSetZoom(WinEntry* e) {
    if (e->controller) e->controller->put_ZoomFactor(e->zoomFactor);
}
void wvBackendApplySettings(WinEntry* e) {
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
                s2->put_UserAgent(wvUtf8ToWide(e->userAgent).c_str());
                s2->Release();
            }
        }
        ICoreWebView2Settings3* s3 = nullptr;
        if (SUCCEEDED(settings->QueryInterface(IID_ICoreWebView2Settings3,
                                               reinterpret_cast<void**>(&s3))) && s3) {
            s3->put_AreBrowserAcceleratorKeysEnabled(e->acceleratorKeysEnabled ? TRUE : FALSE);
            s3->Release();
        }
        ICoreWebView2Settings9* s9 = nullptr;
        if (SUCCEEDED(settings->QueryInterface(IID_ICoreWebView2Settings9,
                                               reinterpret_cast<void**>(&s9))) && s9) {
            s9->put_IsNonClientRegionSupportEnabled(e->frameless ? TRUE : FALSE);
            s9->Release();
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
                c2->put_DefaultBackgroundColor(COREWEBVIEW2_COLOR{ e->bgA, e->bgR, e->bgG, e->bgB });
                c2->Release();
            }
        }
    }
}
void wvBackendOpenDevTools(WinEntry* e) {
    if (e->coreWebView) e->coreWebView->OpenDevToolsWindow();
}
void wvBackendClearCache(WinEntry* e) {
    if (e->coreWebView) {
        std::wstring js = L"if (window.caches) { caches.keys().then(ks => ks.forEach(k => caches.delete(k))); }";
        e->coreWebView->ExecuteScript(js.c_str(), nullptr);
    }
}
void wvBackendClearCookies(WinEntry* e) {
    if (!e->coreWebView) return;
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
bool wvBackendIsMuted(WinEntry* e) {
    bool res = e->muted;
    if (e->coreWebView) {
        ICoreWebView2_8* core8 = nullptr;
        if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_8,
                                                     reinterpret_cast<void**>(&core8))) && core8) {
            BOOL m = FALSE;
            if (SUCCEEDED(core8->get_IsMuted(&m))) res = (m != FALSE);
            core8->Release();
        }
    }
    return res;
}

void wvBackendScreenshotAsync(WinEntry* e, const std::string& path, const std::string& fmt, int futPin) {
    if (!e->coreWebView) {
        wvRejectMsgAndUnpin(rt().vm, futPin, "WebView2 is not ready yet; await win.ready() first.");
        return;
    }
    std::wstring wp = wvUtf8ToWide(path);
    wchar_t absBuf[2048] = {};
    DWORD absLen = GetFullPathNameW(wp.c_str(), static_cast<DWORD>(sizeof(absBuf) / sizeof(absBuf[0])), absBuf, nullptr);
    std::wstring absPath = (absLen > 0 && absLen < 2048) ? std::wstring(absBuf, absLen) : wp;

    IStream* fileStream = nullptr;
    HRESULT hr = SHCreateStreamOnFileEx(
        absPath.c_str(), STGM_CREATE | STGM_WRITE | STGM_SHARE_DENY_WRITE,
        FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &fileStream);
    if (FAILED(hr) || !fileStream) {
        wvRejectMsgAndUnpin(rt().vm, futPin, "Failed to open screenshot output file.");
        return;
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
        wvRejectMsgAndUnpin(rt().vm, futPin, "CapturePreview call failed.");
    }
}

void wvBackendPrintToPdfAsync(WinEntry* e, const std::string& path, zeraValue opts, int futPin) {
    if (!e->coreWebView) {
        wvRejectMsgAndUnpin(rt().vm, futPin, "WebView2 is not ready yet; await win.ready() first.");
        return;
    }
    ICoreWebView2_7* core7 = nullptr;
    if (FAILED(e->coreWebView->QueryInterface(IID_ICoreWebView2_7,
                                              reinterpret_cast<void**>(&core7))) || !core7) {
        wvRejectMsgAndUnpin(rt().vm, futPin, "PrintToPdf is unavailable on this WebView2 runtime.");
        return;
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
        wvRejectMsgAndUnpin(rt().vm, futPin, "PrintToPdf call failed.");
    }
}

void wvBackendClearBrowsingDataAsync(WinEntry* e, const std::string& kind, int futPin) {
    if (!e->coreWebView) {
        wvRejectMsgAndUnpin(rt().vm, futPin, "WebView2 is not ready yet; await win.ready() first.");
        return;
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
        if (FAILED(hr)) wvRejectMsgAndUnpin(rt().vm, futPin, "ClearBrowsingData call failed.");
    } else {
        if (prof2) prof2->Release();
        if (prof) prof->Release();
        if (core13) core13->Release();
        wvResolveAndUnpin(rt().vm, futPin, zera_valBool(false));
    }
}

void wvBackendCookiesAsync(WinEntry* e, const std::string& url, int futPin) {
    if (!e->coreWebView) {
        wvRejectMsgAndUnpin(rt().vm, futPin, "WebView2 is not ready yet; await win.ready() first.");
        return;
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
                    zera_pop(v);
                    ck->Release();
                }
                wvResolveAndUnpin(v, pin, arr);
                zera_pop(v);
                return S_OK;
            });
        HRESULT hr = mgr->GetCookies(url.empty() ? nullptr : wvUtf8ToWide(url).c_str(), handler);
        handler->Release();
        mgr->Release();
        core2->Release();
        if (FAILED(hr)) wvRejectMsgAndUnpin(rt().vm, futPin, "GetCookies call failed.");
    } else {
        if (mgr) mgr->Release();
        if (core2) core2->Release();
        wvRejectMsgAndUnpin(rt().vm, futPin, "CookieManager is unavailable.");
    }
}

void wvBackendSetCookie(WinEntry* e, const std::string& name, const std::string& value,
                        const std::string& domain, const std::string& path,
                        bool httpOnly, bool secure) {
    if (!e->coreWebView) return;
    ICoreWebView2_2* core2 = nullptr;
    ICoreWebView2CookieManager* mgr = nullptr;
    if (SUCCEEDED(e->coreWebView->QueryInterface(IID_ICoreWebView2_2, reinterpret_cast<void**>(&core2))) &&
        core2 && SUCCEEDED(core2->get_CookieManager(&mgr)) && mgr) {
        ICoreWebView2Cookie* ck = nullptr;
        if (SUCCEEDED(mgr->CreateCookie(
                wvUtf8ToWide(name).c_str(), wvUtf8ToWide(value).c_str(),
                wvUtf8ToWide(domain).c_str(), wvUtf8ToWide(path).c_str(), &ck)) && ck) {
            ck->put_IsHttpOnly(httpOnly ? TRUE : FALSE);
            ck->put_IsSecure(secure ? TRUE : FALSE);
            mgr->AddOrUpdateCookie(ck);
            ck->Release();
        }
        mgr->Release();
    }
    if (core2) core2->Release();
}

void wvBackendDeleteCookies(WinEntry* e, const std::string& name, const std::string& url) {
    if (!e->coreWebView) return;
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

bool wvBackendWatchFolder(WinEntry* e, const std::string& dir, std::string& errOut) {
    wvBackendUnwatchFolder(e);
    HANDLE h = FindFirstChangeNotificationW(
        wvUtf8ToWide(dir).c_str(), TRUE,
        FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE);
    if (h == INVALID_HANDLE_VALUE) {
        errOut = "watchFolder(): failed to watch directory '" + dir + "'.";
        return false;
    }
    e->watchHandle = h;
    e->watchFolderPath = dir;
    e->watchLastMs = 0;
    return true;
}

void wvBackendUnwatchFolder(WinEntry* e) {
    if (e->watchHandle != INVALID_HANDLE_VALUE) {
        FindCloseChangeNotification(e->watchHandle);
        e->watchHandle = INVALID_HANDLE_VALUE;
    }
    e->watchFolderPath.clear();
}

bool wvBackendPollWatchers() {
    bool didWork = false;
    ULONGLONG nowTick = GetTickCount64();
    for (auto& kv : rt().windows) {
        WinEntry* win = kv.second.get();
        if (!win || win->closed || win->watchHandle == INVALID_HANDLE_VALUE) continue;
        if (WaitForSingleObject(win->watchHandle, 0) == WAIT_OBJECT_0) {
            FindNextChangeNotification(win->watchHandle);
            if (win->watchLastMs == 0 || nowTick - win->watchLastMs >= 80) {
                win->watchLastMs = nowTick;
                didWork = true;
                wvBackendNotifyWatchTrigger(win);
            }
        }
    }
    return didWork;
}

bool wvPlatformTick() {
    return false;
}

bool wvBackendIsAvailable() {
    std::string ver;
    return detectWebView2Version(ver);
}

void wvBackendRuntimeInfo(bool& avail, std::string& rtVer, std::string& engine, std::string& plat) {
    plat = "windows";
    engine = "webview2";
    avail = detectWebView2Version(rtVer);
}

} // namespace zwv

#endif // _WIN32
