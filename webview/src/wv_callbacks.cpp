#include "wv_common.h"

#ifdef _WIN32

struct WvDispatchStrData {
    int winId;
    bool isLoad;
    std::string text;
};

struct WvDispatchNum2Data {
    int winId;
    int pinSelect; // 0 = move, 1 = resize
    double a;
    double b;
};

static WvWindowContext* wv_lookupLiveContext(int winId) {
    std::lock_guard<std::mutex> lock(g_wvCtxMutex);
    auto it = g_wvContexts.find(winId);
    if (it == g_wvContexts.end() || it->second == NULL ||
        it->second->destroyed || it->second->wv == NULL) {
        return NULL;
    }
    return it->second;
}

static void wv_dispatchInvoke0(webview_t w, void* arg) {
    (void)w;
    intptr_t packed = (intptr_t)arg;
    int winId = (int)(packed >> 8);
    int kind = (int)(packed & 0xFF);
    WvWindowContext* ctx = wv_lookupLiveContext(winId);
    if (ctx == NULL) return;
    int pin = -1;
    switch (kind) {
        case 1: pin = ctx->closePin; break;
        case 2: pin = ctx->focusPin; break;
        case 3: pin = ctx->blurPin; break;
        case 4: pin = ctx->maximizePin; break;
        case 5: pin = ctx->minimizePin; break;
        case 6: pin = ctx->restorePin; break;
        default: break;
    }
    if (pin >= 0) wv_invoke0(ctx, pin);
}

static void wv_dispatchInvoke2(webview_t w, void* arg) {
    (void)w;
    WvDispatchNum2Data* d = (WvDispatchNum2Data*)arg;
    WvWindowContext* ctx = wv_lookupLiveContext(d->winId);
    if (ctx != NULL) {
        int pin = d->pinSelect == 0 ? ctx->movePin : ctx->resizePin;
        wv_invoke2Num(ctx, pin, d->a, d->b);
    }
    delete d;
}

static void wv_dispatchTerminate(webview_t w, void* arg) {
    (void)w;
    int winId = (int)(intptr_t)arg;
    WvWindowContext* ctx = wv_lookupLiveContext(winId);
    if (ctx != NULL && ctx->wv != NULL) webview_terminate(ctx->wv);
}

static void wv_dispatchStr(webview_t w, void* arg) {
    (void)w;
    WvDispatchStrData* d = (WvDispatchStrData*)arg;
    WvWindowContext* ctx = wv_lookupLiveContext(d->winId);
    if (ctx != NULL) {
        int pin = d->isLoad ? ctx->loadPin : ctx->navigatePin;
        wv_invokeStr(ctx, pin, d->text.c_str());
    }
    delete d;
}

class WvNavCompletedHandler final : public ICoreWebView2NavigationCompletedEventHandler {
    int m_winId;
    LONG m_ref = 1;
public:
    explicit WvNavCompletedHandler(int winId) : m_winId(winId) {}
    virtual ~WvNavCompletedHandler() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&m_ref); }
    ULONG STDMETHODCALLTYPE Release() override {
        LONG r = InterlockedDecrement(&m_ref);
        if (r == 0) delete this;
        return (ULONG)r;
    }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender,
                                     ICoreWebView2NavigationCompletedEventArgs* args) override {
        if (sender == NULL || args == NULL) return S_OK;
        BOOL ok = FALSE;
        if (FAILED(args->get_IsSuccess(&ok)) || !ok) return S_OK;
        PWSTR source = NULL;
        if (FAILED(sender->get_Source(&source))) return S_OK;
        std::wstring src = source ? source : L"";
        if (source) CoTaskMemFree(source);
        if (src.empty() || src.rfind(L"about:", 0) == 0) return S_OK;

        WvWindowContext* ctx = wv_lookupLiveContext(m_winId);
        if (ctx == NULL || ctx->loadPin < 0) return S_OK;
        auto* payload = new WvDispatchStrData{ m_winId, true, wv_wideToUtf8(src.c_str()) };
        webview_dispatch(ctx->wv, wv_dispatchStr, payload);
        return S_OK;
    }
};

void wv_attachNavCompleted(WvWindowContext* ctx) {
    if (ctx == NULL || ctx->navEventHandler != NULL || ctx->wv == NULL) return;
    auto* ctrl = (ICoreWebView2Controller*)webview_get_native_handle(
        ctx->wv, WEBVIEW_NATIVE_HANDLE_KIND_BROWSER_CONTROLLER);
    if (ctrl == NULL) return;
    ICoreWebView2* wv2 = NULL;
    if (FAILED(ctrl->get_CoreWebView2(&wv2)) || wv2 == NULL) return;
    auto* handler = new WvNavCompletedHandler(ctx->id);
    EventRegistrationToken token{};
    if (SUCCEEDED(wv2->add_NavigationCompleted(handler, &token))) {
        ctx->navCompletedToken = token;
        ctx->navEventHandler = handler;
    } else {
        handler->Release();
    }
    wv2->Release();
}

void wv_detachNavCompleted(WvWindowContext* ctx) {
    if (ctx == NULL || ctx->navEventHandler == NULL) return;
    if (ctx->wv != NULL) {
        auto* ctrl = (ICoreWebView2Controller*)webview_get_native_handle(
            ctx->wv, WEBVIEW_NATIVE_HANDLE_KIND_BROWSER_CONTROLLER);
        if (ctrl != NULL) {
            ICoreWebView2* wv2 = NULL;
            if (SUCCEEDED(ctrl->get_CoreWebView2(&wv2)) && wv2 != NULL) {
                wv2->remove_NavigationCompleted(ctx->navCompletedToken);
                wv2->Release();
            }
        }
    }
    ((WvNavCompletedHandler*)ctx->navEventHandler)->Release();
    ctx->navEventHandler = NULL;
}

static LRESULT CALLBACK wv_wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    WvWindowContext* ctx = NULL;
    {
        std::lock_guard<std::mutex> lock(g_wvCtxMutex);
        for (auto& kv : g_wvContexts) {
            if (kv.second != NULL && kv.second->wv != NULL &&
                wv_getHwnd(kv.second->wv) == hwnd) {
                ctx = kv.second;
                break;
            }
        }
    }
    if (ctx == NULL) return DefWindowProcW(hwnd, msg, wParam, lParam);

    intptr_t idBase = ((intptr_t)ctx->id) << 8;
    switch (msg) {
        case WM_CLOSE:
            if (ctx->closePin >= 0) {
                webview_dispatch(ctx->wv, wv_dispatchInvoke0, (void*)(idBase | 1));
            } else {
                webview_dispatch(ctx->wv, wv_dispatchTerminate, (void*)(intptr_t)ctx->id);
            }
            return 0;

        case WM_MOVE:
            webview_dispatch(ctx->wv, wv_dispatchInvoke2,
                             new WvDispatchNum2Data{ ctx->id, 0,
                                 (double)(short)LOWORD(lParam), (double)(short)HIWORD(lParam) });
            break;

        case WM_SIZE:
            if (wParam == SIZE_MAXIMIZED && ctx->lastSizeType != SIZE_MAXIMIZED) {
                ctx->lastSizeType = SIZE_MAXIMIZED;
                webview_dispatch(ctx->wv, wv_dispatchInvoke0, (void*)(idBase | 4));
            } else if (wParam == SIZE_MINIMIZED && ctx->lastSizeType != SIZE_MINIMIZED) {
                ctx->lastSizeType = SIZE_MINIMIZED;
                webview_dispatch(ctx->wv, wv_dispatchInvoke0, (void*)(idBase | 5));
            } else if (wParam == SIZE_RESTORED && ctx->lastSizeType != SIZE_RESTORED) {
                ctx->lastSizeType = SIZE_RESTORED;
                webview_dispatch(ctx->wv, wv_dispatchInvoke0, (void*)(idBase | 6));
            }
            webview_dispatch(ctx->wv, wv_dispatchInvoke2,
                             new WvDispatchNum2Data{ ctx->id, 1,
                                 (double)LOWORD(lParam), (double)HIWORD(lParam) });
            break;

        case WM_SETFOCUS:
            webview_dispatch(ctx->wv, wv_dispatchInvoke0, (void*)(idBase | 2));
            break;

        case WM_KILLFOCUS:
            webview_dispatch(ctx->wv, wv_dispatchInvoke0, (void*)(idBase | 3));
            break;

        case WM_COMMAND:
            if (lParam == 0) wv_menuHandleCommand(ctx, (int)LOWORD(wParam));
            break;

        case WM_SYSCOMMAND:
            switch (wParam & 0xFFF0) {
                case SC_MAXIMIZE: webview_dispatch(ctx->wv, wv_dispatchInvoke0, (void*)(idBase | 4)); break;
                case SC_MINIMIZE: webview_dispatch(ctx->wv, wv_dispatchInvoke0, (void*)(idBase | 5)); break;
                case SC_RESTORE:  webview_dispatch(ctx->wv, wv_dispatchInvoke0, (void*)(idBase | 6)); break;
            }
            break;

        case WM_GETMINMAXINFO: {
            LRESULT res = ctx->originalWndproc
                ? CallWindowProcW(ctx->originalWndproc, hwnd, msg, wParam, lParam)
                : DefWindowProcW(hwnd, msg, wParam, lParam);
            if (ctx->isFrameless && !ctx->isFullscreen) {
                MINMAXINFO* mmi = (MINMAXINFO*)lParam;
                HMONITOR hMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi{};
                mi.cbSize = sizeof(MONITORINFO);
                if (GetMonitorInfoW(hMon, &mi)) {
                    mmi->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
                    mmi->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
                    mmi->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
                    mmi->ptMaxSize.y = mi.rcWork.bottom - mi.rcWork.top;
                    mmi->ptMaxTrackSize = mmi->ptMaxSize;
                }
            }
            return res;
        }

        case WM_NCCALCSIZE:
            if (ctx->isFrameless && wParam == TRUE) return 0;
            break;
    }

    return ctx->originalWndproc
        ? CallWindowProcW(ctx->originalWndproc, hwnd, msg, wParam, lParam)
        : DefWindowProcW(hwnd, msg, wParam, lParam);
}

void wv_hookWindowProc(WvWindowContext* ctx) {
    if (ctx == NULL || ctx->wv == NULL || ctx->originalWndproc != NULL) return;
    HWND hwnd = wv_getHwnd(ctx->wv);
    if (hwnd == NULL) return;
    ctx->originalWndproc = (WNDPROC)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)wv_wndProc);
}
#else
void wv_attachNavCompleted(WvWindowContext* ctx) { (void)ctx; }
void wv_detachNavCompleted(WvWindowContext* ctx) { (void)ctx; }
void wv_hookWindowProc(WvWindowContext* ctx) { (void)ctx; }
#endif

static bool wv_setCallbackField(zeraVM* vm, zeraValue* args, int WvWindowContext::*pinMember,
                                bool attachNav = false) {
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    wv_setPin(vm, &(ctx->*pinMember), args[1]);
    if (attachNav) wv_attachNavCompleted(ctx);
    return true;
}

#define WV_DEF_CB_SETTER(fnName, field, attachNav) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)argc; \
        if (!wv_setCallbackField(vm, args, &WvWindowContext::field, attachNav)) return false; \
        *out = zera_valNull(); \
        return true; \
    }

WV_DEF_CB_SETTER(wv_setCloseCb,    closePin,      false)
WV_DEF_CB_SETTER(wv_setDispatcher, dispatcherPin, false)
WV_DEF_CB_SETTER(wv_setErrorCb,    errorPin,      false)
WV_DEF_CB_SETTER(wv_setMoveCb,     movePin,       false)
WV_DEF_CB_SETTER(wv_setResizeCb,   resizePin,     false)
WV_DEF_CB_SETTER(wv_setFocusCb,    focusPin,      false)
WV_DEF_CB_SETTER(wv_setBlurCb,     blurPin,       false)
WV_DEF_CB_SETTER(wv_setMaximizeCb, maximizePin,   false)
WV_DEF_CB_SETTER(wv_setMinimizeCb, minimizePin,   false)
WV_DEF_CB_SETTER(wv_setRestoreCb,  restorePin,    false)
WV_DEF_CB_SETTER(wv_setNavigateCb, navigatePin,   false)
WV_DEF_CB_SETTER(wv_setTitleCb,    titlePin,      false)
WV_DEF_CB_SETTER(wv_setLoadCb,     loadPin,       true)

#undef WV_DEF_CB_SETTER

bool wv_registerCallbacks(zeraVM* vm, zeraObjModule* mod) {
    static const zeraModuleEntry entries[] = {
        ZERA_MODULE_FN("windowSetCloseCallback",    wv_setCloseCb,    2),
        ZERA_MODULE_FN("windowSetDispatcher",       wv_setDispatcher, 2),
        ZERA_MODULE_FN("windowSetErrorCallback",    wv_setErrorCb,    2),
        ZERA_MODULE_FN("windowSetMoveCallback",     wv_setMoveCb,     2),
        ZERA_MODULE_FN("windowSetResizeCallback",   wv_setResizeCb,   2),
        ZERA_MODULE_FN("windowSetFocusCallback",    wv_setFocusCb,    2),
        ZERA_MODULE_FN("windowSetBlurCallback",     wv_setBlurCb,     2),
        ZERA_MODULE_FN("windowSetMaximizeCallback", wv_setMaximizeCb, 2),
        ZERA_MODULE_FN("windowSetMinimizeCallback", wv_setMinimizeCb, 2),
        ZERA_MODULE_FN("windowSetRestoreCallback",  wv_setRestoreCb,  2),
        ZERA_MODULE_FN("windowSetNavigateCallback", wv_setNavigateCb, 2),
        ZERA_MODULE_FN("windowSetTitleCallback",    wv_setTitleCb,    2),
        ZERA_MODULE_FN("windowSetLoadCallback",     wv_setLoadCb,     2),
    };
    return zera_moduleExportEntries(vm, mod, entries, (int)(sizeof(entries) / sizeof(entries[0])));
}
