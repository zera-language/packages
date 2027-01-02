#pragma once

#include "wv_runtime.h"

#include <string>
#include <vector>

namespace zwv {

// ---------- Shared Callbacks & Policy Gate (implemented once in wv_window.cpp) ----------

bool        wvBackendIsNavigationAllowed(WinEntry* win, const std::string& url);
bool        wvBackendCheckNavigation(WinEntry* win, const std::string& url);
void        wvBackendNotifyLoad(WinEntry* win, const std::string& url, bool ok);
void        wvBackendNotifyTitle(WinEntry* win, const std::string& title);
std::string wvBackendNotifyNewWindow(WinEntry* win, const std::string& url, bool userInitiated);
int         wvBackendCheckPermission(WinEntry* win, const std::string& origin,
                                     const std::string& kind, bool userInitiated);
void        wvBackendNotifyFileDrop(WinEntry* win, const std::vector<std::string>& paths);
void        wvBackendNotifyMove(WinEntry* win, int x, int y);
void        wvBackendNotifyResize(WinEntry* win, int width, int height);
void        wvBackendNotifyFocus(WinEntry* win, bool focused);
void        wvBackendNotifyWindowState(WinEntry* win, const char* eventName);
bool        wvBackendNotifyClose(WinEntry* win);
void        wvBackendNotifyWatchTrigger(WinEntry* win);
void        wvBackendMarkReadyAndDrain(WinEntry* win);

// Dispatches an intercepted request through `win->requestRoutes`.
// Returns true if a route produced a synthetic response.
bool wvBackendDispatchRequest(WinEntry* win, const std::string& method, const std::string& uri,
                              int& outStatus, std::string& outRawHeaders,
                              std::string& outContentType, std::string& outBody);

// Resolves a virtual-host URL from `win->folderMappings` safely within the mapped directory root.
bool wvBackendResolveMappedFile(WinEntry* win, const std::string& url,
                                 std::string& outBytes, std::string& outMimeType);

// ---------- Platform Backend Operations (implemented in wv_backend_win / linux / mac) ----------

void wvBackendInitWindow(WinEntry* entry, zeraValue opts, int minW, int minH, int maxW, int maxH,
                         bool frameless, bool resizable, bool darkMode, bool alwaysOnTop,
                         bool fullscreen, bool visible);
void wvBackendAttachReady(WinEntry* e);
void wvBackendCleanupWindow(WinEntry* e);

void wvBackendExecuteScriptAsync(WinEntry* e, const std::string& js, int futurePin);

std::string wvBackendGetUrl(WinEntry* e);
std::string wvBackendGetPageTitle(WinEntry* e);
std::string wvBackendGetTitle(WinEntry* e);
void        wvBackendShow(WinEntry* e);
void        wvBackendHide(WinEntry* e);
void        wvBackendFocus(WinEntry* e);
bool        wvBackendIsVisible(WinEntry* e);
bool        wvBackendIsFocused(WinEntry* e);
void        wvBackendGetSize(WinEntry* e, int& outW, int& outH);
void        wvBackendSetSize(WinEntry* e, int w, int h);
void        wvBackendSetMinMaxSize(WinEntry* e);
void        wvBackendGetPosition(WinEntry* e, int& outX, int& outY);
void        wvBackendSetPosition(WinEntry* e, int x, int y);
void        wvBackendCenter(WinEntry* e);
void        wvBackendSetResizable(WinEntry* e);
void        wvBackendMinimize(WinEntry* e);
void        wvBackendMaximize(WinEntry* e);
void        wvBackendRestore(WinEntry* e);
bool        wvBackendIsMinimized(WinEntry* e);
bool        wvBackendIsMaximized(WinEntry* e);
void        wvBackendSetFullscreen(WinEntry* e, bool fs);
void        wvBackendSetAlwaysOnTop(WinEntry* e);
void        wvBackendFlash(WinEntry* e, bool active);
void        wvBackendStartDrag(WinEntry* e);
void        wvBackendScreen(WinEntry* e, int& sw, int& sh, int& ww, int& wh);
void        wvBackendSetDarkMode(WinEntry* e);
void        wvBackendSetOpacity(WinEntry* e, double alpha);
bool        wvBackendSetIcon(WinEntry* e, const std::string& path, std::string& errOut);

void wvBackendServeFolder(WinEntry* e, const std::string& host, const std::string& dir);
void wvBackendAddRequestFilter(WinEntry* e, const std::string& pattern);
void wvBackendReload(WinEntry* e);
void wvBackendStop(WinEntry* e);
void wvBackendBack(WinEntry* e);
void wvBackendForward(WinEntry* e);
bool wvBackendCanGoBack(WinEntry* e);
bool wvBackendCanGoForward(WinEntry* e);
double wvBackendGetZoom(WinEntry* e);
void   wvBackendSetZoom(WinEntry* e);
void   wvBackendApplySettings(WinEntry* e);
void   wvBackendOpenDevTools(WinEntry* e);
void   wvBackendClearCache(WinEntry* e);
void   wvBackendClearCookies(WinEntry* e);
bool   wvBackendIsMuted(WinEntry* e);

void wvBackendScreenshotAsync(WinEntry* e, const std::string& path, const std::string& fmt, int futurePin);
void wvBackendPrintToPdfAsync(WinEntry* e, const std::string& path, zeraValue opts, int futurePin);
void wvBackendClearBrowsingDataAsync(WinEntry* e, const std::string& kind, int futurePin);
void wvBackendCookiesAsync(WinEntry* e, const std::string& url, int futurePin);
void wvBackendSetCookie(WinEntry* e, const std::string& name, const std::string& value,
                        const std::string& domain, const std::string& path,
                        bool httpOnly, bool secure);
void wvBackendDeleteCookies(WinEntry* e, const std::string& name, const std::string& url);

bool wvBackendWatchFolder(WinEntry* e, const std::string& dir, std::string& errOut);
void wvBackendUnwatchFolder(WinEntry* e);
bool wvBackendPollWatchers();

bool wvBackendIsAvailable();
void wvBackendRuntimeInfo(bool& avail, std::string& rtVer, std::string& engine, std::string& plat);

// Environment helper called before webview_create for custom userDataFolder isolation
struct UserDataEnvGuard {
#ifdef _WIN32
    bool         hadPrev = false;
    std::wstring prevVal;
    bool         modified = false;
#endif
    explicit UserDataEnvGuard(const std::string& userDataFolder);
    ~UserDataEnvGuard();
};

#ifdef __APPLE__
void        wvOsUiInvokeMenuCmd(int64_t cmdId);
void        wvOsUiSyncCheckMenu(int64_t cmdId, bool checked);
void        wvOsUiInvokeTrayClick(int64_t trayId);

void*       wvMacMenuCreate();
void        wvMacMenuDestroy(void* menu);
void*       wvMacMenuAddItem(void* menu, int64_t cmdId, const std::string& label, bool checkable, bool checked);
void        wvMacMenuSetChecked(void* item, bool checked);
void        wvMacMenuAddSeparator(void* menu);
void        wvMacMenuAddSubmenu(void* parentMenu, const std::string& label, void* childMenu);
void        wvMacMenuPopup(void* menu, WinEntry* owner);

void*       wvMacTrayCreate(int64_t trayId, const std::string& tooltip, const std::string& iconPath);
void        wvMacTrayDestroy(void* tray);
void        wvMacTraySetIcon(void* tray, const std::string& path);
void        wvMacTraySetTooltip(void* tray, const std::string& tip);
void        wvMacTraySetMenu(void* tray, void* menu);

std::string wvMacMessageBox(const std::string& title, const std::string& msg,
                            const std::string& type, const std::string& buttons);
bool        wvMacFileDialog(const std::string& title, const std::string& defaultDir,
                            const std::string& defaultName, const std::vector<std::string>& exts,
                            bool saveMode, bool multi, bool folder,
                            std::vector<std::string>& outPaths);
bool        wvMacPickColor(const std::string& initialHex, std::string& outHex);
bool        wvMacNotify(const std::string& title, const std::string& body);
bool        wvMacFocusWindow(WinEntry* win);
#endif

} // namespace zwv
