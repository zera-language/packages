#include "wv_common.h"

struct WvBindData {
    int winId;
    zeraVM* vm;
    std::string name;
};

struct WvNavDispatchData {
    int winId;
    bool isLoad;
    std::string url;
};

static std::mutex g_wvBindMutex;
static std::vector<WvBindData*> g_wvBindRecords;

static void wv_dispatchNavOrLoad(webview_t w, void* arg) {
    (void)w;
    WvNavDispatchData* d = (WvNavDispatchData*)arg;
    WvWindowContext* ctx = NULL;
    {
        std::lock_guard<std::mutex> lock(g_wvCtxMutex);
        auto it = g_wvContexts.find(d->winId);
        if (it != g_wvContexts.end() && it->second && !it->second->destroyed) {
            ctx = it->second;
        }
    }
    if (ctx != NULL) {
        int pin = d->isLoad ? ctx->loadPin : ctx->navigatePin;
        wv_invokeStr(ctx, pin, d->url.c_str());
    }
    delete d;
}

static void wv_bindHandler(const char* seq, const char* req, void* arg) {
    WvBindData* bd = (WvBindData*)arg;
    if (bd == NULL) return;

    WvWindowContext* ctx = NULL;
    {
        std::lock_guard<std::mutex> lock(g_wvCtxMutex);
        auto it = g_wvContexts.find(bd->winId);
        if (it == g_wvContexts.end() || it->second == NULL ||
            it->second->destroyed || it->second->wv == NULL) {
            return;
        }
        ctx = it->second;
    }

    if (ctx->dispatcherPin < 0) {
        webview_return(ctx->wv, seq, 0, "null");
        return;
    }

    zeraVM* vm = bd->vm;
    zeraValue dispFn = zera_getPinnedValue(vm, ctx->dispatcherPin);
    if (zera_isNull(dispFn) || !zera_isCallable(dispFn)) {
        webview_return(ctx->wv, seq, 0, "null");
        return;
    }

    zera_push(vm, dispFn);
    zeraValue vName = zera_valCString(vm, bd->name.c_str());
    zera_push(vm, vName);
    zeraValue vReq = zera_valCString(vm, req != NULL ? req : "[]");
    zera_push(vm, vReq);

    zeraValue callArgs[2] = { vName, vReq };
    zeraValue ret = zera_valNull();
    bool ok = zera_callFromC(vm, dispFn, 2, callArgs, &ret);
    std::string resultJson = ok ? wv_valueToJson(vm, ret) : "null";

    zera_pop(vm); // vReq
    zera_pop(vm); // vName
    zera_pop(vm); // dispFn

    {
        std::lock_guard<std::mutex> lock(g_wvCtxMutex);
        auto it = g_wvContexts.find(bd->winId);
        if (it == g_wvContexts.end() || it->second == NULL ||
            it->second->destroyed || it->second->wv == NULL) {
            return;
        }
        ctx = it->second;
    }
    webview_return(ctx->wv, seq, 0, resultJson.c_str());
}

void wv_destroyWindowContext(WvWindowContext* ctx) {
    if (ctx == NULL || ctx->destroyed) return;
    ctx->destroyed = true;
    int id = ctx->id;

#ifdef _WIN32
    wv_pumpMessages();
    wv_detachNavCompleted(ctx);
#endif

    if (ctx->wv != NULL) {
        webview_destroy(ctx->wv);
        ctx->wv = NULL;
    }

#ifdef _WIN32
    if (ctx->lastIconSmall != NULL) {
        if (ctx->lastIconBig == ctx->lastIconSmall) ctx->lastIconBig = NULL;
        DestroyIcon(ctx->lastIconSmall);
        ctx->lastIconSmall = NULL;
    }
    if (ctx->lastIconBig != NULL) {
        DestroyIcon(ctx->lastIconBig);
        ctx->lastIconBig = NULL;
    }
#endif

    wv_clearPin(ctx->vm, &ctx->dispatcherPin);
    wv_clearPin(ctx->vm, &ctx->closePin);
    wv_clearPin(ctx->vm, &ctx->errorPin);
    wv_clearPin(ctx->vm, &ctx->movePin);
    wv_clearPin(ctx->vm, &ctx->resizePin);
    wv_clearPin(ctx->vm, &ctx->focusPin);
    wv_clearPin(ctx->vm, &ctx->blurPin);
    wv_clearPin(ctx->vm, &ctx->maximizePin);
    wv_clearPin(ctx->vm, &ctx->minimizePin);
    wv_clearPin(ctx->vm, &ctx->restorePin);
    wv_clearPin(ctx->vm, &ctx->navigatePin);
    wv_clearPin(ctx->vm, &ctx->titlePin);
    wv_clearPin(ctx->vm, &ctx->loadPin);

    wv_releaseWindowMenuItems(ctx->vm, ctx->menuItemIds);
    ctx->menuItemIds.clear();

    bool isEmpty = false;
    {
        std::lock_guard<std::mutex> lock(g_wvCtxMutex);
        g_wvContexts.erase(id);
        isEmpty = g_wvContexts.empty();
    }

#ifdef _WIN32
    if (isEmpty) PostQuitMessage(0);
#else
    (void)isEmpty;
#endif
}

static zeraValue wv_pairArray(zeraVM* vm, int a, int b) {
    zeraValue arr = zera_valArray(vm);
    zera_push(vm, arr);
    zera_arrayAppend(vm, arr, zera_valInt(vm, a));
    zera_arrayAppend(vm, arr, zera_valInt(vm, b));
    zera_pop(vm);
    return arr;
}

static bool wv_windowCreate(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* title = zera_asCString(args[0]);
    if (title == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "Window title must be a string.");

    int width      = zera_isNumber(args[1])  ? (int)zera_asNumber(args[1])  : 1024;
    int height     = zera_isNumber(args[2])  ? (int)zera_asNumber(args[2])  : 768;
    int posX       = zera_isNumber(args[3])  ? (int)zera_asNumber(args[3])  : -1;
    int posY       = zera_isNumber(args[4])  ? (int)zera_asNumber(args[4])  : -1;
    bool frameless = zera_asBool(args[5]);
    bool resizable = zera_asBool(args[6]);
    int minW       = zera_isNumber(args[7])  ? (int)zera_asNumber(args[7])  : 0;
    int minH       = zera_isNumber(args[8])  ? (int)zera_asNumber(args[8])  : 0;
    int maxW       = zera_isNumber(args[9])  ? (int)zera_asNumber(args[9])  : 0;
    int maxH       = zera_isNumber(args[10]) ? (int)zera_asNumber(args[10]) : 0;
    bool debug     = zera_asBool(args[11]);

    webview_t wv = webview_create(debug ? 1 : 0, NULL);
    if (wv == NULL) {
        return zera_throwError(vm, ZERA_ERR_RUNTIME,
            "Failed to initialize native WebView window (ensure WebView2 Runtime is installed).");
    }

    auto* ctx = new WvWindowContext();
    ctx->id = g_wvNextWinId++;
    ctx->vm = vm;
    ctx->wv = wv;
    ctx->isFrameless = frameless;

#ifdef _WIN32
    wv_pumpMessages();
    HWND hwnd = wv_getHwnd(wv);
    if (hwnd != NULL) {
        int fw = width > 0 ? width : 800;
        int fh = height > 0 ? height : 600;
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | WS_EX_APPWINDOW);
        int tx = posX;
        int ty = posY;
        if (tx < 0 || ty < 0) {
            tx = std::max(0, (GetSystemMetrics(SM_CXSCREEN) - fw) / 2);
            ty = std::max(0, (GetSystemMetrics(SM_CYSCREEN) - fh) / 2);
        }
        SetWindowPos(hwnd, NULL, tx, ty, fw, fh, SWP_NOZORDER | SWP_SHOWWINDOW);
        UpdateWindow(hwnd);
        SetForegroundWindow(hwnd);
        SetFocus(hwnd);
        wv_pumpMessages();
    }
#endif

    webview_set_title(wv, title);
    webview_set_size(wv, width, height, resizable ? WEBVIEW_HINT_NONE : WEBVIEW_HINT_FIXED);

    if (frameless) {
#ifdef _WIN32
        HWND hwndF = wv_getHwnd(wv);
        if (hwndF != NULL) {
            wv_hookWindowProc(ctx);
            LONG style = GetWindowLongW(hwndF, GWL_STYLE);
            style &= ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU);
            SetWindowLongW(hwndF, GWL_STYLE, style);
            RECT wr{};
            GetWindowRect(hwndF, &wr);
            SetWindowPos(hwndF, NULL, 0, 0, wr.right - wr.left, wr.bottom - wr.top,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_FRAMECHANGED);
            wv_pumpMessages();
            MARGINS margins = { -1, -1, -1, -1 };
            DwmExtendFrameIntoClientArea(hwndF, &margins);
            RECT cr{};
            GetClientRect(hwndF, &cr);
            if (ctx->originalWndproc != NULL) {
                CallWindowProcW(ctx->originalWndproc, hwndF, WM_SIZE, SIZE_RESTORED,
                                MAKELPARAM(cr.right, cr.bottom));
            }
            wv_pumpMessages();
        }
#elif defined(__linux__)
        GtkWidget* gw = GTK_WIDGET(webview_get_window(wv));
        if (!gtk_widget_get_realized(gw)) gtk_widget_realize(gw);
        gtk_window_set_decorated(GTK_WINDOW(gw), FALSE);
#endif
    }

    if (minW > 0 && minH > 0) webview_set_size(wv, minW, minH, WEBVIEW_HINT_MIN);
    if (maxW > 0 && maxH > 0) webview_set_size(wv, maxW, maxH, WEBVIEW_HINT_MAX);

    {
        std::lock_guard<std::mutex> lock(g_wvCtxMutex);
        g_wvContexts[ctx->id] = ctx;
    }
    wv_hookWindowProc(ctx);

    *out = zera_valHandle(vm, ctx, "webview.Window", wv_windowFinalizer);
    return true;
}

static bool wv_windowDestroy(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;

#ifdef _WIN32
    HWND hwnd = wv_getHwnd(ctx->wv);
    if (hwnd != NULL) ShowWindow(hwnd, SW_HIDE);
#endif
    if (g_wvActiveRunId == ctx->id) {
        ctx->deferredDestroy = true;
        webview_terminate(ctx->wv);
        *out = zera_valNull();
        return true;
    }
    wv_destroyWindowContext(ctx);
    *out = zera_valNull();
    return true;
}

static bool wv_windowSetVirtualHostMapping(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    const char* host = zera_asCString(args[1]);
    const char* folder = zera_asCString(args[2]);
    if (host == NULL || folder == NULL) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "host and folder must be strings.");
    }
#ifdef _WIN32
    auto* ctrl = (ICoreWebView2Controller*)webview_get_native_handle(
        ctx->wv, WEBVIEW_NATIVE_HANDLE_KIND_BROWSER_CONTROLLER);
    if (ctrl != NULL) {
        ICoreWebView2* wv2 = NULL;
        if (SUCCEEDED(ctrl->get_CoreWebView2(&wv2)) && wv2 != NULL) {
            static const IID localIID3 = {0xA0D6DF20,0x3B92,0x416D,{0xAA,0x0C,0x43,0x7A,0x9C,0x72,0x78,0x57}};
            ICoreWebView2_3* wv3 = NULL;
            if (SUCCEEDED(wv2->QueryInterface(localIID3, (void**)&wv3)) && wv3 != NULL) {
                HRESULT hr = wv3->SetVirtualHostNameToFolderMapping(
                    wv_utf8ToWide(host).c_str(), wv_utf8ToWide(folder).c_str(),
                    COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);
                wv3->Release();
                wv2->Release();
                *out = zera_valBool(SUCCEEDED(hr));
                return true;
            }
            wv2->Release();
        }
    }
#endif
    *out = zera_valBool(false);
    return true;
}

static bool wv_windowSetTitle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    const char* title = zera_asCString(args[1]);
    if (title == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "title must be a string.");
#ifdef _WIN32
    wv_pumpMessages();
#endif
    webview_set_title(ctx->wv, title);
    *out = zera_valNull();
    return true;
}

static bool wv_windowGetTitle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    HWND hwnd = wv_getHwnd(ctx->wv);
    int len = GetWindowTextLengthW(hwnd);
    if (len <= 0) { *out = zera_valCString(vm, ""); return true; }
    std::wstring buf((size_t)(len + 1), L'\0');
    GetWindowTextW(hwnd, &buf[0], len + 1);
    *out = zera_valCString(vm, wv_wideToUtf8(buf.c_str()).c_str());
#elif defined(__linux__)
    const gchar* t = gtk_window_get_title(GTK_WINDOW(webview_get_window(ctx->wv)));
    *out = zera_valCString(vm, t ? t : "");
#else
    *out = zera_valCString(vm, "");
#endif
    return true;
}

static bool wv_windowSetSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    if (!zera_isNumber(args[1]) || !zera_isNumber(args[2])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "width and height must be numbers.");
    }
#ifdef _WIN32
    wv_pumpMessages();
#endif
    webview_set_size(ctx->wv, (int)zera_asNumber(args[1]), (int)zera_asNumber(args[2]), WEBVIEW_HINT_NONE);
    *out = zera_valNull();
    return true;
}

static bool wv_windowGetSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    int w = 0, h = 0;
#ifdef _WIN32
    RECT r{};
    GetClientRect(wv_getHwnd(ctx->wv), &r);
    w = (int)(r.right - r.left);
    h = (int)(r.bottom - r.top);
#elif defined(__linux__)
    gtk_window_get_size(GTK_WINDOW(webview_get_window(ctx->wv)), &w, &h);
#endif
    *out = wv_pairArray(vm, w, h);
    return true;
}

static bool wv_windowSetPosition(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    if (!zera_isNumber(args[1]) || !zera_isNumber(args[2])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "x and y must be numbers.");
    }
#ifdef _WIN32
    wv_pumpMessages();
    SetWindowPos(wv_getHwnd(ctx->wv), NULL,
                 (int)zera_asNumber(args[1]), (int)zera_asNumber(args[2]),
                 0, 0, SWP_NOSIZE | SWP_NOZORDER);
#elif defined(__linux__)
    gtk_window_move(GTK_WINDOW(webview_get_window(ctx->wv)),
                    (int)zera_asNumber(args[1]), (int)zera_asNumber(args[2]));
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowGetPosition(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    int x = 0, y = 0;
#ifdef _WIN32
    RECT r{};
    GetWindowRect(wv_getHwnd(ctx->wv), &r);
    x = (int)r.left;
    y = (int)r.top;
#elif defined(__linux__)
    gtk_window_get_position(GTK_WINDOW(webview_get_window(ctx->wv)), &x, &y);
#endif
    *out = wv_pairArray(vm, x, y);
    return true;
}

static bool wv_windowMinimize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    wv_pumpMessages();
    ctx->lastSizeType = SIZE_MINIMIZED;
    ShowWindow(wv_getHwnd(ctx->wv), SW_MINIMIZE);
    wv_invoke0(ctx, ctx->minimizePin);
#elif defined(__linux__)
    gtk_window_iconify(GTK_WINDOW(webview_get_window(ctx->wv)));
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowMaximize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    wv_pumpMessages();
    ctx->lastSizeType = SIZE_MAXIMIZED;
    ShowWindow(wv_getHwnd(ctx->wv), SW_MAXIMIZE);
    wv_invoke0(ctx, ctx->maximizePin);
#elif defined(__linux__)
    gtk_window_maximize(GTK_WINDOW(webview_get_window(ctx->wv)));
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowRestore(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    wv_pumpMessages();
    ctx->lastSizeType = SIZE_RESTORED;
    ShowWindow(wv_getHwnd(ctx->wv), SW_RESTORE);
    wv_invoke0(ctx, ctx->restorePin);
#elif defined(__linux__)
    GtkWindow* gw = GTK_WINDOW(webview_get_window(ctx->wv));
    gtk_window_unfullscreen(gw);
    gtk_window_unmaximize(gw);
    gtk_window_present(gw);
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowHide(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    wv_pumpMessages();
    ShowWindow(wv_getHwnd(ctx->wv), SW_HIDE);
#elif defined(__linux__)
    gtk_widget_hide(GTK_WIDGET(webview_get_window(ctx->wv)));
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowShow(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    wv_pumpMessages();
    ShowWindow(wv_getHwnd(ctx->wv), SW_SHOW);
#elif defined(__linux__)
    gtk_widget_show(GTK_WIDGET(webview_get_window(ctx->wv)));
    gtk_window_present(GTK_WINDOW(webview_get_window(ctx->wv)));
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowFocus(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    wv_pumpMessages();
    SetFocus(wv_getHwnd(ctx->wv));
#elif defined(__linux__)
    gtk_window_present(GTK_WINDOW(webview_get_window(ctx->wv)));
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowIsMaximized(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    *out = zera_valBool(IsZoomed(wv_getHwnd(ctx->wv)) != 0);
#else
    *out = zera_valBool(false);
#endif
    return true;
}

static bool wv_windowIsMinimized(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    *out = zera_valBool(IsIconic(wv_getHwnd(ctx->wv)) != 0);
#else
    *out = zera_valBool(false);
#endif
    return true;
}

static bool wv_windowIsVisible(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    *out = zera_valBool(IsWindowVisible(wv_getHwnd(ctx->wv)) != 0);
#elif defined(__linux__)
    *out = zera_valBool(gtk_widget_get_visible(GTK_WIDGET(webview_get_window(ctx->wv))) != 0);
#else
    *out = zera_valBool(true);
#endif
    return true;
}

static bool wv_windowIsFocused(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    HWND hwnd = wv_getHwnd(ctx->wv);
    HWND fg = GetForegroundWindow();
    *out = zera_valBool(hwnd != NULL && fg != NULL && (fg == hwnd || IsChild(hwnd, fg)));
#elif defined(__linux__)
    *out = zera_valBool(gtk_window_is_active(GTK_WINDOW(webview_get_window(ctx->wv))) != 0);
#else
    *out = zera_valBool(false);
#endif
    return true;
}

static bool wv_windowSetResizable(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    bool resizable = zera_asBool(args[1]);
#ifdef _WIN32
    wv_pumpMessages();
    HWND hwnd = wv_getHwnd(ctx->wv);
    LONG style = GetWindowLongW(hwnd, GWL_STYLE);
    if (resizable) style |= WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    else style &= ~(WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
    SetWindowLongW(hwnd, GWL_STYLE, style);
    SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
#elif defined(__linux__)
    gtk_window_set_resizable(GTK_WINDOW(webview_get_window(ctx->wv)), resizable ? TRUE : FALSE);
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowSetMinSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    webview_set_size(ctx->wv, (int)zera_asNumber(args[1]), (int)zera_asNumber(args[2]), WEBVIEW_HINT_MIN);
    *out = zera_valNull();
    return true;
}

static bool wv_windowSetMaxSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    webview_set_size(ctx->wv, (int)zera_asNumber(args[1]), (int)zera_asNumber(args[2]), WEBVIEW_HINT_MAX);
    *out = zera_valNull();
    return true;
}

static bool wv_windowSetBackgroundColor(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    auto* ctrl = (ICoreWebView2Controller*)webview_get_native_handle(
        ctx->wv, WEBVIEW_NATIVE_HANDLE_KIND_BROWSER_CONTROLLER);
    if (ctrl != NULL) {
        ICoreWebView2Controller2* ctrl2 = NULL;
        static const IID localIID2 = {0xc979903e,0xd4ca,0x4228,{0x92,0xeb,0x47,0xee,0x3f,0xa9,0x6e,0xab}};
        if (SUCCEEDED(ctrl->QueryInterface(localIID2, (void**)&ctrl2)) && ctrl2 != NULL) {
            COREWEBVIEW2_COLOR color{};
            color.R = (BYTE)zera_asNumber(args[1]);
            color.G = (BYTE)zera_asNumber(args[2]);
            color.B = (BYTE)zera_asNumber(args[3]);
            color.A = (BYTE)zera_asNumber(args[4]);
            ctrl2->put_DefaultBackgroundColor(color);
            ctrl2->Release();
        }
    }
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowSetDarkMode(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    HWND hwnd = wv_getHwnd(ctx->wv);
    BOOL dark = zera_asBool(args[1]) ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
    SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    RedrawWindow(hwnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW);
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowSetFullscreen(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    bool fs = zera_asBool(args[1]);
#ifdef _WIN32
    HWND hwnd = wv_getHwnd(ctx->wv);
    if (fs && !ctx->isFullscreen) {
        ctx->savedPlacement.length = sizeof(WINDOWPLACEMENT);
        GetWindowPlacement(hwnd, &ctx->savedPlacement);
        ctx->savedStyle = GetWindowLongW(hwnd, GWL_STYLE);
        ctx->savedExStyle = GetWindowLongW(hwnd, GWL_EXSTYLE);
        HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(MONITORINFO);
        GetMonitorInfoW(mon, &mi);
        SetWindowLongW(hwnd, GWL_STYLE, ctx->savedStyle & ~(WS_CAPTION | WS_THICKFRAME));
        SetWindowLongW(hwnd, GWL_EXSTYLE, ctx->savedExStyle & ~(WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE));
        SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        ctx->isFullscreen = true;
    } else if (!fs && ctx->isFullscreen) {
        SetWindowLongW(hwnd, GWL_STYLE, ctx->savedStyle);
        SetWindowLongW(hwnd, GWL_EXSTYLE, ctx->savedExStyle);
        SetWindowPlacement(hwnd, &ctx->savedPlacement);
        SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        ctx->isFullscreen = false;
    }
#elif defined(__linux__)
    GtkWindow* gw = GTK_WINDOW(webview_get_window(ctx->wv));
    if (fs) gtk_window_fullscreen(gw);
    else gtk_window_unfullscreen(gw);
    ctx->isFullscreen = fs;
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowIsFullscreen(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    *out = zera_valBool(ctx->isFullscreen);
    return true;
}

static bool wv_windowSetAlwaysOnTop(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    SetWindowPos(wv_getHwnd(ctx->wv),
                 zera_asBool(args[1]) ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
#elif defined(__linux__)
    gtk_window_set_keep_above(GTK_WINDOW(webview_get_window(ctx->wv)), zera_asBool(args[1]) ? TRUE : FALSE);
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowCenter(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    HWND hwnd = wv_getHwnd(ctx->wv);
    RECT r{};
    GetWindowRect(hwnd, &r);
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    SetWindowPos(hwnd, NULL, std::max(0, (sw - w) / 2), std::max(0, (sh - h) / 2),
                 0, 0, SWP_NOSIZE | SWP_NOZORDER);
#elif defined(__linux__)
    gtk_window_set_position(GTK_WINDOW(webview_get_window(ctx->wv)), GTK_WIN_POS_CENTER);
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowSetIcon(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    const char* path = zera_asCString(args[1]);
    if (path == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "iconPath must be a string.");
#ifdef _WIN32
    HWND hwnd = wv_getHwnd(ctx->wv);
    HICON hIcon = (HICON)LoadImageW(NULL, wv_utf8ToWide(path).c_str(), IMAGE_ICON,
                                    0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE);
    if (hIcon != NULL) {
        SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hIcon);
        SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)hIcon);
        if (ctx->lastIconSmall != NULL) DestroyIcon(ctx->lastIconSmall);
        ctx->lastIconSmall = hIcon;
        ctx->lastIconBig = hIcon;
    }
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowStartDragging(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    HWND hwnd = wv_getHwnd(ctx->wv);
    if (hwnd != NULL) {
        ReleaseCapture();
        SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    }
#elif defined(__linux__)
    gtk_window_begin_move_drag(GTK_WINDOW(webview_get_window(ctx->wv)), 1, 0, 0, GDK_CURRENT_TIME);
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowFlash(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    bool enable = zera_asBool(args[1]);
#ifdef _WIN32
    HWND hwnd = wv_getHwnd(ctx->wv);
    if (hwnd != NULL) {
        FLASHWINFO fi{};
        fi.cbSize = sizeof(fi);
        fi.hwnd = hwnd;
        fi.dwFlags = enable ? (FLASHW_ALL | FLASHW_TIMERNOFG) : FLASHW_STOP;
        FlashWindowEx(&fi);
    }
#elif defined(__linux__)
    gtk_window_set_urgency_hint(GTK_WINDOW(webview_get_window(ctx->wv)), enable ? TRUE : FALSE);
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowGetScreenSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
#ifdef _WIN32
    int w = GetSystemMetrics(SM_CXSCREEN);
    int h = GetSystemMetrics(SM_CYSCREEN);
#else
    int w = 1920, h = 1080;
#endif
    *out = wv_pairArray(vm, w, h);
    return true;
}

static bool wv_windowGetAvailableSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
#ifdef _WIN32
    RECT r{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    int w = (int)(r.right - r.left);
    int h = (int)(r.bottom - r.top);
#else
    int w = 1920, h = 1040;
#endif
    *out = wv_pairArray(vm, w, h);
    return true;
}

static bool wv_windowSetOpacity(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    double op = zera_asNumber(args[1]);
    if (op < 0.0) op = 0.0;
    if (op > 1.0) op = 1.0;
    HWND hwnd = wv_getHwnd(ctx->wv);
    SetWindowLongW(hwnd, GWL_EXSTYLE, GetWindowLongW(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
    SetLayeredWindowAttributes(hwnd, 0, (BYTE)(op * 255.0), LWA_ALPHA);
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowSetUserAgent(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    const char* ua = zera_asCString(args[1]);
    if (ua == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "userAgent must be a string.");
#ifdef _WIN32
    auto* ctrl = (ICoreWebView2Controller*)webview_get_native_handle(
        ctx->wv, WEBVIEW_NATIVE_HANDLE_KIND_BROWSER_CONTROLLER);
    if (ctrl != NULL) {
        ICoreWebView2* wv2 = NULL;
        if (SUCCEEDED(ctrl->get_CoreWebView2(&wv2)) && wv2 != NULL) {
            ICoreWebView2Settings* settings = NULL;
            if (SUCCEEDED(wv2->get_Settings(&settings)) && settings != NULL) {
                static const IID localSettings2 = {0xee9a0f68,0xf46c,0x4e32,{0xac,0x23,0xef,0x8c,0xac,0x22,0x4d,0x2a}};
                ICoreWebView2Settings2* s2 = NULL;
                if (SUCCEEDED(settings->QueryInterface(localSettings2, (void**)&s2)) && s2 != NULL) {
                    s2->put_UserAgent(wv_utf8ToWide(ua).c_str());
                    s2->Release();
                }
                settings->Release();
            }
            wv2->Release();
        }
    }
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_callDevToolsNoArg(WvWindowContext* ctx, const wchar_t* method) {
#ifdef _WIN32
    auto* ctrl = (ICoreWebView2Controller*)webview_get_native_handle(
        ctx->wv, WEBVIEW_NATIVE_HANDLE_KIND_BROWSER_CONTROLLER);
    if (ctrl != NULL) {
        ICoreWebView2* wv2 = NULL;
        if (SUCCEEDED(ctrl->get_CoreWebView2(&wv2)) && wv2 != NULL) {
            wv2->CallDevToolsProtocolMethod(method, L"{}", NULL);
            wv2->Release();
            return true;
        }
    }
#else
    (void)ctx; (void)method;
#endif
    return false;
}

static bool wv_windowClearCache(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    wv_callDevToolsNoArg(ctx, L"Network.clearCache");
    *out = zera_valNull();
    return true;
}

static bool wv_windowClearCookies(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    wv_callDevToolsNoArg(ctx, L"Network.clearBrowserCookies");
    *out = zera_valNull();
    return true;
}

static bool wv_windowPrint(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    webview_eval(ctx->wv, "window.print()");
    *out = zera_valNull();
    return true;
}

static bool wv_windowNavigate(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    const char* url = zera_asCString(args[1]);
    if (url == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "url must be a string.");
    ctx->currentUrl = url;
    ctx->hasNavigated = true;
    ctx->canGoForward = false;
    webview_navigate(ctx->wv, url);
    webview_dispatch(ctx->wv, wv_dispatchNavOrLoad,
                     new WvNavDispatchData{ ctx->id, false, ctx->currentUrl });
    *out = zera_valNull();
    return true;
}

static bool wv_windowSetHtml(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    const char* html = zera_asCString(args[1]);
    if (html == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "html must be a string.");
    ctx->currentUrl = "about:blank";
    ctx->hasNavigated = true;
    webview_set_html(ctx->wv, html);
    webview_dispatch(ctx->wv, wv_dispatchNavOrLoad,
                     new WvNavDispatchData{ ctx->id, true, "about:blank" });
    *out = zera_valNull();
    return true;
}

static bool wv_windowEval(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    const char* js = zera_asCString(args[1]);
    if (js == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "js must be a string.");
    webview_eval(ctx->wv, js);
    *out = zera_valNull();
    return true;
}

static bool wv_windowInit(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    const char* js = zera_asCString(args[1]);
    if (js == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "js must be a string.");
    webview_init(ctx->wv, js);
    *out = zera_valNull();
    return true;
}

static bool wv_windowReload(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    webview_eval(ctx->wv, "location.reload()");
    *out = zera_valNull();
    return true;
}

static bool wv_windowGoBack(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    ctx->canGoForward = true;
    webview_eval(ctx->wv, "history.back()");
    *out = zera_valNull();
    return true;
}

static bool wv_windowGoForward(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    ctx->canGoForward = false;
    webview_eval(ctx->wv, "history.forward()");
    *out = zera_valNull();
    return true;
}

static bool wv_windowCanGoBack(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    *out = zera_valBool(ctx->hasNavigated);
    return true;
}

static bool wv_windowCanGoForward(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    *out = zera_valBool(ctx->canGoForward);
    return true;
}

static bool wv_windowSetZoomLevel(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    ctx->zoomLevel = zera_asNumber(args[1]);
    char buf[64];
    snprintf(buf, sizeof(buf), "document.body.style.zoom = '%f'", ctx->zoomLevel);
    webview_eval(ctx->wv, buf);
    *out = zera_valNull();
    return true;
}

static bool wv_windowGetZoomLevel(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    *out = zera_valFloat(ctx->zoomLevel);
    return true;
}

static bool wv_windowOpenDevTools(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
#ifdef _WIN32
    wv_pumpMessages();
    auto* ctrl = (ICoreWebView2Controller*)webview_get_native_handle(
        ctx->wv, WEBVIEW_NATIVE_HANDLE_KIND_BROWSER_CONTROLLER);
    if (ctrl != NULL) {
        ICoreWebView2* wv2 = NULL;
        if (SUCCEEDED(ctrl->get_CoreWebView2(&wv2)) && wv2 != NULL) {
            wv2->OpenDevToolsWindow();
            wv2->Release();
        }
    }
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowGetUrl(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    *out = zera_valCString(vm, ctx->currentUrl.c_str());
    return true;
}

static bool wv_windowSetContextMenu(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    bool enabled = zera_asBool(args[1]);
#ifdef _WIN32
    wv_pumpMessages();
    auto* ctrl = (ICoreWebView2Controller*)webview_get_native_handle(
        ctx->wv, WEBVIEW_NATIVE_HANDLE_KIND_BROWSER_CONTROLLER);
    if (ctrl != NULL) {
        ICoreWebView2* wv2 = NULL;
        if (SUCCEEDED(ctrl->get_CoreWebView2(&wv2)) && wv2 != NULL) {
            ICoreWebView2Settings* settings = NULL;
            if (SUCCEEDED(wv2->get_Settings(&settings)) && settings != NULL) {
                settings->put_AreDefaultContextMenusEnabled(enabled ? TRUE : FALSE);
                settings->Release();
            }
            wv2->Release();
        }
    }
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_windowBind(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    const char* name = zera_asCString(args[1]);
    if (name == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "Binding name must be a string.");

    auto* bd = new WvBindData{ ctx->id, vm, std::string(name) };
    {
        std::lock_guard<std::mutex> lock(g_wvBindMutex);
        g_wvBindRecords.push_back(bd);
    }
    webview_bind(ctx->wv, name, wv_bindHandler, bd);
    *out = zera_valNull();
    return true;
}

static bool wv_windowUnbind(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    const char* name = zera_asCString(args[1]);
    if (name == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "Binding name must be a string.");
    webview_unbind(ctx->wv, name);
    *out = zera_valNull();
    return true;
}

bool wv_registerWindow(zeraVM* vm, zeraObjModule* mod) {
    static const zeraModuleEntry entries[] = {
        ZERA_MODULE_FN("windowCreate",                wv_windowCreate,                12),
        ZERA_MODULE_FN("windowDestroy",               wv_windowDestroy,               1),
        ZERA_MODULE_FN("windowSetVirtualHostMapping", wv_windowSetVirtualHostMapping, 3),
        ZERA_MODULE_FN("windowSetTitle",              wv_windowSetTitle,              2),
        ZERA_MODULE_FN("windowGetTitle",              wv_windowGetTitle,              1),
        ZERA_MODULE_FN("windowSetSize",               wv_windowSetSize,               3),
        ZERA_MODULE_FN("windowGetSize",               wv_windowGetSize,               1),
        ZERA_MODULE_FN("windowSetPosition",           wv_windowSetPosition,           3),
        ZERA_MODULE_FN("windowGetPosition",           wv_windowGetPosition,           1),
        ZERA_MODULE_FN("windowMinimize",              wv_windowMinimize,              1),
        ZERA_MODULE_FN("windowMaximize",              wv_windowMaximize,              1),
        ZERA_MODULE_FN("windowRestore",               wv_windowRestore,               1),
        ZERA_MODULE_FN("windowHide",                  wv_windowHide,                  1),
        ZERA_MODULE_FN("windowShow",                  wv_windowShow,                  1),
        ZERA_MODULE_FN("windowFocus",                 wv_windowFocus,                 1),
        ZERA_MODULE_FN("windowIsMaximized",           wv_windowIsMaximized,           1),
        ZERA_MODULE_FN("windowIsMinimized",           wv_windowIsMinimized,           1),
        ZERA_MODULE_FN("windowIsVisible",             wv_windowIsVisible,             1),
        ZERA_MODULE_FN("windowIsFocused",             wv_windowIsFocused,             1),
        ZERA_MODULE_FN("windowSetResizable",          wv_windowSetResizable,          2),
        ZERA_MODULE_FN("windowSetMinSize",            wv_windowSetMinSize,            3),
        ZERA_MODULE_FN("windowSetMaxSize",            wv_windowSetMaxSize,            3),
        ZERA_MODULE_FN("windowSetBackgroundColor",    wv_windowSetBackgroundColor,    5),
        ZERA_MODULE_FN("windowSetDarkMode",           wv_windowSetDarkMode,           2),
        ZERA_MODULE_FN("windowSetFullscreen",         wv_windowSetFullscreen,         2),
        ZERA_MODULE_FN("windowIsFullscreen",          wv_windowIsFullscreen,          1),
        ZERA_MODULE_FN("windowSetAlwaysOnTop",        wv_windowSetAlwaysOnTop,        2),
        ZERA_MODULE_FN("windowCenter",                wv_windowCenter,                1),
        ZERA_MODULE_FN("windowSetIcon",               wv_windowSetIcon,               2),
        ZERA_MODULE_FN("windowStartDragging",         wv_windowStartDragging,         1),
        ZERA_MODULE_FN("windowFlash",                 wv_windowFlash,                 2),
        ZERA_MODULE_FN("windowGetScreenSize",         wv_windowGetScreenSize,         0),
        ZERA_MODULE_FN("windowGetAvailableSize",      wv_windowGetAvailableSize,      0),
        ZERA_MODULE_FN("windowSetOpacity",            wv_windowSetOpacity,            2),
        ZERA_MODULE_FN("windowSetUserAgent",          wv_windowSetUserAgent,          2),
        ZERA_MODULE_FN("windowClearCache",            wv_windowClearCache,            1),
        ZERA_MODULE_FN("windowClearCookies",          wv_windowClearCookies,          1),
        ZERA_MODULE_FN("windowPrint",                 wv_windowPrint,                 1),
        ZERA_MODULE_FN("windowNavigate",              wv_windowNavigate,              2),
        ZERA_MODULE_FN("windowSetHtml",               wv_windowSetHtml,               2),
        ZERA_MODULE_FN("windowEval",                  wv_windowEval,                  2),
        ZERA_MODULE_FN("windowInit",                  wv_windowInit,                  2),
        ZERA_MODULE_FN("windowReload",                wv_windowReload,                1),
        ZERA_MODULE_FN("windowGoBack",                wv_windowGoBack,                1),
        ZERA_MODULE_FN("windowGoForward",             wv_windowGoForward,             1),
        ZERA_MODULE_FN("windowCanGoBack",             wv_windowCanGoBack,             1),
        ZERA_MODULE_FN("windowCanGoForward",          wv_windowCanGoForward,          1),
        ZERA_MODULE_FN("windowSetZoomLevel",          wv_windowSetZoomLevel,          2),
        ZERA_MODULE_FN("windowGetZoomLevel",          wv_windowGetZoomLevel,          1),
        ZERA_MODULE_FN("windowOpenDevTools",          wv_windowOpenDevTools,          1),
        ZERA_MODULE_FN("windowGetUrl",                wv_windowGetUrl,                1),
        ZERA_MODULE_FN("windowSetContextMenu",        wv_windowSetContextMenu,        2),
        ZERA_MODULE_FN("windowBind",                  wv_windowBind,                  2),
        ZERA_MODULE_FN("windowUnbind",                wv_windowUnbind,                2),
    };
    return zera_moduleExportEntries(vm, mod, entries, (int)(sizeof(entries) / sizeof(entries[0])));
}
