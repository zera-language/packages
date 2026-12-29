#include "wv_common.h"

struct WvMenuItemEntry {
    int id;
    zeraVM* vm;
    int callbackPin;
};

struct WvMenuContext {
#ifdef _WIN32
    HMENU hmenu;
    bool ownedByParent;
#else
    void* unused;
#endif
    std::vector<int> itemIds;
    std::vector<WvMenuContext*> submenus;
};

struct WvTrayContext {
    int id;
#ifdef _WIN32
    HWND hwnd;
    HICON hicon;
    HMENU hmenu;
#endif
    std::string tooltip;
    bool active;
    bool destroyed;
};

static std::mutex g_wvMenuMutex;
static std::unordered_map<int, WvMenuItemEntry> g_wvMenuItems;
static int g_wvNextMenuId = 1000;

#ifdef _WIN32
#define WM_ZERA_TRAYICON (WM_USER + 105)
static std::mutex g_wvTrayMutex;
static std::unordered_map<int, WvTrayContext*> g_wvTrays;
static int g_wvNextTrayId = 500;
#endif

static void wv_dispatchMenuItem(webview_t w, void* arg) {
    (void)w;
    int itemId = (int)(intptr_t)arg;
    zeraVM* vm = NULL;
    int pin = -1;
    {
        std::lock_guard<std::mutex> lock(g_wvMenuMutex);
        auto it = g_wvMenuItems.find(itemId);
        if (it == g_wvMenuItems.end()) return;
        vm = it->second.vm;
        pin = it->second.callbackPin;
    }
    if (vm == NULL || pin < 0) return;
    zeraValue cb = zera_getPinnedValue(vm, pin);
    if (!zera_isNull(cb) && zera_isCallable(cb)) {
        zeraValue res = zera_valNull();
        zera_push(vm, cb);
        zera_callFromC(vm, cb, 0, NULL, &res);
        zera_pop(vm);
    }
}

void wv_menuHandleCommand(WvWindowContext* ctx, int itemId) {
    if (ctx != NULL && ctx->wv != NULL) {
        webview_dispatch(ctx->wv, wv_dispatchMenuItem, (void*)(intptr_t)itemId);
    }
}

void wv_releaseWindowMenuItems(zeraVM* vm, const std::vector<int>& itemIds) {
    std::lock_guard<std::mutex> lock(g_wvMenuMutex);
    for (int id : itemIds) {
        auto it = g_wvMenuItems.find(id);
        if (it != g_wvMenuItems.end()) {
            wv_clearPin(vm, &it->second.callbackPin);
            g_wvMenuItems.erase(it);
        }
    }
}

static void wv_menuFinalizer(zeraVM* vm, void* data) {
    WvMenuContext* mc = (WvMenuContext*)data;
    if (mc == NULL) return;
    wv_releaseWindowMenuItems(vm, mc->itemIds);
#ifdef _WIN32
    if (!mc->ownedByParent && mc->hmenu != NULL) {
        DestroyMenu(mc->hmenu);
        mc->hmenu = NULL;
    }
#endif
    for (WvMenuContext* sub : mc->submenus) {
        if (sub != NULL) wv_releaseWindowMenuItems(vm, sub->itemIds);
        delete sub;
    }
    delete mc;
}

static bool wv_getMenu(zeraVM* vm, zeraValue val, WvMenuContext** outMenu) {
    if (!zera_isHandle(val, "webview.Menu")) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "Expected a valid webview.Menu handle.");
    }
    WvMenuContext* mc = (WvMenuContext*)zera_asHandleData(val);
    if (mc == NULL) {
        return zera_throwError(vm, ZERA_ERR_VALUE, "Menu handle has been destroyed.");
    }
    *outMenu = mc;
    return true;
}

static bool wv_menuCreate(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    WvMenuContext* mc = new WvMenuContext();
#ifdef _WIN32
    mc->hmenu = CreatePopupMenu();
    mc->ownedByParent = false;
#endif
    *out = zera_valHandle(vm, mc, "webview.Menu", wv_menuFinalizer);
    return true;
}

static bool wv_menuCreateSubmenu(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvMenuContext* parent = NULL;
    if (!wv_getMenu(vm, args[0], &parent)) return false;
    const char* label = zera_asCString(args[1]);
    if (label == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "Submenu label must be a string.");

    WvMenuContext* sub = new WvMenuContext();
#ifdef _WIN32
    sub->hmenu = CreatePopupMenu();
    sub->ownedByParent = true;
    AppendMenuW(parent->hmenu, MF_STRING | MF_POPUP, (UINT_PTR)sub->hmenu,
                wv_utf8ToWide(label).c_str());
#endif
    *out = zera_valHandle(vm, sub, "webview.Menu", wv_menuFinalizer);
    return true;
}

static bool wv_menuAddSeparator(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvMenuContext* mc = NULL;
    if (!wv_getMenu(vm, args[0], &mc)) return false;
#ifdef _WIN32
    if (mc->hmenu != NULL) AppendMenuW(mc->hmenu, MF_SEPARATOR, 0, NULL);
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_menuAddItem(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvMenuContext* mc = NULL;
    if (!wv_getMenu(vm, args[0], &mc)) return false;
    const char* label = zera_asCString(args[1]);
    if (label == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "Menu item label must be a string.");

    int itemId = 0;
#ifdef _WIN32
    itemId = g_wvNextMenuId++;
    AppendMenuW(mc->hmenu, MF_STRING, itemId, wv_utf8ToWide(label).c_str());
    int pin = -1;
    if (!zera_isNull(args[2])) pin = zera_pinValue(vm, args[2]);
    {
        std::lock_guard<std::mutex> lock(g_wvMenuMutex);
        g_wvMenuItems[itemId] = WvMenuItemEntry{ itemId, vm, pin };
    }
    mc->itemIds.push_back(itemId);
#endif
    *out = zera_valInt(vm, itemId);
    return true;
}

static bool wv_menuSetCallback(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvMenuContext* mc = NULL;
    if (!wv_getMenu(vm, args[0], &mc)) return false;
    int64_t idx = -1;
    if (!zera_tryAsInt(args[1], &idx) || idx < 0 || (size_t)idx >= mc->itemIds.size()) {
        return zera_throwError(vm, ZERA_ERR_INDEX, "Menu item index out of range.");
    }
    int itemId = mc->itemIds[(size_t)idx];
    std::lock_guard<std::mutex> lock(g_wvMenuMutex);
    auto it = g_wvMenuItems.find(itemId);
    if (it != g_wvMenuItems.end()) {
        wv_setPin(vm, &it->second.callbackPin, args[2]);
    }
    *out = zera_valNull();
    return true;
}

static bool wv_menuPopup(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvWindowContext* ctx = NULL;
    WvMenuContext* mc = NULL;
    if (!wv_getWindow(vm, args[0], &ctx)) return false;
    if (!wv_getMenu(vm, args[1], &mc)) return false;
#ifdef _WIN32
    HWND hwnd = wv_getHwnd(ctx->wv);
    if (hwnd != NULL && mc->hmenu != NULL) {
        POINT pt;
        GetCursorPos(&pt);
        SetForegroundWindow(hwnd);
        TrackPopupMenu(mc->hmenu, TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
        PostMessageW(hwnd, WM_NULL, 0, 0);
    }
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_menuDestroy(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvMenuContext* mc = NULL;
    if (!wv_getMenu(vm, args[0], &mc)) return false;
    wv_releaseWindowMenuItems(vm, mc->itemIds);
    mc->itemIds.clear();
#ifdef _WIN32
    if (!mc->ownedByParent && mc->hmenu != NULL) {
        DestroyMenu(mc->hmenu);
        mc->hmenu = NULL;
    }
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_notificationShow(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* title = zera_asCString(args[0]);
    const char* message = zera_asCString(args[1]);
    if (title == NULL || message == NULL) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "Notification title and message must be strings.");
    }
#ifdef _WIN32
    bool sound = zera_asBool(args[3]);
    double timeoutSec = zera_isNumber(args[5]) ? zera_asNumber(args[5]) : 5.0;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(NOTIFYICONDATAW);
    {
        std::lock_guard<std::mutex> lock(g_wvCtxMutex);
        if (!g_wvContexts.empty()) nid.hWnd = wv_getHwnd(g_wvContexts.begin()->second->wv);
    }
    nid.uID = 8888;
    nid.uFlags = NIF_INFO | NIF_ICON;
    nid.dwInfoFlags = NIIF_INFO;
    if (!sound) nid.dwInfoFlags |= NIIF_NOSOUND;
    nid.uTimeout = (UINT)(timeoutSec * 1000.0);
    nid.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wcsncpy(nid.szInfoTitle, wv_utf8ToWide(title).c_str(), 63); nid.szInfoTitle[63] = L'\0';
    wcsncpy(nid.szInfo, wv_utf8ToWide(message).c_str(), 255); nid.szInfo[255] = L'\0';
    Shell_NotifyIconW(NIM_ADD, &nid);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
#endif
    *out = zera_valBool(true);
    return true;
}

#ifdef _WIN32
static LRESULT CALLBACK wv_trayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_ZERA_TRAYICON) {
        if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
            WvWindowContext* first = NULL;
            {
                std::lock_guard<std::mutex> lock(g_wvCtxMutex);
                if (!g_wvContexts.empty()) first = g_wvContexts.begin()->second;
            }
            if (first != NULL && first->wv != NULL) {
                HWND mainHwnd = wv_getHwnd(first->wv);
                if (mainHwnd != NULL) {
                    ShowWindow(mainHwnd, SW_SHOW);
                    ShowWindow(mainHwnd, SW_RESTORE);
                    SetForegroundWindow(mainHwnd);
                    SetFocus(mainHwnd);
                }
            }
        } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
            WvTrayContext* tc = NULL;
            {
                std::lock_guard<std::mutex> lock(g_wvTrayMutex);
                auto it = g_wvTrays.find((int)wParam);
                if (it != g_wvTrays.end()) tc = it->second;
            }
            if (tc != NULL && tc->hmenu != NULL) {
                POINT pt;
                GetCursorPos(&pt);
                SetForegroundWindow(hwnd);
                TrackPopupMenu(tc->hmenu, TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
                PostMessageW(hwnd, WM_NULL, 0, 0);
            }
        }
        return 0;
    } else if (msg == WM_COMMAND) {
        WvWindowContext* first = NULL;
        {
            std::lock_guard<std::mutex> lock(g_wvCtxMutex);
            if (!g_wvContexts.empty()) first = g_wvContexts.begin()->second;
        }
        if (first != NULL) wv_menuHandleCommand(first, (int)LOWORD(wParam));
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
#endif

static void wv_destroyTrayContext(WvTrayContext* tc) {
    if (tc == NULL || tc->destroyed) return;
    tc->destroyed = true;
#ifdef _WIN32
    {
        std::lock_guard<std::mutex> lock(g_wvTrayMutex);
        g_wvTrays.erase(tc->id);
    }
    if (tc->active) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(NOTIFYICONDATAW);
        nid.hWnd = tc->hwnd;
        nid.uID = (UINT)tc->id;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        tc->active = false;
    }
    if (tc->hwnd != NULL) { DestroyWindow(tc->hwnd); tc->hwnd = NULL; }
    if (tc->hicon != NULL) { DestroyIcon(tc->hicon); tc->hicon = NULL; }
#endif
}

static void wv_trayFinalizer(zeraVM* vm, void* data) {
    (void)vm;
    WvTrayContext* tc = (WvTrayContext*)data;
    wv_destroyTrayContext(tc);
    delete tc;
}

static bool wv_getTray(zeraVM* vm, zeraValue val, WvTrayContext** outTray) {
    if (!zera_isHandle(val, "webview.Tray")) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "Expected a valid webview.Tray handle.");
    }
    WvTrayContext* tc = (WvTrayContext*)zera_asHandleData(val);
    if (tc == NULL || tc->destroyed) {
        return zera_throwError(vm, ZERA_ERR_VALUE, "Tray handle has been destroyed.");
    }
    *outTray = tc;
    return true;
}

static bool wv_trayCreate(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* tooltip = zera_asCString(args[0]);
    const char* iconPath = zera_asCString(args[1]);
    if (tooltip == NULL || iconPath == NULL) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "Tray tooltip and iconPath must be strings.");
    }
    WvTrayContext* tc = new WvTrayContext();
    tc->tooltip = tooltip;
    tc->active = false;
    tc->destroyed = false;
#ifdef _WIN32
    tc->id = g_wvNextTrayId++;
    tc->hmenu = NULL;
    tc->hicon = NULL;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = wv_trayWndProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"ZeraWebviewTrayClass";
    RegisterClassExW(&wc);

    tc->hwnd = CreateWindowExW(0, L"ZeraWebviewTrayClass", L"ZeraTrayMsgWin",
                               0, 0, 0, 0, 0, HWND_MESSAGE, NULL, GetModuleHandleW(NULL), NULL);
    if (iconPath[0] != '\0') {
        tc->hicon = (HICON)LoadImageW(NULL, wv_utf8ToWide(iconPath).c_str(), IMAGE_ICON,
                                      0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE);
    }
    if (tc->hicon == NULL) tc->hicon = LoadIcon(NULL, IDI_APPLICATION);

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(NOTIFYICONDATAW);
    nid.hWnd = tc->hwnd;
    nid.uID = (UINT)tc->id;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_ZERA_TRAYICON;
    nid.hIcon = tc->hicon;
    wcsncpy(nid.szTip, wv_utf8ToWide(tooltip).c_str(), 127); nid.szTip[127] = L'\0';
    if (Shell_NotifyIconW(NIM_ADD, &nid)) tc->active = true;

    std::lock_guard<std::mutex> lock(g_wvTrayMutex);
    g_wvTrays[tc->id] = tc;
#endif
    *out = zera_valHandle(vm, tc, "webview.Tray", wv_trayFinalizer);
    return true;
}

static bool wv_traySetIcon(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvTrayContext* tc = NULL;
    if (!wv_getTray(vm, args[0], &tc)) return false;
    const char* iconPath = zera_asCString(args[1]);
    if (iconPath == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "iconPath must be a string.");
#ifdef _WIN32
    if (tc->active) {
        HICON newIcon = (HICON)LoadImageW(NULL, wv_utf8ToWide(iconPath).c_str(), IMAGE_ICON,
                                          0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE);
        if (newIcon != NULL) {
            if (tc->hicon != NULL) DestroyIcon(tc->hicon);
            tc->hicon = newIcon;
            NOTIFYICONDATAW nid{};
            nid.cbSize = sizeof(NOTIFYICONDATAW);
            nid.hWnd = tc->hwnd;
            nid.uID = (UINT)tc->id;
            nid.uFlags = NIF_ICON;
            nid.hIcon = tc->hicon;
            Shell_NotifyIconW(NIM_MODIFY, &nid);
        }
    }
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_traySetMenu(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvTrayContext* tc = NULL;
    WvMenuContext* mc = NULL;
    if (!wv_getTray(vm, args[0], &tc)) return false;
    if (!wv_getMenu(vm, args[1], &mc)) return false;
#ifdef _WIN32
    std::lock_guard<std::mutex> lock(g_wvTrayMutex);
    tc->hmenu = mc->hmenu;
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_traySetTooltip(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvTrayContext* tc = NULL;
    if (!wv_getTray(vm, args[0], &tc)) return false;
    const char* tip = zera_asCString(args[1]);
    if (tip == NULL) return zera_throwError(vm, ZERA_ERR_TYPE, "tooltip must be a string.");
    tc->tooltip = tip;
#ifdef _WIN32
    if (tc->active) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(NOTIFYICONDATAW);
        nid.hWnd = tc->hwnd;
        nid.uID = (UINT)tc->id;
        nid.uFlags = NIF_TIP;
        wcsncpy(nid.szTip, wv_utf8ToWide(tip).c_str(), 127); nid.szTip[127] = L'\0';
        Shell_NotifyIconW(NIM_MODIFY, &nid);
    }
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_trayDestroy(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvTrayContext* tc = NULL;
    if (!wv_getTray(vm, args[0], &tc)) return false;
    wv_destroyTrayContext(tc);
    *out = zera_valNull();
    return true;
}

static bool wv_trayShowBalloon(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    WvTrayContext* tc = NULL;
    if (!wv_getTray(vm, args[0], &tc)) return false;
    const char* title = zera_asCString(args[1]);
    const char* message = zera_asCString(args[2]);
    if (title == NULL || message == NULL) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "Balloon title and message must be strings.");
    }
#ifdef _WIN32
    double sec = zera_isNumber(args[3]) ? zera_asNumber(args[3]) : 5.0;
    if (tc->active) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(NOTIFYICONDATAW);
        nid.hWnd = tc->hwnd;
        nid.uID = (UINT)tc->id;
        nid.uFlags = NIF_INFO;
        nid.dwInfoFlags = NIIF_INFO;
        nid.uTimeout = (UINT)(sec * 1000.0);
        wcsncpy(nid.szInfoTitle, wv_utf8ToWide(title).c_str(), 63); nid.szInfoTitle[63] = L'\0';
        wcsncpy(nid.szInfo, wv_utf8ToWide(message).c_str(), 255); nid.szInfo[255] = L'\0';
        Shell_NotifyIconW(NIM_MODIFY, &nid);
    }
#endif
    *out = zera_valNull();
    return true;
}

bool wv_registerMenuTray(zeraVM* vm, zeraObjModule* mod) {
    static const zeraModuleEntry entries[] = {
        ZERA_MODULE_FN("menuCreate",       wv_menuCreate,       1),
        ZERA_MODULE_FN("menuCreateSubmenu",wv_menuCreateSubmenu,2),
        ZERA_MODULE_FN("menuAddSeparator", wv_menuAddSeparator, 1),
        ZERA_MODULE_FN("menuAddItem",      wv_menuAddItem,      3),
        ZERA_MODULE_FN("menuSetCallback",  wv_menuSetCallback,  3),
        ZERA_MODULE_FN("menuPopup",        wv_menuPopup,        2),
        ZERA_MODULE_FN("menuDestroy",      wv_menuDestroy,      1),
        ZERA_MODULE_FN("notificationShow", wv_notificationShow, 6),
        ZERA_MODULE_FN("trayCreate",       wv_trayCreate,       2),
        ZERA_MODULE_FN("traySetIcon",      wv_traySetIcon,      2),
        ZERA_MODULE_FN("traySetMenu",      wv_traySetMenu,      2),
        ZERA_MODULE_FN("traySetTooltip",   wv_traySetTooltip,   2),
        ZERA_MODULE_FN("trayDestroy",      wv_trayDestroy,      1),
        ZERA_MODULE_FN("trayShowBalloon",  wv_trayShowBalloon,  4),
    };
    return zera_moduleExportEntries(vm, mod, entries, (int)(sizeof(entries) / sizeof(entries[0])));
}
