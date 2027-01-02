#pragma once

#define WEBVIEW_STATIC
#define WEBVIEW_HEADER
#include "vendor/webview.h"

#include <zera.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
struct ICoreWebView2;
struct ICoreWebView2Controller;
#endif

namespace zwv {

constexpr const char* kWinHandleTag  = "webview.Window";
constexpr const char* kMenuHandleTag = "webview.Menu";
constexpr const char* kTrayHandleTag = "webview.Tray";

struct PendingEval {
    int64_t     id = 0;
    std::string script;
    int         futurePin = -1;
};

struct RequestRoute {
    std::string pattern;
    int         callbackPin = -1;
};

struct FolderMapping {
    std::string host;
    std::string folder;
};

struct BindCookie {
    int64_t     winId = 0;
    std::string fnName;
};

struct BoundFn {
    std::string name;
    int         callbackPin = -1;
};

struct WinEntry {
    int64_t     id = 0;
    webview_t   wv = nullptr;
    bool        closed = false;
    bool        destroying = false;
    bool        deferredDestroy = false;
    bool        ready = false;

    std::string title = "Zera App";
    int         width = 960;
    int         height = 640;
    int         minWidth = 0;
    int         minHeight = 0;
    int         maxWidth = 0;
    int         maxHeight = 0;
    bool        resizable = true;
    bool        frameless = false;
    bool        darkMode = false;
    bool        fullscreen = false;
    bool        alwaysOnTop = false;
    bool        visible = true;
    bool        contextMenuEnabled = true;
    bool        devToolsEnabled = false;
    bool        statusBarEnabled = true;
    bool        acceleratorKeysEnabled = true;
    bool        muted = false;
    bool        sandbox = false;
    bool        blockExternal = false;
    bool        allowFileNavigation = true;
    bool        allowDataNavigation = true;
    bool        allowSubframeIpc = false;
    bool        internalHtmlPending = false;
    bool        safeErrors = false;
    bool        trustedOriginsEnabled = false;
    double      zoomFactor = 1.0;
    std::string userAgent;
    bool        hasBgColor = false;
    uint8_t     bgR = 255, bgG = 255, bgB = 255, bgA = 255;

    // Pinned Zera callbacks (`-1` when unset).
    int onReadyPin    = -1;
    int onLoadPin     = -1;
    int onNavigatePin = -1;
    int onTitlePin    = -1;
    int onMovePin     = -1;
    int onResizePin   = -1;
    int onFocusPin    = -1;
    int onBlurPin     = -1;
    int onMaximizePin = -1;
    int onMinimizePin = -1;
    int onRestorePin  = -1;
    int onClosePin    = -1;
    int onNewWindowPin  = -1;
    int onDownloadPin   = -1;
    int onPermissionPin = -1;
    int onFileDropPin   = -1;
    int watchCallbackPin = -1;

    // Optional Zera async-task awaiter helper for async `bind()` callbacks: `fn(seq, task)`.
    int asyncBindHelperPin = -1;

    std::vector<int>                    readyFuturePins;
    std::vector<int>                    runFuturePins;
    std::vector<PendingEval>            queuedEvals;
    std::vector<std::string>            queuedCss;
    std::unordered_map<std::string, int> boundPins;
    std::unordered_map<std::string, std::unique_ptr<BindCookie>> bindCookies;
    std::vector<RequestRoute>           requestRoutes;
    std::vector<FolderMapping>          folderMappings;
    std::vector<std::string>            trustedOrigins;
    std::vector<std::string>            allowedUrls;
    int64_t                             nextEvalSeq = 1;
    std::unordered_map<int64_t, int>    pendingEvalPins;
#ifndef _WIN32
    std::string                         queuedHtml;
    std::string                         queuedUrl;
    int                                 watchFd = -1;
    int                                 watchDirFd = -1;
    std::string                         watchFolderPath;
    uint64_t                            watchLastMs = 0;
#endif

#ifdef _WIN32
    HWND  hwnd = nullptr;
    bool  subclassInstalled = false;
    HICON customIcon = nullptr;
    DWORD savedStyle = 0;
    DWORD savedExStyle = 0;
    RECT  savedRect = {0, 0, 0, 0};

    ICoreWebView2*           coreWebView = nullptr;
    ICoreWebView2Controller* controller = nullptr;
    bool                     comEventsAttached = false;
    int64_t                  navStartingToken = 0;
    int64_t                  navCompletedToken = 0;
    int64_t                  titleChangedToken = 0;
    int64_t                  webResourceToken = 0;
    int64_t                  newWindowToken = 0;
    int64_t                  permissionToken = 0;
    int64_t                  downloadToken = 0;
    int64_t                  webMessageToken = 0;
    HANDLE                   watchHandle = INVALID_HANDLE_VALUE;
    std::string              watchFolderPath;
    uint64_t                 watchLastMs = 0;
#endif
};

struct WinHandleBox  { int64_t id; };
struct MenuHandleBox { int64_t id; };
struct TrayHandleBox { int64_t id; };

struct RuntimeState {
    zeraVM* vm = nullptr;
    int     loopHookId = -1;
    int64_t nextId = 1;
    bool    quitRequested = false;

    // Optional pinned Zera `json.encode` function and client bridge script.
    int         jsonEncodePin = -1;
    std::string bridgeJs;

    std::unordered_map<int64_t, std::unique_ptr<WinEntry>> windows;
#ifdef _WIN32
    std::unordered_map<HWND, int64_t> hwndToWinId;
#endif
    std::vector<int> appRunFuturePins;

    // Queued closures posted asynchronously to run on VM thread inside loop tick.
    std::vector<std::function<void()>> mainQueue;
};

RuntimeState& rt();

// Lifecycle & event loop integration
void wvEnsureRuntime(zeraVM* vm);
void wvPumpTick(int maxWaitMs, bool* outDidWork);
bool wvPlatformTick();
bool wvHasPendingWork();
void wvCleanupAll();

// Pin helpers (`-1` sentinel; valid Zera pins start at 0)
int       wvPin(zeraVM* vm, zeraValue val);
void      wvReplacePin(zeraVM* vm, int& slot, zeraValue val);
void      wvUnpin(zeraVM* vm, int& slot);
zeraValue wvGetPin(zeraVM* vm, int slot);

// Safe VM calls & future helpers (never passes NULL `out`)
bool wvCall(zeraVM* vm, zeraValue callee, int argc, zeraValue* args, zeraValue* out = nullptr);
bool wvCallPin(zeraVM* vm, int pinId, int argc, zeraValue* args, zeraValue* out = nullptr);
void wvResolveAndUnpin(zeraVM* vm, int& pinSlot, zeraValue val);
void wvRejectMsgAndUnpin(zeraVM* vm, int& pinSlot, const std::string& msg);

// Window lookup & disposal
WinEntry* wvFindWindow(int64_t id);
void      wvFinalizeWindowCleanup(WinEntry* entry);
void      wvCloseAllWindows();

// JSON <-> Zera conversion
bool        wvJsonParseToZera(zeraVM* vm, const std::string& json, zeraValue* out);
std::string wvZeraToJson(zeraVM* vm, zeraValue val);
std::string wvJsonQuote(const std::string& s);

// UTF-8 / UTF-16 helpers (Windows)
#ifdef _WIN32
std::wstring wvUtf8ToWide(const std::string& s);
std::string  wvWideToUtf8(const std::wstring& w);
#endif

// Map / Argument extraction helpers
bool        wvExpectIntArg(zeraVM* vm, zeraValue v, const char* name, int64_t* out);
bool        wvExpectNumArg(zeraVM* vm, zeraValue v, const char* name, double* out);
bool        wvExpectStrArg(zeraVM* vm, zeraValue v, const char* name, std::string& out);
bool        wvMapBool(zeraValue map, const char* key, bool fallback);
int         wvMapInt(zeraValue map, const char* key, int fallback);
double      wvMapDouble(zeraValue map, const char* key, double fallback);
std::string wvMapStr(zeraValue map, const char* key, const std::string& fallback);

// OS UI subsystem cleanup hooks (implemented in wv_os_ui.cpp)
void wvCleanupAllMenus();
void wvCleanupAllTrays();
bool wvHasActiveTrays();
void wvCleanupMutexes();

// Registration tables from modular translation units
void wvRegisterWindowFns(std::vector<zeraModuleEntry>& out);
void wvRegisterOsUiFns(std::vector<zeraModuleEntry>& out);

} // namespace zwv
