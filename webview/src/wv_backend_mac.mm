#ifdef __APPLE__

#import <Cocoa/Cocoa.h>
#import <CoreFoundation/CoreFoundation.h>
#import <WebKit/WebKit.h>

#include "wv_backend.h"
#include "wv_security.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/event.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

@interface ZeraMacMenuTarget : NSObject
@property (nonatomic, assign) int64_t targetId;
@property (nonatomic, assign) BOOL isCheckable;
- (void)onMenuClick:(id)sender;
- (void)onTrayClick:(id)sender;
@end

@implementation ZeraMacMenuTarget
- (void)onMenuClick:(id)sender {
    if (self.isCheckable && [sender isKindOfClass:[NSMenuItem class]]) {
        NSMenuItem* item = (NSMenuItem*)sender;
        NSControlStateValue next = (item.state == NSControlStateValueOn)
            ? NSControlStateValueOff : NSControlStateValueOn;
        item.state = next;
        zwv::wvOsUiSyncCheckMenu(self.targetId, next == NSControlStateValueOn);
    } else {
        zwv::wvOsUiInvokeMenuCmd(self.targetId);
    }
}
- (void)onTrayClick:(id)sender {
    (void)sender;
    zwv::wvOsUiInvokeTrayClick(self.targetId);
}
@end

@interface ZeraWKNavigationDelegate : NSObject <WKNavigationDelegate>
@property (nonatomic, assign) int64_t winId;
@end

@implementation ZeraWKNavigationDelegate
- (void)webView:(WKWebView*)webView
    decidePolicyForNavigationAction:(WKNavigationAction*)navigationAction
    decisionHandler:(void (^)(WKNavigationActionPolicy))decisionHandler {
    zwv::WinEntry* win = zwv::wvFindWindow(self.winId);
    if (!win || win->closed) {
        decisionHandler(WKNavigationActionPolicyCancel);
        return;
    }

    NSURL* nsUrl = navigationAction.request.URL;
    std::string url = nsUrl && nsUrl.absoluteString ? [nsUrl.absoluteString UTF8String] : "";

    if (!navigationAction.targetFrame) {
        bool userInit = (navigationAction.navigationType == WKNavigationTypeLinkActivated);
        std::string act = zwv::wvBackendNotifyNewWindow(win, url, userInit);
        if (act == "navigate" && !url.empty() && zwv::wvBackendCheckNavigation(win, url)) {
            [webView loadRequest:[NSURLRequest requestWithURL:nsUrl]];
        }
        decisionHandler(WKNavigationActionPolicyCancel);
        return;
    }

    // Virtual host mapping -> native WKWebView read access to local directory.
    for (const auto& fm : win->folderMappings) {
        std::string pfxHttps = "https://" + fm.host;
        std::string pfxHttp  = "http://" + fm.host;
        size_t matchLen = 0;
        if (zwv::sec::matchesHostBase(url, pfxHttps)) matchLen = pfxHttps.size();
        else if (zwv::sec::matchesHostBase(url, pfxHttp)) matchLen = pfxHttp.size();
        if (matchLen > 0) {
            std::string rel = (url.size() > matchLen) ? url.substr(matchLen) : "/index.html";
            if (rel == "/" || rel.empty()) rel = "/index.html";
            size_t q = rel.find_first_of("?#");
            if (q != std::string::npos) rel.resize(q);
            std::string candidate = fm.folder + rel;
            char resolvedRoot[PATH_MAX], resolvedFile[PATH_MAX];
            const char* rRoot = realpath(fm.folder.c_str(), resolvedRoot);
            const char* rFile = realpath(candidate.c_str(), resolvedFile);
            if (rRoot && rFile) {
                std::string sRoot(rRoot), sFile(rFile);
                if (sFile == sRoot || (sFile.size() > sRoot.size() &&
                    sFile.compare(0, sRoot.size(), sRoot) == 0 && sFile[sRoot.size()] == '/')) {
                    NSURL* fileUrl = [NSURL fileURLWithPath:[NSString stringWithUTF8String:sFile.c_str()]];
                    NSURL* dirUrl  = [NSURL fileURLWithPath:[NSString stringWithUTF8String:sRoot.c_str()]];
                    [webView loadFileURL:fileUrl allowingReadAccessToURL:dirUrl];
                    decisionHandler(WKNavigationActionPolicyCancel);
                    return;
                }
            }
        }
    }

    // Navigation-level synthetic `onRequest` support on WKWebView.
    if (!win->requestRoutes.empty()) {
        std::string method = navigationAction.request.HTTPMethod
            ? [navigationAction.request.HTTPMethod UTF8String] : "GET";
        int status = 200;
        std::string rawHeaders, ctype, body;
        if (zwv::wvBackendDispatchRequest(win, method, url, status, rawHeaders, ctype, body)) {
            NSData* data = [NSData dataWithBytes:body.data() length:body.size()];
            NSString* mime = [NSString stringWithUTF8String:ctype.c_str()];
            [webView loadData:data MIMEType:(mime ? mime : @"text/html") characterEncodingName:@"UTF-8" baseURL:nsUrl];
            decisionHandler(WKNavigationActionPolicyCancel);
            return;
        }
    }

    if (!zwv::wvBackendCheckNavigation(win, url)) {
        decisionHandler(WKNavigationActionPolicyCancel);
        return;
    }
    decisionHandler(WKNavigationActionPolicyAllow);
}

- (void)webView:(WKWebView*)webView didFinishNavigation:(WKNavigation*)navigation {
    (void)navigation;
    zwv::WinEntry* win = zwv::wvFindWindow(self.winId);
    if (!win || win->closed) return;
    std::string url = webView.URL && webView.URL.absoluteString ? [webView.URL.absoluteString UTF8String] : "";
    zwv::wvBackendNotifyLoad(win, url, true);
    if (webView.title) {
        zwv::wvBackendNotifyTitle(win, [webView.title UTF8String]);
    }
}

- (void)webView:(WKWebView*)webView didFailProvisionalNavigation:(WKNavigation*)navigation withError:(NSError*)error {
    (void)navigation; (void)error;
    zwv::WinEntry* win = zwv::wvFindWindow(self.winId);
    if (!win || win->closed) return;
    std::string url = webView.URL && webView.URL.absoluteString ? [webView.URL.absoluteString UTF8String] : "";
    zwv::wvBackendNotifyLoad(win, url, false);
}
@end

@interface ZeraMacWindowObserver : NSObject
@property (nonatomic, assign) int64_t winId;
@property (nonatomic, assign) NSWindow* window;
@property (nonatomic, strong) ZeraWKNavigationDelegate* navDelegate;
- (void)installObservers:(NSWindow*)win;
- (void)teardown;
@end

@implementation ZeraMacWindowObserver
- (void)installObservers:(NSWindow*)win {
    self.window = win;
    NSNotificationCenter* nc = [NSNotificationCenter defaultCenter];
    [nc addObserver:self selector:@selector(onWillClose:) name:NSWindowWillCloseNotification object:win];
    [nc addObserver:self selector:@selector(onDidMove:) name:NSWindowDidMoveNotification object:win];
    [nc addObserver:self selector:@selector(onDidResize:) name:NSWindowDidResizeNotification object:win];
    [nc addObserver:self selector:@selector(onDidBecomeKey:) name:NSWindowDidBecomeKeyNotification object:win];
    [nc addObserver:self selector:@selector(onDidResignKey:) name:NSWindowDidResignKeyNotification object:win];
    [nc addObserver:self selector:@selector(onDidMini:) name:NSWindowDidMiniaturizeNotification object:win];
    [nc addObserver:self selector:@selector(onDidDemini:) name:NSWindowDidDeminiaturizeNotification object:win];
}
- (void)teardown {
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    self.window = nil;
    self.navDelegate = nil;
}
- (void)onWillClose:(NSNotification*)n {
    (void)n;
    if (zwv::WinEntry* win = zwv::wvFindWindow(self.winId)) {
        zwv::wvBackendNotifyClose(win);
        zwv::wvFinalizeWindowCleanup(win);
    }
}
- (void)onDidMove:(NSNotification*)n {
    (void)n;
    if (zwv::WinEntry* win = zwv::wvFindWindow(self.winId)) {
        if (self.window) {
            NSRect f = [self.window frame];
            zwv::wvBackendNotifyMove(win, static_cast<int>(f.origin.x), static_cast<int>(f.origin.y));
        }
    }
}
- (void)onDidResize:(NSNotification*)n {
    (void)n;
    if (zwv::WinEntry* win = zwv::wvFindWindow(self.winId)) {
        if (self.window) {
            NSRect c = [self.window contentRectForFrameRect:[self.window frame]];
            win->width = static_cast<int>(c.size.width);
            win->height = static_cast<int>(c.size.height);
            zwv::wvBackendNotifyResize(win, win->width, win->height);
        }
    }
}
- (void)onDidBecomeKey:(NSNotification*)n {
    (void)n;
    if (zwv::WinEntry* win = zwv::wvFindWindow(self.winId)) zwv::wvBackendNotifyFocus(win, true);
}
- (void)onDidResignKey:(NSNotification*)n {
    (void)n;
    if (zwv::WinEntry* win = zwv::wvFindWindow(self.winId)) zwv::wvBackendNotifyFocus(win, false);
}
- (void)onDidMini:(NSNotification*)n {
    (void)n;
    if (zwv::WinEntry* win = zwv::wvFindWindow(self.winId)) zwv::wvBackendNotifyWindowState(win, "minimize");
}
- (void)onDidDemini:(NSNotification*)n {
    (void)n;
    if (zwv::WinEntry* win = zwv::wvFindWindow(self.winId)) zwv::wvBackendNotifyWindowState(win, "restore");
}
@end

namespace zwv {

namespace {

static std::unordered_map<int64_t, ZeraMacWindowObserver*>& macObservers() {
    static std::unordered_map<int64_t, ZeraMacWindowObserver*> m;
    return m;
}

static std::vector<ZeraMacMenuTarget*>& macUiTargets() {
    static std::vector<ZeraMacMenuTarget*> v;
    return v;
}

static uint64_t monotonicMs() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000ull + static_cast<uint64_t>(ts.tv_nsec / 1000000ll);
}

static NSWindow* getMacWindow(WinEntry* e) {
    if (!e || !e->wv) return nil;
    return static_cast<NSWindow*>(webview_get_window(e->wv));
}

static WKWebView* getMacWebView(WinEntry* e) {
    if (!e || !e->wv) return nil;
    return static_cast<WKWebView*>(webview_get_native_handle(e->wv, WEBVIEW_NATIVE_HANDLE_KIND_BROWSER_CONTROLLER));
}

static NSString* toNs(const std::string& s) {
    NSString* ns = [NSString stringWithUTF8String:s.c_str()];
    return ns ? ns : @"";
}

} // namespace

UserDataEnvGuard::UserDataEnvGuard(const std::string& /*userDataFolder*/) {}
UserDataEnvGuard::~UserDataEnvGuard() {}

void wvBackendInitWindow(WinEntry* entry, zeraValue opts, int minW, int minH,
                         int maxW, int maxH, bool frameless, bool resizable,
                         bool darkMode, bool alwaysOnTop, bool fullscreen, bool visible) {
    @autoreleasepool {
        NSWindow* win = getMacWindow(entry);
        if (!win) return;

        if (frameless) {
            NSWindowStyleMask mask = NSWindowStyleMaskBorderless | NSWindowStyleMaskMiniaturizable;
            if (resizable) mask |= NSWindowStyleMaskResizable;
            [win setStyleMask:mask];
            [win setTitlebarAppearsTransparent:YES];
            [win setTitleVisibility:NSWindowTitleHidden];
        } else {
            NSWindowStyleMask mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
            if (resizable) mask |= NSWindowStyleMaskResizable;
            [win setStyleMask:mask];
        }

        if (minW > 0 || minH > 0 || maxW > 0 || maxH > 0) {
            wvBackendSetMinMaxSize(entry);
        }
        if (darkMode) wvBackendSetDarkMode(entry);
        if (alwaysOnTop) wvBackendSetAlwaysOnTop(entry);

        zeraValue xVal = ZERA_NULL_VAL, yVal = ZERA_NULL_VAL;
        int64_t posX = 0, posY = 0;
        if (zera_isMap(opts) && zera_mapGetStr(opts, "x", &xVal) && zera_mapGetStr(opts, "y", &yVal) &&
            zera_tryAsInt(xVal, &posX) && zera_tryAsInt(yVal, &posY)) {
            [win setFrameTopLeftPoint:NSMakePoint(static_cast<CGFloat>(posX), static_cast<CGFloat>(posY))];
        } else if (wvMapBool(opts, "center", true)) {
            [win center];
        }

        double opacity = wvMapDouble(opts, "opacity", 1.0);
        if (opacity < 1.0) wvBackendSetOpacity(entry, std::max(0.0, std::min(1.0, opacity)));
        if (fullscreen) wvBackendSetFullscreen(entry, true);
        if (visible) [win makeKeyAndOrderFront:nil];
        else [win orderOut:nil];
    }
}

void wvBackendAttachReady(WinEntry* e) {
    if (!e || e->closed || !e->wv || e->ready) return;
    @autoreleasepool {
        ZeraMacWindowObserver* obs = [[ZeraMacWindowObserver alloc] init];
        obs.winId = e->id;
        if (NSWindow* win = getMacWindow(e)) {
            [obs installObservers:win];
        }
        if (WKWebView* wv = getMacWebView(e)) {
            ZeraWKNavigationDelegate* nav = [[ZeraWKNavigationDelegate alloc] init];
            nav.winId = e->id;
            obs.navDelegate = nav;
            [wv setNavigationDelegate:nav];
            [nav release];
            wvBackendApplySettings(e);
        }
        macObservers()[e->id] = obs;
    }
    wvBackendMarkReadyAndDrain(e);
}

void wvBackendCleanupWindow(WinEntry* e) {
    @autoreleasepool {
        auto it = macObservers().find(e->id);
        if (it != macObservers().end()) {
            [it->second teardown];
            [it->second release];
            macObservers().erase(it);
        }
    }
    wvBackendUnwatchFolder(e);
}

void wvBackendExecuteScriptAsync(WinEntry* /*e*/, const std::string& /*js*/, int /*futurePin*/) {}

std::string wvBackendGetUrl(WinEntry* e) {
    @autoreleasepool {
        WKWebView* wv = getMacWebView(e);
        if (wv && wv.URL && wv.URL.absoluteString) return [wv.URL.absoluteString UTF8String];
    }
    return "";
}

std::string wvBackendGetPageTitle(WinEntry* e) {
    @autoreleasepool {
        WKWebView* wv = getMacWebView(e);
        if (wv && wv.title) return [wv.title UTF8String];
    }
    return "";
}

std::string wvBackendGetTitle(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) {
            if (win.title) e->title = [win.title UTF8String];
        }
    }
    return e ? e->title : "";
}

void wvBackendShow(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) { [win makeKeyAndOrderFront:nil]; e->visible = true; }
    }
}
void wvBackendHide(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) { [win orderOut:nil]; e->visible = false; }
    }
}
void wvBackendFocus(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) {
            if ([win isMiniaturized]) [win deminiaturize:nil];
            [NSApp activateIgnoringOtherApps:YES];
            [win makeKeyAndOrderFront:nil];
        }
    }
}
bool wvBackendIsVisible(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) return [win isVisible] != NO;
    }
    return e ? e->visible : false;
}
bool wvBackendIsFocused(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) return [win isKeyWindow] != NO;
    }
    return false;
}
void wvBackendGetSize(WinEntry* e, int& outW, int& outH) {
    outW = e->width; outH = e->height;
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) {
            NSRect c = [win contentRectForFrameRect:[win frame]];
            outW = static_cast<int>(c.size.width);
            outH = static_cast<int>(c.size.height);
        }
    }
}
void wvBackendSetSize(WinEntry* e, int w, int h) {
    if (e && e->wv) webview_set_size(e->wv, w, h, e->resizable ? WEBVIEW_HINT_NONE : WEBVIEW_HINT_FIXED);
}
void wvBackendSetMinMaxSize(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) {
            if (e->minWidth > 0 || e->minHeight > 0) {
                [win setContentMinSize:NSMakeSize(e->minWidth > 0 ? e->minWidth : 1,
                                                  e->minHeight > 0 ? e->minHeight : 1)];
            }
            if (e->maxWidth > 0 || e->maxHeight > 0) {
                [win setContentMaxSize:NSMakeSize(e->maxWidth > 0 ? e->maxWidth : 32767,
                                                  e->maxHeight > 0 ? e->maxHeight : 32767)];
            }
        }
    }
}
void wvBackendGetPosition(WinEntry* e, int& outX, int& outY) {
    outX = 0; outY = 0;
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) {
            NSRect f = [win frame];
            outX = static_cast<int>(f.origin.x);
            outY = static_cast<int>(f.origin.y);
        }
    }
}
void wvBackendSetPosition(WinEntry* e, int x, int y) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) {
            [win setFrameOrigin:NSMakePoint(static_cast<CGFloat>(x), static_cast<CGFloat>(y))];
        }
    }
}
void wvBackendCenter(WinEntry* e) {
    @autoreleasepool { if (NSWindow* win = getMacWindow(e)) [win center]; }
}
void wvBackendSetResizable(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) {
            NSWindowStyleMask m = [win styleMask];
            if (e->resizable) m |= NSWindowStyleMaskResizable;
            else m &= ~NSWindowStyleMaskResizable;
            [win setStyleMask:m];
        }
    }
}
void wvBackendMinimize(WinEntry* e) {
    @autoreleasepool { if (NSWindow* win = getMacWindow(e)) [win miniaturize:nil]; }
}
void wvBackendMaximize(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) { if (![win isZoomed]) [win zoom:nil]; }
    }
}
void wvBackendRestore(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) {
            if ([win isMiniaturized]) [win deminiaturize:nil];
            else if ([win isZoomed]) [win zoom:nil];
        }
    }
}
bool wvBackendIsMinimized(WinEntry* e) {
    @autoreleasepool { if (NSWindow* win = getMacWindow(e)) return [win isMiniaturized] != NO; }
    return false;
}
bool wvBackendIsMaximized(WinEntry* e) {
    @autoreleasepool { if (NSWindow* win = getMacWindow(e)) return [win isZoomed] != NO; }
    return false;
}
void wvBackendSetFullscreen(WinEntry* e, bool fs) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) {
            bool currentlyFs = ([win styleMask] & NSWindowStyleMaskFullScreen) != 0;
            if (currentlyFs != fs) [win toggleFullScreen:nil];
        }
        e->fullscreen = fs;
    }
}
void wvBackendSetAlwaysOnTop(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) {
            [win setLevel:(e->alwaysOnTop ? NSFloatingWindowLevel : NSNormalWindowLevel)];
        }
    }
}
void wvBackendFlash(WinEntry* /*e*/, bool active) {
    @autoreleasepool {
        if (active) [NSApp requestUserAttention:NSInformationalRequest];
    }
}
void wvBackendStartDrag(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) {
            NSEvent* ev = [NSApp currentEvent];
            if (ev) [win performWindowDragWithEvent:ev];
        }
    }
}
void wvBackendScreen(WinEntry* e, int& sw, int& sh, int& ww, int& wh) {
    sw = 1920; sh = 1080; ww = 1920; wh = 1080;
    @autoreleasepool {
        NSWindow* win = getMacWindow(e);
        NSScreen* scr = (win && win.screen) ? win.screen : [NSScreen mainScreen];
        if (scr) {
            NSRect f = [scr frame];
            NSRect v = [scr visibleFrame];
            sw = static_cast<int>(f.size.width);
            sh = static_cast<int>(f.size.height);
            ww = static_cast<int>(v.size.width);
            wh = static_cast<int>(v.size.height);
        }
    }
}
void wvBackendSetDarkMode(WinEntry* e) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) {
            NSAppearance* ap = [NSAppearance appearanceNamed:(e->darkMode ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua)];
            [win setAppearance:ap];
        }
    }
}
void wvBackendSetOpacity(WinEntry* e, double alpha) {
    @autoreleasepool {
        if (NSWindow* win = getMacWindow(e)) [win setAlphaValue:static_cast<CGFloat>(alpha)];
    }
}
bool wvBackendSetIcon(WinEntry* /*e*/, const std::string& path, std::string& errOut) {
    @autoreleasepool {
        NSImage* img = [[NSImage alloc] initWithContentsOfFile:toNs(path)];
        if (!img) {
            errOut = "Failed to load macOS app icon: " + path;
            return false;
        }
        [NSApp setApplicationIconImage:img];
        [img release];
    }
    return true;
}

void wvBackendServeFolder(WinEntry* /*e*/, const std::string& /*host*/, const std::string& /*dir*/) {}
void wvBackendAddRequestFilter(WinEntry* /*e*/, const std::string& /*pattern*/) {}
void wvBackendReload(WinEntry* e)  { @autoreleasepool { if (WKWebView* wv = getMacWebView(e)) [wv reload]; } }
void wvBackendStop(WinEntry* e)    { @autoreleasepool { if (WKWebView* wv = getMacWebView(e)) [wv stopLoading]; } }
void wvBackendBack(WinEntry* e)    { @autoreleasepool { if (WKWebView* wv = getMacWebView(e)) [wv goBack]; } }
void wvBackendForward(WinEntry* e) { @autoreleasepool { if (WKWebView* wv = getMacWebView(e)) [wv goForward]; } }
bool wvBackendCanGoBack(WinEntry* e) {
    @autoreleasepool { WKWebView* wv = getMacWebView(e); return wv ? ([wv canGoBack] != NO) : false; }
}
bool wvBackendCanGoForward(WinEntry* e) {
    @autoreleasepool { WKWebView* wv = getMacWebView(e); return wv ? ([wv canGoForward] != NO) : false; }
}
double wvBackendGetZoom(WinEntry* e) {
    @autoreleasepool {
        if (@available(macOS 11.0, *)) {
            if (WKWebView* wv = getMacWebView(e)) return static_cast<double>(wv.pageZoom);
        }
    }
    return e->zoomFactor;
}
void wvBackendSetZoom(WinEntry* e) {
    @autoreleasepool {
        if (@available(macOS 11.0, *)) {
            if (WKWebView* wv = getMacWebView(e)) wv.pageZoom = static_cast<CGFloat>(e->zoomFactor);
        }
    }
}
void wvBackendApplySettings(WinEntry* e) {
    @autoreleasepool {
        WKWebView* wv = getMacWebView(e);
        if (!wv) return;
        if (!e->userAgent.empty()) [wv setCustomUserAgent:toNs(e->userAgent)];
        if (@available(macOS 11.0, *)) {
            wv.pageZoom = static_cast<CGFloat>(e->zoomFactor);
        }
        [wv.configuration.preferences setValue:@(e->devToolsEnabled ? YES : NO) forKey:@"developerExtrasEnabled"];
    }
}
void wvBackendOpenDevTools(WinEntry* /*e*/) {}
void wvBackendClearCache(WinEntry* /*e*/) {
    @autoreleasepool {
        NSSet* types = [NSSet setWithObjects:WKWebsiteDataTypeDiskCache, WKWebsiteDataTypeMemoryCache, nil];
        [[WKWebsiteDataStore defaultDataStore] removeDataOfTypes:types
                                                 modifiedSince:[NSDate distantPast]
                                             completionHandler:^{}];
    }
}
void wvBackendClearCookies(WinEntry* /*e*/) {
    @autoreleasepool {
        NSSet* types = [NSSet setWithObjects:WKWebsiteDataTypeCookies, nil];
        [[WKWebsiteDataStore defaultDataStore] removeDataOfTypes:types
                                                 modifiedSince:[NSDate distantPast]
                                             completionHandler:^{}];
    }
}
bool wvBackendIsMuted(WinEntry* e) { return e->muted; }

void wvBackendScreenshotAsync(WinEntry* e, const std::string& path, const std::string& fmt, int futPin) {
    @autoreleasepool {
        WKWebView* wv = getMacWebView(e);
        if (!wv) {
            wvRejectMsgAndUnpin(rt().vm, futPin, "WKWebView is not ready.");
            return;
        }
        std::string outPath = path;
        bool useJpeg = (fmt == "jpeg" || fmt == "jpg");
        [wv takeSnapshotWithConfiguration:nil completionHandler:^(NSImage* image, NSError* error) {
            zeraVM* v = rt().vm;
            if (!v) return;
            if (error || !image) {
                wvRejectMsgAndUnpin(v, futPin, error ? [error.localizedDescription UTF8String] : "Snapshot failed.");
                return;
            }
            NSData* tiff = [image TIFFRepresentation];
            NSBitmapImageRep* rep = [NSBitmapImageRep imageRepWithData:tiff];
            NSBitmapImageFileType ftype = useJpeg ? NSBitmapImageFileTypeJPEG : NSBitmapImageFileTypePNG;
            NSData* outData = [rep representationUsingType:ftype properties:@{}];
            if (!outData || ![outData writeToFile:toNs(outPath) atomically:YES]) {
                wvRejectMsgAndUnpin(v, futPin, "Failed to write screenshot image file.");
                return;
            }
            zeraValue pv = zera_valString(v, outPath.data(), static_cast<int>(outPath.size()));
            zera_push(v, pv);
            wvResolveAndUnpin(v, futPin, pv);
            zera_pop(v);
        }];
    }
}

void wvBackendPrintToPdfAsync(WinEntry* e, const std::string& path, zeraValue /*opts*/, int futPin) {
    @autoreleasepool {
        if (@available(macOS 11.0, *)) {
            WKWebView* wv = getMacWebView(e);
            if (!wv) {
                wvRejectMsgAndUnpin(rt().vm, futPin, "WKWebView is not ready.");
                return;
            }
            std::string outPath = path;
            [wv createPDFWithConfiguration:nil completionHandler:^(NSData* pdfData, NSError* error) {
                zeraVM* v = rt().vm;
                if (!v) return;
                if (error || !pdfData || ![pdfData writeToFile:toNs(outPath) atomically:YES]) {
                    wvRejectMsgAndUnpin(v, futPin, error ? [error.localizedDescription UTF8String] : "PDF export failed.");
                } else {
                    wvResolveAndUnpin(v, futPin, zera_valBool(true));
                }
            }];
            return;
        }
        wvRejectMsgAndUnpin(rt().vm, futPin, "printToPdf requires macOS 11.0 or newer.");
    }
}

void wvBackendClearBrowsingDataAsync(WinEntry* /*e*/, const std::string& kind, int futPin) {
    @autoreleasepool {
        NSSet* types = [WKWebsiteDataStore allWebsiteDataTypes];
        if (kind == "cache") {
            types = [NSSet setWithObjects:WKWebsiteDataTypeDiskCache, WKWebsiteDataTypeMemoryCache, nil];
        } else if (kind == "cookies") {
            types = [NSSet setWithObjects:WKWebsiteDataTypeCookies, nil];
        } else if (kind == "storage") {
            types = [NSSet setWithObjects:WKWebsiteDataTypeLocalStorage, WKWebsiteDataTypeIndexedDBDatabases, nil];
        }
        [[WKWebsiteDataStore defaultDataStore] removeDataOfTypes:types
                                                 modifiedSince:[NSDate distantPast]
                                             completionHandler:^{
            if (rt().vm) wvResolveAndUnpin(rt().vm, futPin, zera_valBool(true));
        }];
    }
}

void wvBackendCookiesAsync(WinEntry* /*e*/, const std::string& url, int futPin) {
    @autoreleasepool {
        std::string filterHost;
        size_t pos = url.find("://");
        if (pos != std::string::npos) {
            filterHost = url.substr(pos + 3);
            size_t slash = filterHost.find('/');
            if (slash != std::string::npos) filterHost.resize(slash);
        }
        [[WKWebsiteDataStore defaultDataStore].httpCookieStore getAllCookies:^(NSArray<NSHTTPCookie*>* cookies) {
            zeraVM* v = rt().vm;
            if (!v) return;
            zeraValue arr = zera_valArray(v);
            zera_push(v, arr);
            for (NSHTTPCookie* ck in cookies) {
                std::string dom = ck.domain ? [ck.domain UTF8String] : "";
                if (!filterHost.empty() && dom.find(filterHost) == std::string::npos &&
                    filterHost.find(dom) == std::string::npos) {
                    continue;
                }
                zeraValue m = zera_valMap(v);
                zera_push(v, m);
                auto setS = [&](const char* k, NSString* ns) {
                    std::string s = ns ? [ns UTF8String] : "";
                    zeraValue sv = zera_valString(v, s.data(), static_cast<int>(s.size()));
                    zera_push(v, sv);
                    zera_mapSetStr(v, m, k, sv);
                    zera_pop(v);
                };
                setS("name", ck.name);
                setS("value", ck.value);
                setS("domain", ck.domain);
                setS("path", ck.path);
                zera_mapSetStr(v, m, "isHttpOnly", zera_valBool(ck.isHTTPOnly != NO));
                zera_mapSetStr(v, m, "isSecure", zera_valBool(ck.isSecure != NO));
                zera_mapSetStr(v, m, "isSession", zera_valBool(ck.isSessionOnly != NO));
                zera_arrayAppend(v, arr, m);
                zera_pop(v);
            }
            wvResolveAndUnpin(v, futPin, arr);
            zera_pop(v);
        }];
    }
}

void wvBackendSetCookie(WinEntry* /*e*/, const std::string& name, const std::string& value,
                        const std::string& domain, const std::string& path,
                        bool httpOnly, bool secure) {
    @autoreleasepool {
        NSMutableDictionary* props = [NSMutableDictionary dictionaryWithDictionary:@{
            NSHTTPCookieName: toNs(name),
            NSHTTPCookieValue: toNs(value),
            NSHTTPCookieDomain: toNs(domain),
            NSHTTPCookiePath: toNs(path.empty() ? "/" : path)
        }];
        if (secure) props[NSHTTPCookieSecure] = @"TRUE";
        if (httpOnly) props[@"HttpOnly"] = @YES;
        NSHTTPCookie* ck = [NSHTTPCookie cookieWithProperties:props];
        if (ck) {
            [[WKWebsiteDataStore defaultDataStore].httpCookieStore setCookie:ck completionHandler:nil];
        }
    }
}

void wvBackendDeleteCookies(WinEntry* /*e*/, const std::string& name, const std::string& url) {
    @autoreleasepool {
        std::string wantName = name;
        std::string filterHost = url;
        WKHTTPCookieStore* store = [WKWebsiteDataStore defaultDataStore].httpCookieStore;
        [store getAllCookies:^(NSArray<NSHTTPCookie*>* cookies) {
            for (NSHTTPCookie* ck in cookies) {
                std::string n = ck.name ? [ck.name UTF8String] : "";
                std::string d = ck.domain ? [ck.domain UTF8String] : "";
                if (n == wantName && (filterHost.empty() || filterHost.find(d) != std::string::npos)) {
                    [store deleteCookie:ck completionHandler:nil];
                }
            }
        }];
    }
}

bool wvBackendWatchFolder(WinEntry* e, const std::string& dir, std::string& errOut) {
    wvBackendUnwatchFolder(e);
    int dirFd = open(dir.c_str(), O_EVTONLY);
    if (dirFd < 0) {
        errOut = "watchFolder(): failed to open directory '" + dir + "'.";
        return false;
    }
    int kq = kqueue();
    if (kq < 0) {
        close(dirFd);
        errOut = "watchFolder(): kqueue() failed.";
        return false;
    }
    struct kevent ev{};
    EV_SET(&ev, dirFd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
           NOTE_WRITE | NOTE_EXTEND | NOTE_ATTRIB | NOTE_RENAME | NOTE_DELETE, 0, nullptr);
    if (kevent(kq, &ev, 1, nullptr, 0, nullptr) < 0) {
        close(kq);
        close(dirFd);
        errOut = "watchFolder(): kevent registration failed.";
        return false;
    }
    e->watchFd = kq;
    e->watchDirFd = dirFd;
    e->watchFolderPath = dir;
    e->watchLastMs = 0;
    return true;
}

void wvBackendUnwatchFolder(WinEntry* e) {
    if (e->watchFd >= 0) { close(e->watchFd); e->watchFd = -1; }
    if (e->watchDirFd >= 0) { close(e->watchDirFd); e->watchDirFd = -1; }
    e->watchFolderPath.clear();
}

bool wvBackendPollWatchers() {
    bool didWork = false;
    uint64_t nowMs = monotonicMs();
    struct timespec zeroTimeout{ 0, 0 };
    for (auto& kv : rt().windows) {
        WinEntry* win = kv.second.get();
        if (!win || win->closed || win->watchFd < 0) continue;
        struct kevent ev{};
        int cnt = kevent(win->watchFd, nullptr, 0, &ev, 1, &zeroTimeout);
        if (cnt > 0 && (win->watchLastMs == 0 || nowMs - win->watchLastMs >= 80)) {
            win->watchLastMs = nowMs;
            didWork = true;
            wvBackendNotifyWatchTrigger(win);
        }
    }
    return didWork;
}

bool wvPlatformTick() {
    CFRunLoopRunResult res = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.005, true);
    return res == kCFRunLoopRunHandledSource;
}

bool wvBackendIsAvailable() { return true; }

void wvBackendRuntimeInfo(bool& avail, std::string& rtVer, std::string& engine, std::string& plat) {
    plat = "macos";
    engine = "wkwebview";
    @autoreleasepool {
        NSOperatingSystemVersion ver = [[NSProcessInfo processInfo] operatingSystemVersion];
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%ld.%ld.%ld",
                      static_cast<long>(ver.majorVersion),
                      static_cast<long>(ver.minorVersion),
                      static_cast<long>(ver.patchVersion));
        rtVer = buf;
    }
    avail = true;
}

// ---------- Native macOS Cocoa OS UI Helpers ----------

void* wvMacMenuCreate() {
    NSMenu* m = [[NSMenu alloc] initWithTitle:@""];
    [m setAutoenablesItems:NO];
    return static_cast<void*>(m);
}

void wvMacMenuDestroy(void* menu) {
    if (!menu) return;
    @autoreleasepool { [static_cast<NSMenu*>(menu) release]; }
}

void* wvMacMenuAddItem(void* menu, int64_t cmdId, const std::string& label, bool checkable, bool checked) {
    if (!menu) return nullptr;
    @autoreleasepool {
        NSMenu* nsMenu = static_cast<NSMenu*>(menu);
        ZeraMacMenuTarget* tgt = [[ZeraMacMenuTarget alloc] init];
        tgt.targetId = cmdId;
        tgt.isCheckable = checkable ? YES : NO;
        macUiTargets().push_back(tgt);

        NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:toNs(label)
                                                      action:@selector(onMenuClick:)
                                               keyEquivalent:@""];
        [item setTarget:tgt];
        if (checkable) {
            [item setState:(checked ? NSControlStateValueOn : NSControlStateValueOff)];
        }
        [nsMenu addItem:item];
        void* raw = static_cast<void*>(item);
        [item release];
        return raw;
    }
}

void wvMacMenuSetChecked(void* item, bool checked) {
    if (!item) return;
    @autoreleasepool {
        [static_cast<NSMenuItem*>(item) setState:(checked ? NSControlStateValueOn : NSControlStateValueOff)];
    }
}

void wvMacMenuAddSeparator(void* menu) {
    if (!menu) return;
    @autoreleasepool { [static_cast<NSMenu*>(menu) addItem:[NSMenuItem separatorItem]]; }
}

void wvMacMenuAddSubmenu(void* parentMenu, const std::string& label, void* childMenu) {
    if (!parentMenu || !childMenu) return;
    @autoreleasepool {
        NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:toNs(label) action:nil keyEquivalent:@""];
        [item setSubmenu:static_cast<NSMenu*>(childMenu)];
        [static_cast<NSMenu*>(parentMenu) addItem:item];
        [item release];
    }
}

void wvMacMenuPopup(void* menu, WinEntry* /*owner*/) {
    if (!menu) return;
    @autoreleasepool {
        NSPoint loc = [NSEvent mouseLocation];
        [static_cast<NSMenu*>(menu) popUpMenuPositioningItem:nil atLocation:loc inView:nil];
    }
}

void* wvMacTrayCreate(int64_t trayId, const std::string& tooltip, const std::string& iconPath) {
    @autoreleasepool {
        NSStatusItem* item = [[NSStatusBar systemStatusBar] statusItemWithLength:NSVariableStatusItemLength];
        [item retain];
        ZeraMacMenuTarget* tgt = [[ZeraMacMenuTarget alloc] init];
        tgt.targetId = trayId;
        macUiTargets().push_back(tgt);
        if (item.button) {
            item.button.toolTip = toNs(tooltip);
            item.button.target = tgt;
            item.button.action = @selector(onTrayClick:);
            if (!iconPath.empty()) {
                NSImage* img = [[NSImage alloc] initWithContentsOfFile:toNs(iconPath)];
                if (img) {
                    [img setSize:NSMakeSize(18, 18)];
                    item.button.image = img;
                    [img release];
                }
            } else {
                item.button.title = @"Z";
            }
        }
        return static_cast<void*>(item);
    }
}

void wvMacTrayDestroy(void* tray) {
    if (!tray) return;
    @autoreleasepool {
        NSStatusItem* item = static_cast<NSStatusItem*>(tray);
        [[NSStatusBar systemStatusBar] removeStatusItem:item];
        [item release];
    }
}

void wvMacTraySetIcon(void* tray, const std::string& path) {
    if (!tray) return;
    @autoreleasepool {
        NSStatusItem* item = static_cast<NSStatusItem*>(tray);
        NSImage* img = [[NSImage alloc] initWithContentsOfFile:toNs(path)];
        if (img && item.button) {
            [img setSize:NSMakeSize(18, 18)];
            item.button.image = img;
        }
        [img release];
    }
}

void wvMacTraySetTooltip(void* tray, const std::string& tip) {
    if (!tray) return;
    @autoreleasepool {
        NSStatusItem* item = static_cast<NSStatusItem*>(tray);
        if (item.button) item.button.toolTip = toNs(tip);
    }
}

void wvMacTraySetMenu(void* tray, void* menu) {
    if (!tray) return;
    @autoreleasepool {
        static_cast<NSStatusItem*>(tray).menu = menu ? static_cast<NSMenu*>(menu) : nil;
    }
}

std::string wvMacMessageBox(const std::string& title, const std::string& msg,
                            const std::string& type, const std::string& buttons) {
    @autoreleasepool {
        NSAlert* alert = [[NSAlert alloc] init];
        [alert setMessageText:toNs(title)];
        [alert setInformativeText:toNs(msg)];
        if (type == "warning") [alert setAlertStyle:NSAlertStyleWarning];
        else if (type == "error") [alert setAlertStyle:NSAlertStyleCritical];
        else [alert setAlertStyle:NSAlertStyleInformational];

        std::vector<std::string> mapRet;
        if (buttons == "okCancel") {
            [alert addButtonWithTitle:@"OK"];     mapRet.push_back("ok");
            [alert addButtonWithTitle:@"Cancel"]; mapRet.push_back("cancel");
        } else if (buttons == "yesNo") {
            [alert addButtonWithTitle:@"Yes"];    mapRet.push_back("yes");
            [alert addButtonWithTitle:@"No"];     mapRet.push_back("no");
        } else if (buttons == "yesNoCancel") {
            [alert addButtonWithTitle:@"Yes"];    mapRet.push_back("yes");
            [alert addButtonWithTitle:@"No"];     mapRet.push_back("no");
            [alert addButtonWithTitle:@"Cancel"]; mapRet.push_back("cancel");
        } else if (buttons == "retryCancel") {
            [alert addButtonWithTitle:@"Retry"];  mapRet.push_back("retry");
            [alert addButtonWithTitle:@"Cancel"]; mapRet.push_back("cancel");
        } else {
            [alert addButtonWithTitle:@"OK"];     mapRet.push_back("ok");
        }

        NSModalResponse r = [alert runModal];
        [alert release];
        if (r == NSAlertFirstButtonReturn && mapRet.size() > 0) return mapRet[0];
        if (r == NSAlertSecondButtonReturn && mapRet.size() > 1) return mapRet[1];
        if (r == NSAlertThirdButtonReturn && mapRet.size() > 2) return mapRet[2];
        return "cancel";
    }
}

bool wvMacFileDialog(const std::string& title, const std::string& defaultDir,
                     const std::string& defaultName, const std::vector<std::string>& exts,
                     bool saveMode, bool multi, bool folder,
                     std::vector<std::string>& outPaths) {
    @autoreleasepool {
        NSSavePanel* panel = saveMode ? [NSSavePanel savePanel] : [NSOpenPanel openPanel];
        if (!title.empty()) [panel setTitle:toNs(title)];
        if (!defaultDir.empty()) {
            [panel setDirectoryURL:[NSURL fileURLWithPath:toNs(defaultDir)]];
        }
        if (saveMode && !defaultName.empty()) {
            [panel setNameFieldStringValue:toNs(defaultName)];
        }
        if (!saveMode) {
            NSOpenPanel* op = static_cast<NSOpenPanel*>(panel);
            [op setCanChooseFiles:(folder ? NO : YES)];
            [op setCanChooseDirectories:(folder ? YES : NO)];
            [op setAllowsMultipleSelection:(multi && !folder ? YES : NO)];
        }
        if (!exts.empty() && !folder) {
            NSMutableArray* arr = [NSMutableArray array];
            for (const auto& ex : exts) {
                [arr addObject:toNs(ex)];
            }
            [panel setAllowedFileTypes:arr];
        }

        if ([panel runModal] != NSModalResponseOK) return false;
        if (saveMode) {
            if (panel.URL && panel.URL.path) outPaths.emplace_back([panel.URL.path UTF8String]);
        } else {
            NSOpenPanel* op = static_cast<NSOpenPanel*>(panel);
            for (NSURL* u in [op URLs]) {
                if (u.path) outPaths.emplace_back([u.path UTF8String]);
            }
        }
        return !outPaths.empty();
    }
}

bool wvMacPickColor(const std::string& initialHex, std::string& outHex) {
    @autoreleasepool {
        NSColor* init = [NSColor whiteColor];
        if (initialHex.size() >= 7 && initialHex[0] == '#') {
            unsigned int r = 255, g = 255, b = 255;
            if (std::sscanf(initialHex.c_str() + 1, "%02x%02x%02x", &r, &g, &b) == 3) {
                init = [NSColor colorWithCalibratedRed:r / 255.0 green:g / 255.0 blue:b / 255.0 alpha:1.0];
            }
        }
        NSColorPanel* cp = [NSColorPanel sharedColorPanel];
        [cp setColor:init];
        NSInteger res = [NSApp runModalForWindow:cp];
        if (res != NSModalResponseOK) return false;
        NSColor* rgb = [[cp color] colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
        if (!rgb) return false;
        int ri = std::max(0, std::min(255, static_cast<int>([rgb redComponent] * 255.0 + 0.5)));
        int gi = std::max(0, std::min(255, static_cast<int>([rgb greenComponent] * 255.0 + 0.5)));
        int bi = std::max(0, std::min(255, static_cast<int>([rgb blueComponent] * 255.0 + 0.5)));
        char buf[16];
        std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", ri, gi, bi);
        outHex = buf;
        return true;
    }
}

bool wvMacNotify(const std::string& title, const std::string& body) {
    @autoreleasepool {
        NSUserNotification* n = [[NSUserNotification alloc] init];
        n.title = toNs(title);
        n.informativeText = toNs(body);
        [[NSUserNotificationCenter defaultUserNotificationCenter] deliverNotification:n];
        [n release];
        return true;
    }
}

bool wvMacFocusWindow(WinEntry* win) {
    @autoreleasepool {
        if (NSWindow* w = getMacWindow(win)) {
            [NSApp activateIgnoringOtherApps:YES];
            [w makeKeyAndOrderFront:nil];
            return true;
        }
        return false;
    }
}

#pragma clang diagnostic pop

} // namespace zwv

#endif // __APPLE__
