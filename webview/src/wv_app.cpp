#include "wv_common.h"

#ifdef _WIN32
static HANDLE g_wvSingleInstanceMutex = NULL;

struct WvFocusTarget {
    std::wstring title;
    HWND foundHwnd;
};

static BOOL CALLBACK wv_enumFocusProc(HWND hwnd, LPARAM lParam) {
    WvFocusTarget* target = (WvFocusTarget*)lParam;
    if (!IsWindowVisible(hwnd)) return TRUE;
    wchar_t buf[512];
    int len = GetWindowTextW(hwnd, buf, 512);
    if (len > 0 && wcsstr(buf, target->title.c_str()) != NULL) {
        target->foundHwnd = hwnd;
        return FALSE;
    }
    return TRUE;
}
#endif

static bool wv_appRun(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)vm; (void)argc; (void)args;
    WvWindowContext* active = NULL;
    {
        std::lock_guard<std::mutex> lock(g_wvCtxMutex);
        if (!g_wvContexts.empty()) active = g_wvContexts.begin()->second;
    }
    if (active != NULL && active->wv != NULL) {
        g_wvActiveRunId = active->id;
        webview_run(active->wv);
        g_wvActiveRunId = -1;
        if (active->deferredDestroy && !active->destroyed) {
            wv_destroyWindowContext(active);
        }
    }
    *out = zera_valNull();
    return true;
}

static bool wv_appTick(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)vm; (void)argc; (void)args;
#ifdef _WIN32
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            *out = zera_valBool(false);
            return true;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
#elif defined(__linux__)
    while (gtk_events_pending()) {
        gtk_main_iteration_do(FALSE);
    }
#endif
    std::lock_guard<std::mutex> lock(g_wvCtxMutex);
    *out = zera_valBool(!g_wvContexts.empty());
    return true;
}

static bool wv_appQuit(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)vm; (void)argc; (void)args;
    std::vector<webview_t> handles;
    {
        std::lock_guard<std::mutex> lock(g_wvCtxMutex);
        for (auto& kv : g_wvContexts) {
            if (kv.second != NULL && kv.second->wv != NULL && !kv.second->destroyed) {
                handles.push_back(kv.second->wv);
            }
        }
    }
    for (webview_t wv : handles) {
        webview_terminate(wv);
    }
#ifdef _WIN32
    if (g_wvSingleInstanceMutex != NULL) {
        CloseHandle(g_wvSingleInstanceMutex);
        g_wvSingleInstanceMutex = NULL;
    }
    PostQuitMessage(0);
#endif
    *out = zera_valNull();
    return true;
}

static bool wv_appRequestSingleInstanceLock(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (!zera_isString(args[0])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "appId must be a string.");
    }
#ifdef _WIN32
    if (g_wvSingleInstanceMutex != NULL) {
        *out = zera_valBool(true);
        return true;
    }
    const char* appId = zera_asCString(args[0]);
    std::wstring clean;
    for (const char* p = appId; p != NULL && *p != '\0'; ++p) {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
            (*p >= '0' && *p <= '9') || *p == '_' || *p == '-') {
            clean += (wchar_t)*p;
        } else {
            clean += L'_';
        }
    }
    std::wstring name = L"Local\\ZeraWebView_" + clean;
    HANDLE hMutex = CreateMutexW(NULL, TRUE, name.c_str());
    if (hMutex == NULL || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex != NULL) CloseHandle(hMutex);
        *out = zera_valBool(false);
        return true;
    }
    g_wvSingleInstanceMutex = hMutex;
#endif
    *out = zera_valBool(true);
    return true;
}

static bool wv_appFocusExistingInstance(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (!zera_isString(args[0])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "title must be a string.");
    }
#ifdef _WIN32
    std::wstring wTitle = wv_utf8ToWide(zera_asCString(args[0]));
    HWND hwnd = FindWindowW(NULL, wTitle.c_str());
    if (hwnd == NULL && !wTitle.empty()) {
        WvFocusTarget target = { wTitle, NULL };
        EnumWindows(wv_enumFocusProc, (LPARAM)&target);
        hwnd = target.foundHwnd;
    }
    if (hwnd != NULL) {
        ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(hwnd);
        SetFocus(hwnd);
        *out = zera_valBool(true);
        return true;
    }
#endif
    *out = zera_valBool(false);
    return true;
}

static void wv_loopTickHook(zeraVM* vm, void* userData, int maxWaitMs, bool* outDidWork) {
    (void)vm; (void)userData; (void)maxWaitMs;
    bool didWork = false;
#ifdef _WIN32
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        didWork = true;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
#elif defined(__linux__)
    while (gtk_events_pending()) {
        didWork = true;
        gtk_main_iteration_do(FALSE);
    }
#endif
    if (outDidWork != NULL) *outDidWork = didWork;
}

static bool wv_loopPendingHook(void* userData) {
    (void)userData;
    std::lock_guard<std::mutex> lock(g_wvCtxMutex);
    return !g_wvContexts.empty();
}

static bool wv_appAttachLoop(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    int hookId = zera_loopAddHook(vm, wv_loopTickHook, wv_loopPendingHook, NULL, NULL);
    *out = zera_valInt(vm, hookId);
    return true;
}

static bool wv_appDetachLoop(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int64_t hookId = 0;
    if (!zera_tryAsInt(args[0], &hookId)) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "hookId must be an integer.");
    }
    zera_loopRemoveHook(vm, (int)hookId);
    *out = zera_valNull();
    return true;
}

bool wv_registerApp(zeraVM* vm, zeraObjModule* mod) {
    static const zeraModuleEntry entries[] = {
        ZERA_MODULE_FN("appRun",                       wv_appRun,                       0),
        ZERA_MODULE_FN("appTick",                      wv_appTick,                      0),
        ZERA_MODULE_FN("appQuit",                      wv_appQuit,                      0),
        ZERA_MODULE_FN("appAttachLoop",                wv_appAttachLoop,                0),
        ZERA_MODULE_FN("appDetachLoop",                wv_appDetachLoop,                1),
        ZERA_MODULE_FN("appRequestSingleInstanceLock", wv_appRequestSingleInstanceLock, 1),
        ZERA_MODULE_FN("appFocusExistingInstance",     wv_appFocusExistingInstance,     1),
    };
    return zera_moduleExportEntries(vm, mod, entries, (int)(sizeof(entries) / sizeof(entries[0])));
}
