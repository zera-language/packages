#ifndef ZERA_WEBVIEW_COMMON_H
#define ZERA_WEBVIEW_COMMON_H

#define ZERA_WEBVIEW_VERSION "1.0.0"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

extern "C" {
#include "zera.h"
}

#define WEBVIEW_STATIC
#define WEBVIEW_HEADER
#include "vendor/webview.h"

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #include <dwmapi.h>
  #include <shlobj.h>
  #include <shellapi.h>
  #include <commdlg.h>
  #include "vendor/WebView2.h"
#elif defined(__linux__)
  #include <gtk/gtk.h>
#endif

struct WvWindowContext {
    int id;
    webview_t wv;
    zeraVM* vm;

    // Pinned Zera callbacks (-1 when unset).
    int dispatcherPin;
    int closePin;
    int errorPin;
    int movePin;
    int resizePin;
    int focusPin;
    int blurPin;
    int maximizePin;
    int minimizePin;
    int restorePin;
    int navigatePin;
    int titlePin;
    int loadPin;

    std::string currentUrl;
    double zoomLevel;
    bool hasNavigated;
    bool canGoForward;
    bool isFullscreen;
    bool isFrameless;
    bool deferredDestroy;
    bool destroyed;
    std::vector<int> menuItemIds;

#ifdef _WIN32
    WINDOWPLACEMENT savedPlacement;
    LONG savedStyle;
    LONG savedExStyle;
    WNDPROC originalWndproc;
    HICON lastIconSmall;
    HICON lastIconBig;
    int lastSizeType;
    EventRegistrationToken navCompletedToken;
    void* navEventHandler;
#endif

    WvWindowContext()
        : id(0), wv(nullptr), vm(nullptr),
          dispatcherPin(-1), closePin(-1), errorPin(-1),
          movePin(-1), resizePin(-1), focusPin(-1), blurPin(-1),
          maximizePin(-1), minimizePin(-1), restorePin(-1),
          navigatePin(-1), titlePin(-1), loadPin(-1),
          zoomLevel(1.0), hasNavigated(false), canGoForward(false),
          isFullscreen(false), isFrameless(false),
          deferredDestroy(false), destroyed(false)
#ifdef _WIN32
        , savedStyle(0), savedExStyle(0), originalWndproc(nullptr),
          lastIconSmall(nullptr), lastIconBig(nullptr),
          lastSizeType(SIZE_RESTORED), navCompletedToken{0}, navEventHandler(nullptr)
#endif
    {
#ifdef _WIN32
        memset(&savedPlacement, 0, sizeof(savedPlacement));
#endif
    }
};

// Shared window registry & active message-loop tracking.
extern std::mutex g_wvCtxMutex;
extern std::unordered_map<int, WvWindowContext*> g_wvContexts;
extern int g_wvNextWinId;
extern int g_wvActiveRunId;

// UTF-8 / UTF-16 helpers.
#ifdef _WIN32
std::wstring wv_utf8ToWide(const char* utf8Str);
std::string  wv_wideToUtf8(const wchar_t* wideStr);
void         wv_pumpMessages(void);
HWND         wv_getHwnd(webview_t wv);
#endif

// Zera handle, pinning & callback helpers.
bool wv_getWindow(zeraVM* vm, zeraValue handleVal, WvWindowContext** outCtx);
void wv_setPin(zeraVM* vm, int* pinSlot, zeraValue callback);
void wv_clearPin(zeraVM* vm, int* pinSlot);
bool wv_invoke0(WvWindowContext* ctx, int pinId, zeraValue* out = nullptr);
void wv_invoke2Num(WvWindowContext* ctx, int pinId, double a, double b);
void wv_invokeStr(WvWindowContext* ctx, int pinId, const char* text);
std::string wv_valueToJson(zeraVM* vm, zeraValue val);

// Window lifecycle & menu command dispatch.
void wv_hookWindowProc(WvWindowContext* ctx);
void wv_destroyWindowContext(WvWindowContext* ctx);
void wv_windowFinalizer(zeraVM* vm, void* data);
void wv_attachNavCompleted(WvWindowContext* ctx);
void wv_detachNavCompleted(WvWindowContext* ctx);
void wv_menuHandleCommand(WvWindowContext* ctx, int itemId);
void wv_releaseWindowMenuItems(zeraVM* vm, const std::vector<int>& itemIds);

// Module registration entrypoints.
bool wv_registerApp(zeraVM* vm, zeraObjModule* mod);
bool wv_registerWindow(zeraVM* vm, zeraObjModule* mod);
bool wv_registerCallbacks(zeraVM* vm, zeraObjModule* mod);
bool wv_registerDialogs(zeraVM* vm, zeraObjModule* mod);
bool wv_registerMenuTray(zeraVM* vm, zeraObjModule* mod);

#endif /* ZERA_WEBVIEW_COMMON_H */
