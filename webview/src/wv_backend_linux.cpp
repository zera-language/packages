#ifdef __linux__

#include "wv_backend.h"
#include "wv_security.h"

#include <cairo.h>
#include <gtk/gtk.h>
#include <libsoup/soup.h>
#include <webkit2/webkit2.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/inotify.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace zwv {

namespace {

static std::unordered_map<WebKitWebView*, int64_t>& webViewMap() {
    static std::unordered_map<WebKitWebView*, int64_t> m;
    return m;
}

static uint64_t monotonicMs() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000ull + static_cast<uint64_t>(ts.tv_nsec / 1000000ll);
}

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

static void onZeraUriSchemeRequest(WebKitURISchemeRequest* request, gpointer /*user_data*/) {
    const gchar* rawUri = webkit_uri_scheme_request_get_uri(request);
    std::string uri = rawUri ? rawUri : "";
    WebKitWebView* wv = webkit_uri_scheme_request_get_web_view(request);

    WinEntry* win = nullptr;
    if (wv) {
        auto it = webViewMap().find(wv);
        if (it != webViewMap().end()) {
            win = wvFindWindow(it->second);
        }
    }
    if (!win || win->closed) {
        GError* err = g_error_new_literal(g_quark_from_static_string("zera-wv"), 404, "Window closed.");
        webkit_uri_scheme_request_finish_error(request, err);
        g_error_free(err);
        return;
    }

    int status = 200;
    std::string rawHeaders, ctype, body;
    bool handled = wvBackendDispatchRequest(win, "GET", uri, status, rawHeaders, ctype, body);
    if (!handled) {
        handled = wvBackendResolveMappedFile(win, uri, body, ctype);
    }
    if (!handled) {
        GError* err = g_error_new_literal(g_quark_from_static_string("zera-wv"), 404, "Resource not found.");
        webkit_uri_scheme_request_finish_error(request, err);
        g_error_free(err);
        return;
    }

    void* copy = g_malloc(std::max<size_t>(1, body.size()));
    if (!body.empty()) {
        std::memcpy(copy, body.data(), body.size());
    }
    GInputStream* stream = g_memory_input_stream_new_from_data(copy, static_cast<gssize>(body.size()), g_free);
    webkit_uri_scheme_request_finish(request, stream, static_cast<gssize>(body.size()), ctype.c_str());
    g_object_unref(stream);
}

static void ensureCustomSchemesRegistered(WebKitWebContext* ctx) {
    static bool s_registered = false;
    if (!ctx || s_registered) return;
    s_registered = true;
    webkit_web_context_register_uri_scheme(ctx, "zera", onZeraUriSchemeRequest, nullptr, nullptr);
    webkit_web_context_register_uri_scheme(ctx, "app", onZeraUriSchemeRequest, nullptr, nullptr);
}

static gboolean onGtkDeleteEvent(GtkWidget* /*w*/, GdkEvent* /*ev*/, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    if (!win || win->closed) return FALSE;
    if (!wvBackendNotifyClose(win)) {
        return TRUE;
    }
    wvFinalizeWindowCleanup(win);
    return TRUE;
}

static gboolean onGtkConfigureEvent(GtkWidget* /*w*/, GdkEventConfigure* ev, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    if (!win || win->closed || !ev) return FALSE;
    win->width = ev->width;
    win->height = ev->height;
    wvBackendNotifyResize(win, ev->width, ev->height);
    wvBackendNotifyMove(win, ev->x, ev->y);
    return FALSE;
}

static void onGtkActiveNotify(GObject* obj, GParamSpec* /*ps*/, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    if (!win || win->closed) return;
    wvBackendNotifyFocus(win, gtk_window_is_active(GTK_WINDOW(obj)) != FALSE);
}

static gboolean onGtkWindowStateEvent(GtkWidget* /*w*/, GdkEventWindowState* ev, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    if (!win || win->closed || !ev) return FALSE;
    if (ev->changed_mask & GDK_WINDOW_STATE_ICONIFIED) {
        wvBackendNotifyWindowState(win, (ev->new_window_state & GDK_WINDOW_STATE_ICONIFIED) ? "minimize" : "restore");
    }
    if (ev->changed_mask & GDK_WINDOW_STATE_MAXIMIZED) {
        wvBackendNotifyWindowState(win, (ev->new_window_state & GDK_WINDOW_STATE_MAXIMIZED) ? "maximize" : "restore");
    }
    return FALSE;
}

static void onGtkDragDataReceived(GtkWidget* /*w*/, GdkDragContext* ctx, gint /*x*/, gint /*y*/,
                                  GtkSelectionData* selData, guint /*info*/, guint time, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    bool success = false;
    if (win && !win->closed && selData) {
        gchar** uris = gtk_selection_data_get_uris(selData);
        if (uris) {
            std::vector<std::string> paths;
            for (gchar** p = uris; *p; p++) {
                gchar* localPath = g_filename_from_uri(*p, nullptr, nullptr);
                if (localPath) {
                    paths.emplace_back(localPath);
                    g_free(localPath);
                }
            }
            g_strfreev(uris);
            if (!paths.empty()) {
                wvBackendNotifyFileDrop(win, paths);
                success = true;
            }
        }
    }
    gtk_drag_finish(ctx, success ? TRUE : FALSE, FALSE, time);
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
            std::string act = wvBackendNotifyNewWindow(win, url, true);
            if (act == "navigate" && !url.empty() && wvBackendCheckNavigation(win, url)) {
                webview_navigate(win->wv, url.c_str());
            }
            webkit_policy_decision_ignore(decision);
            return TRUE;
        }

        // Map `https://<mappedHost>/<path>` -> custom scheme `zera://<mappedHost>/<path>` on WebKitGTK.
        for (const auto& fm : win->folderMappings) {
            std::string pfxHttps = "https://" + fm.host;
            std::string pfxHttp  = "http://" + fm.host;
            size_t matchLen = 0;
            if (sec::matchesHostBase(url, pfxHttps)) matchLen = pfxHttps.size();
            else if (sec::matchesHostBase(url, pfxHttp)) matchLen = pfxHttp.size();
            if (matchLen > 0) {
                std::string tail = (url.size() > matchLen) ? url.substr(matchLen) : "/";
                std::string rewritten = "zera://" + fm.host + tail;
                webkit_policy_decision_ignore(decision);
                webview_navigate(win->wv, rewritten.c_str());
                return TRUE;
            }
        }

        if (!wvBackendCheckNavigation(win, url)) {
            webkit_policy_decision_ignore(decision);
            return TRUE;
        }
    }
    return FALSE;
}

static void onWebKitLoadChanged(WebKitWebView* wv, WebKitLoadEvent ev, gpointer data) {
    if (ev != WEBKIT_LOAD_FINISHED) return;
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    if (!win || win->closed) return;
    const gchar* raw = webkit_web_view_get_uri(wv);
    wvBackendNotifyLoad(win, raw ? raw : "", true);
}

static gboolean onWebKitLoadFailed(WebKitWebView* /*wv*/, WebKitLoadEvent /*ev*/,
                                   gchar* failingUri, GError* /*err*/, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    if (!win || win->closed) return FALSE;
    wvBackendNotifyLoad(win, failingUri ? failingUri : "", false);
    return FALSE;
}

static void onWebKitTitleNotify(WebKitWebView* wv, GParamSpec* /*ps*/, gpointer data) {
    int64_t id = static_cast<int64_t>(reinterpret_cast<intptr_t>(data));
    WinEntry* win = wvFindWindow(id);
    if (!win || win->closed) return;
    const gchar* raw = webkit_web_view_get_title(wv);
    wvBackendNotifyTitle(win, raw ? raw : "");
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
    if (!win || win->closed) return FALSE;

    const char* kind = "unknown";
    if (WEBKIT_IS_GEOLOCATION_PERMISSION_REQUEST(req)) kind = "geolocation";
    else if (WEBKIT_IS_NOTIFICATION_PERMISSION_REQUEST(req)) kind = "notifications";
    else if (WEBKIT_IS_USER_MEDIA_PERMISSION_REQUEST(req)) {
        auto* um = WEBKIT_USER_MEDIA_PERMISSION_REQUEST(req);
        kind = webkit_user_media_permission_is_for_audio_device(um) ? "microphone" : "camera";
    }
    const gchar* uri = webkit_web_view_get_uri(wv);
    int decision = wvBackendCheckPermission(win, uri ? uri : "", kind, false);
    if (decision < 0) return FALSE;
    if (decision == 1) webkit_permission_request_allow(req);
    else webkit_permission_request_deny(req);
    return TRUE;
}

struct LinuxSnapshotCtx {
    int         futPin;
    std::string outPath;
};

static void onLinuxSnapshotDone(GObject* src, GAsyncResult* res, gpointer ud) {
    auto* ctx = static_cast<LinuxSnapshotCtx*>(ud);
    GError* err = nullptr;
    cairo_surface_t* surface = webkit_web_view_get_snapshot_finish(WEBKIT_WEB_VIEW(src), res, &err);
    zeraVM* vm = rt().vm;
    if (vm) {
        if (!surface || err) {
            std::string msg = (err && err->message) ? err->message : "WebKit snapshot failed.";
            wvRejectMsgAndUnpin(vm, ctx->futPin, msg);
        } else {
            cairo_status_t st = cairo_surface_write_to_png(surface, ctx->outPath.c_str());
            if (st != CAIRO_STATUS_SUCCESS) {
                wvRejectMsgAndUnpin(vm, ctx->futPin, cairo_status_to_string(st));
            } else {
                zeraValue pv = zera_valString(vm, ctx->outPath.data(), static_cast<int>(ctx->outPath.size()));
                zera_push(vm, pv);
                wvResolveAndUnpin(vm, ctx->futPin, pv);
                zera_pop(vm);
            }
        }
    }
    if (err) g_error_free(err);
    if (surface) cairo_surface_destroy(surface);
    delete ctx;
}

static void onLinuxPrintFinished(WebKitPrintOperation* op, gpointer ud) {
    int futPin = static_cast<int>(reinterpret_cast<intptr_t>(ud));
    if (rt().vm) wvResolveAndUnpin(rt().vm, futPin, zera_valBool(true));
    g_object_unref(op);
}

static void onLinuxPrintFailed(WebKitPrintOperation* op, GError* err, gpointer ud) {
    int futPin = static_cast<int>(reinterpret_cast<intptr_t>(ud));
    if (rt().vm) {
        wvRejectMsgAndUnpin(rt().vm, futPin, (err && err->message) ? err->message : "PrintToPdf failed.");
    }
    g_object_unref(op);
}

#if WEBKIT_CHECK_VERSION(2, 20, 0)
static void onLinuxCookiesDone(GObject* src, GAsyncResult* res, gpointer ud) {
    int futPin = static_cast<int>(reinterpret_cast<intptr_t>(ud));
    GError* err = nullptr;
    GList* list = webkit_cookie_manager_get_cookies_finish(WEBKIT_COOKIE_MANAGER(src), res, &err);
    zeraVM* vm = rt().vm;
    if (vm) {
        if (err) {
            wvRejectMsgAndUnpin(vm, futPin, err->message ? err->message : "GetCookies failed.");
        } else {
            zeraValue arr = zera_valArray(vm);
            zera_push(vm, arr);
            for (GList* it = list; it != nullptr; it = it->next) {
                auto* ck = static_cast<SoupCookie*>(it->data);
                if (!ck) continue;
                zeraValue m = zera_valMap(vm);
                zera_push(vm, m);
                auto setS = [&](const char* k, const char* v) {
                    std::string s = v ? v : "";
                    zeraValue sv = zera_valString(vm, s.data(), static_cast<int>(s.size()));
                    zera_push(vm, sv);
                    zera_mapSetStr(vm, m, k, sv);
                    zera_pop(vm);
                };
#if defined(SOUP_MAJOR_VERSION) && SOUP_MAJOR_VERSION >= 3
                setS("name", soup_cookie_get_name(ck));
                setS("value", soup_cookie_get_value(ck));
                setS("domain", soup_cookie_get_domain(ck));
                setS("path", soup_cookie_get_path(ck));
                zera_mapSetStr(vm, m, "isHttpOnly", zera_valBool(soup_cookie_get_http_only(ck) != FALSE));
                zera_mapSetStr(vm, m, "isSecure", zera_valBool(soup_cookie_get_secure(ck) != FALSE));
                zera_mapSetStr(vm, m, "isSession", zera_valBool(soup_cookie_get_expires(ck) == nullptr));
#else
                setS("name", ck->name);
                setS("value", ck->value);
                setS("domain", ck->domain);
                setS("path", ck->path);
                zera_mapSetStr(vm, m, "isHttpOnly", zera_valBool(ck->http_only != FALSE));
                zera_mapSetStr(vm, m, "isSecure", zera_valBool(ck->secure != FALSE));
                zera_mapSetStr(vm, m, "isSession", zera_valBool(ck->expires == nullptr));
#endif
                zera_arrayAppend(vm, arr, m);
                zera_pop(vm);
            }
            wvResolveAndUnpin(vm, futPin, arr);
            zera_pop(vm);
        }
    }
    if (err) g_error_free(err);
    if (list) g_list_free_full(list, reinterpret_cast<GDestroyNotify>(soup_cookie_free));
}
#endif

static void onLinuxDataClearedDone(GObject* src, GAsyncResult* res, gpointer ud) {
    int futPin = static_cast<int>(reinterpret_cast<intptr_t>(ud));
    GError* err = nullptr;
    gboolean ok = webkit_website_data_manager_clear_finish(WEBKIT_WEBSITE_DATA_MANAGER(src), res, &err);
    if (rt().vm) {
        if (err) {
            wvRejectMsgAndUnpin(rt().vm, futPin, err->message ? err->message : "ClearBrowsingData failed.");
        } else {
            wvResolveAndUnpin(rt().vm, futPin, zera_valBool(ok != FALSE));
        }
    }
    if (err) g_error_free(err);
}

} // namespace

UserDataEnvGuard::UserDataEnvGuard(const std::string& /*userDataFolder*/) {}
UserDataEnvGuard::~UserDataEnvGuard() {}

void wvBackendInitWindow(WinEntry* entry, zeraValue opts, int minW, int minH,
                         int maxW, int maxH, bool frameless, bool resizable,
                         bool darkMode, bool alwaysOnTop, bool fullscreen, bool visible) {
    GtkWindow* gw = getLinuxWindow(entry);
    if (!gw) return;

    if (minW > 0 || minH > 0 || maxW > 0 || maxH > 0) {
        wvBackendSetMinMaxSize(entry);
    }
    if (frameless) gtk_window_set_decorated(gw, FALSE);
    gtk_window_set_resizable(gw, resizable ? TRUE : FALSE);
    if (darkMode) wvBackendSetDarkMode(entry);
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
    if (opacity < 1.0) wvBackendSetOpacity(entry, std::max(0.0, std::min(1.0, opacity)));
    if (fullscreen) gtk_window_fullscreen(gw);
    if (visible) gtk_widget_show_all(GTK_WIDGET(gw));
    else gtk_widget_hide(GTK_WIDGET(gw));
}

void wvBackendAttachReady(WinEntry* e) {
    if (!e || e->closed || !e->wv || e->ready) return;

    gpointer ud = reinterpret_cast<gpointer>(static_cast<intptr_t>(e->id));
    if (GtkWidget* gw = getLinuxWidget(e)) {
        g_signal_connect(gw, "delete-event", G_CALLBACK(onGtkDeleteEvent), ud);
        g_signal_connect(gw, "configure-event", G_CALLBACK(onGtkConfigureEvent), ud);
        g_signal_connect(gw, "notify::is-active", G_CALLBACK(onGtkActiveNotify), ud);
        g_signal_connect(gw, "window-state-event", G_CALLBACK(onGtkWindowStateEvent), ud);

        static GtkTargetEntry targets[] = {
            { const_cast<gchar*>("text/uri-list"), 0, 0 }
        };
        gtk_drag_dest_set(gw, GTK_DEST_DEFAULT_ALL, targets, 1, GDK_ACTION_COPY);
        g_signal_connect(gw, "drag-data-received", G_CALLBACK(onGtkDragDataReceived), ud);
    }
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        webViewMap()[wv] = e->id;
        ensureCustomSchemesRegistered(webkit_web_view_get_context(wv));
        wvBackendApplySettings(e);
        g_signal_connect(wv, "decide-policy", G_CALLBACK(onWebKitDecidePolicy), ud);
        g_signal_connect(wv, "load-changed", G_CALLBACK(onWebKitLoadChanged), ud);
        g_signal_connect(wv, "load-failed", G_CALLBACK(onWebKitLoadFailed), ud);
        g_signal_connect(wv, "notify::title", G_CALLBACK(onWebKitTitleNotify), ud);
        g_signal_connect(wv, "context-menu", G_CALLBACK(onWebKitContextMenu), ud);
        g_signal_connect(wv, "permission-request", G_CALLBACK(onWebKitPermissionRequest), ud);
    }

    wvBackendMarkReadyAndDrain(e);
}

void wvBackendCleanupWindow(WinEntry* e) {
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        webViewMap().erase(wv);
    }
    wvBackendUnwatchFolder(e);
}

void wvBackendExecuteScriptAsync(WinEntry* /*e*/, const std::string& /*js*/, int /*futurePin*/) {
    // Handled uniformly by shared POSIX `__zeraEvalRet` runner in wv_window.cpp.
}

std::string wvBackendGetUrl(WinEntry* e) {
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        if (const gchar* u = webkit_web_view_get_uri(wv)) return u;
    }
    return "";
}

std::string wvBackendGetPageTitle(WinEntry* e) {
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        if (const gchar* t = webkit_web_view_get_title(wv)) return t;
    }
    return "";
}

std::string wvBackendGetTitle(WinEntry* e) {
    if (GtkWindow* gw = getLinuxWindow(e)) {
        if (const gchar* gt = gtk_window_get_title(gw)) e->title = gt;
    }
    return e ? e->title : "";
}

void wvBackendShow(WinEntry* e)  { if (GtkWidget* gw = getLinuxWidget(e)) { gtk_widget_show_all(gw); e->visible = true; } }
void wvBackendHide(WinEntry* e)  { if (GtkWidget* gw = getLinuxWidget(e)) { gtk_widget_hide(gw); e->visible = false; } }
void wvBackendFocus(WinEntry* e) {
    if (GtkWindow* gw = getLinuxWindow(e)) {
        gtk_window_deiconify(gw);
        gtk_window_present(gw);
    }
}
bool wvBackendIsVisible(WinEntry* e) {
    if (GtkWidget* gw = getLinuxWidget(e)) return gtk_widget_get_visible(gw) != FALSE;
    return e ? e->visible : false;
}
bool wvBackendIsFocused(WinEntry* e) {
    if (GtkWindow* gw = getLinuxWindow(e)) return gtk_window_is_active(gw) != FALSE;
    return false;
}
void wvBackendGetSize(WinEntry* e, int& outW, int& outH) {
    outW = e->width; outH = e->height;
    if (GtkWindow* gw = getLinuxWindow(e)) gtk_window_get_size(gw, &outW, &outH);
}
void wvBackendSetSize(WinEntry* e, int w, int h) {
    if (e && e->wv) webview_set_size(e->wv, w, h, e->resizable ? WEBVIEW_HINT_NONE : WEBVIEW_HINT_FIXED);
}
void wvBackendSetMinMaxSize(WinEntry* e) {
    GtkWindow* gw = getLinuxWindow(e);
    if (!gw) return;
    GdkGeometry hints{};
    int mask = 0;
    if (e->minWidth > 0 || e->minHeight > 0) {
        hints.min_width = e->minWidth > 0 ? e->minWidth : 1;
        hints.min_height = e->minHeight > 0 ? e->minHeight : 1;
        mask |= GDK_HINT_MIN_SIZE;
    }
    if (e->maxWidth > 0 || e->maxHeight > 0) {
        hints.max_width = e->maxWidth > 0 ? e->maxWidth : 32767;
        hints.max_height = e->maxHeight > 0 ? e->maxHeight : 32767;
        mask |= GDK_HINT_MAX_SIZE;
    }
    if (mask != 0) {
        gtk_window_set_geometry_hints(gw, nullptr, &hints, static_cast<GdkWindowHints>(mask));
    }
}
void wvBackendGetPosition(WinEntry* e, int& outX, int& outY) {
    outX = 0; outY = 0;
    if (GtkWindow* gw = getLinuxWindow(e)) gtk_window_get_position(gw, &outX, &outY);
}
void wvBackendSetPosition(WinEntry* e, int x, int y) {
    if (GtkWindow* gw = getLinuxWindow(e)) gtk_window_move(gw, x, y);
}
void wvBackendCenter(WinEntry* e) {
    GtkWindow* gw = getLinuxWindow(e);
    if (!gw) return;
    GdkDisplay* disp = gdk_display_get_default();
    GdkWindow* gdkw = gtk_widget_get_window(GTK_WIDGET(gw));
    GdkMonitor* mon = (disp && gdkw) ? gdk_display_get_monitor_at_window(disp, gdkw)
                                   : (disp ? gdk_display_get_primary_monitor(disp) : nullptr);
    if (mon) {
        GdkRectangle work{};
        gdk_monitor_get_workarea(mon, &work);
        int w = e->width, h = e->height;
        gtk_window_get_size(gw, &w, &h);
        gtk_window_move(gw, work.x + std::max(0, (work.width - w) / 2),
                        work.y + std::max(0, (work.height - h) / 2));
    } else {
        gtk_window_set_position(gw, GTK_WIN_POS_CENTER);
    }
}
void wvBackendSetResizable(WinEntry* e) {
    if (GtkWindow* gw = getLinuxWindow(e)) gtk_window_set_resizable(gw, e->resizable ? TRUE : FALSE);
}
void wvBackendMinimize(WinEntry* e) { if (GtkWindow* gw = getLinuxWindow(e)) gtk_window_iconify(gw); }
void wvBackendMaximize(WinEntry* e) { if (GtkWindow* gw = getLinuxWindow(e)) gtk_window_maximize(gw); }
void wvBackendRestore(WinEntry* e)  {
    if (GtkWindow* gw = getLinuxWindow(e)) { gtk_window_deiconify(gw); gtk_window_unmaximize(gw); }
}
bool wvBackendIsMinimized(WinEntry* e) {
    if (GtkWidget* gw = getLinuxWidget(e)) {
        if (GdkWindow* gdkw = gtk_widget_get_window(gw)) {
            return (gdk_window_get_state(gdkw) & GDK_WINDOW_STATE_ICONIFIED) != 0;
        }
    }
    return false;
}
bool wvBackendIsMaximized(WinEntry* e) {
    if (GtkWidget* gw = getLinuxWidget(e)) {
        if (GdkWindow* gdkw = gtk_widget_get_window(gw)) {
            return (gdk_window_get_state(gdkw) & GDK_WINDOW_STATE_MAXIMIZED) != 0;
        }
    }
    return false;
}
void wvBackendSetFullscreen(WinEntry* e, bool fs) {
    e->fullscreen = fs;
    if (GtkWindow* gw = getLinuxWindow(e)) {
        if (fs) gtk_window_fullscreen(gw);
        else gtk_window_unfullscreen(gw);
    }
}
void wvBackendSetAlwaysOnTop(WinEntry* e) {
    if (GtkWindow* gw = getLinuxWindow(e)) gtk_window_set_keep_above(gw, e->alwaysOnTop ? TRUE : FALSE);
}
void wvBackendFlash(WinEntry* e, bool active) {
    if (GtkWindow* gw = getLinuxWindow(e)) gtk_window_set_urgency_hint(gw, active ? TRUE : FALSE);
}
void wvBackendStartDrag(WinEntry* e) {
    if (GtkWindow* gw = getLinuxWindow(e)) {
        if (GdkDisplay* disp = gtk_widget_get_display(GTK_WIDGET(gw))) {
            GdkSeat* seat = gdk_display_get_default_seat(disp);
            GdkDevice* ptr = seat ? gdk_seat_get_pointer(seat) : nullptr;
            if (ptr) {
                gint rx = 0, ry = 0;
                gdk_device_get_position(ptr, nullptr, &rx, &ry);
                gtk_window_begin_move_drag(gw, 1, rx, ry, gtk_get_current_event_time());
            }
        }
    }
}
void wvBackendScreen(WinEntry* e, int& sw, int& sh, int& ww, int& wh) {
    sw = 1920; sh = 1080; ww = 1920; wh = 1080;
    GdkDisplay* disp = gdk_display_get_default();
    GdkWindow* gdkw = getLinuxWidget(e) ? gtk_widget_get_window(getLinuxWidget(e)) : nullptr;
    GdkMonitor* mon = (disp && gdkw) ? gdk_display_get_monitor_at_window(disp, gdkw)
                                   : (disp ? gdk_display_get_primary_monitor(disp) : nullptr);
    if (mon) {
        GdkRectangle geo{}, work{};
        gdk_monitor_get_geometry(mon, &geo);
        gdk_monitor_get_workarea(mon, &work);
        sw = geo.width; sh = geo.height;
        ww = work.width; wh = work.height;
    }
}
void wvBackendSetDarkMode(WinEntry* e) {
    if (GtkSettings* gs = gtk_settings_get_default()) {
        g_object_set(gs, "gtk-application-prefer-dark-theme", e->darkMode ? TRUE : FALSE, nullptr);
    }
}
void wvBackendSetOpacity(WinEntry* e, double alpha) {
    if (GtkWidget* gw = getLinuxWidget(e)) gtk_widget_set_opacity(gw, alpha);
}
bool wvBackendSetIcon(WinEntry* e, const std::string& path, std::string& errOut) {
    if (GtkWindow* gw = getLinuxWindow(e)) {
        GError* gerr = nullptr;
        if (!gtk_window_set_icon_from_file(gw, path.c_str(), &gerr)) {
            errOut = std::string("Failed to load icon '") + path + "': " +
                     (gerr && gerr->message ? gerr->message : "unknown error");
            if (gerr) g_error_free(gerr);
            return false;
        }
    }
    return true;
}

void wvBackendServeFolder(WinEntry* e, const std::string& /*host*/, const std::string& /*dir*/) {
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        ensureCustomSchemesRegistered(webkit_web_view_get_context(wv));
    }
}
void wvBackendAddRequestFilter(WinEntry* e, const std::string& /*pattern*/) {
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        ensureCustomSchemesRegistered(webkit_web_view_get_context(wv));
    }
}
void wvBackendReload(WinEntry* e) {
    if (WebKitWebView* wv = getLinuxWebView(e)) webkit_web_view_reload(wv);
    else webview_eval(e->wv, "location.reload();");
}
void wvBackendStop(WinEntry* e)    { if (WebKitWebView* wv = getLinuxWebView(e)) webkit_web_view_stop_loading(wv); }
void wvBackendBack(WinEntry* e)    { if (WebKitWebView* wv = getLinuxWebView(e)) webkit_web_view_go_back(wv); }
void wvBackendForward(WinEntry* e) { if (WebKitWebView* wv = getLinuxWebView(e)) webkit_web_view_go_forward(wv); }
bool wvBackendCanGoBack(WinEntry* e) {
    WebKitWebView* wv = getLinuxWebView(e);
    return wv ? (webkit_web_view_can_go_back(wv) != FALSE) : false;
}
bool wvBackendCanGoForward(WinEntry* e) {
    WebKitWebView* wv = getLinuxWebView(e);
    return wv ? (webkit_web_view_can_go_forward(wv) != FALSE) : false;
}
double wvBackendGetZoom(WinEntry* e) {
    if (WebKitWebView* wv = getLinuxWebView(e)) return webkit_web_view_get_zoom_level(wv);
    return e->zoomFactor;
}
void wvBackendSetZoom(WinEntry* e) {
    if (WebKitWebView* wv = getLinuxWebView(e)) webkit_web_view_set_zoom_level(wv, e->zoomFactor);
}
void wvBackendApplySettings(WinEntry* e) {
    WebKitWebView* wv = getLinuxWebView(e);
    if (!wv) return;
    if (WebKitSettings* settings = webkit_web_view_get_settings(wv)) {
        if (!e->userAgent.empty()) webkit_settings_set_user_agent(settings, e->userAgent.c_str());
        webkit_settings_set_enable_developer_extras(settings, e->devToolsEnabled ? TRUE : FALSE);
    }
    webkit_web_view_set_zoom_level(wv, e->zoomFactor);
#if WEBKIT_CHECK_VERSION(2, 30, 0)
    webkit_web_view_set_is_muted(wv, e->muted ? TRUE : FALSE);
#endif
    if (e->hasBgColor) {
        GdkRGBA rgba{ e->bgR / 255.0, e->bgG / 255.0, e->bgB / 255.0, e->bgA / 255.0 };
        webkit_web_view_set_background_color(wv, &rgba);
    }
}
void wvBackendOpenDevTools(WinEntry* e) {
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        if (WebKitWebInspector* ins = webkit_web_view_get_inspector(wv)) {
            webkit_web_inspector_show(ins);
        }
    }
}
void wvBackendClearCache(WinEntry* e) {
    if (WebKitWebView* wv = getLinuxWebView(e)) {
        if (WebKitWebContext* ctx = webkit_web_view_get_context(wv)) {
            webkit_web_context_clear_cache(ctx);
        }
    }
}
void wvBackendClearCookies(WinEntry* e) {
    WebKitWebView* wv = getLinuxWebView(e);
    WebKitWebsiteDataManager* wdm = wv ? webkit_web_view_get_website_data_manager(wv) : nullptr;
    if (wdm) {
        webkit_website_data_manager_clear(wdm, WEBKIT_WEBSITE_DATA_COOKIES, 0, nullptr, nullptr, nullptr);
    }
}
bool wvBackendIsMuted(WinEntry* e) {
#if WEBKIT_CHECK_VERSION(2, 30, 0)
    if (WebKitWebView* wv = getLinuxWebView(e)) return webkit_web_view_get_is_muted(wv) != FALSE;
#endif
    return e->muted;
}

void wvBackendScreenshotAsync(WinEntry* e, const std::string& path, const std::string& /*fmt*/, int futPin) {
    WebKitWebView* wv = getLinuxWebView(e);
    if (!wv) {
        wvRejectMsgAndUnpin(rt().vm, futPin, "WebKitWebView is not ready.");
        return;
    }
    auto* ctx = new LinuxSnapshotCtx{ futPin, path };
    webkit_web_view_get_snapshot(wv, WEBKIT_SNAPSHOT_REGION_VISIBLE, WEBKIT_SNAPSHOT_OPTIONS_NONE,
                                 nullptr, onLinuxSnapshotDone, ctx);
}

void wvBackendPrintToPdfAsync(WinEntry* e, const std::string& path, zeraValue /*opts*/, int futPin) {
    WebKitWebView* wv = getLinuxWebView(e);
    if (!wv) {
        wvRejectMsgAndUnpin(rt().vm, futPin, "WebKitWebView is not ready.");
        return;
    }
    char resolvedDir[PATH_MAX];
    std::string absPath = path;
    if (!path.empty() && path[0] != '/') {
        if (getcwd(resolvedDir, sizeof(resolvedDir))) {
            absPath = std::string(resolvedDir) + "/" + path;
        }
    }
    std::string uri = "file://" + absPath;
    WebKitPrintOperation* op = webkit_print_operation_new(wv);
    GtkPrintSettings* ps = gtk_print_settings_new();
    gtk_print_settings_set(ps, GTK_PRINT_SETTINGS_PRINTER, "Print to File");
    gtk_print_settings_set(ps, GTK_PRINT_SETTINGS_OUTPUT_URI, uri.c_str());
    gtk_print_settings_set(ps, GTK_PRINT_SETTINGS_OUTPUT_FILE_FORMAT, "pdf");
    webkit_print_operation_set_print_settings(op, ps);
    g_object_unref(ps);

    g_signal_connect(op, "finished", G_CALLBACK(onLinuxPrintFinished),
                     reinterpret_cast<gpointer>(static_cast<intptr_t>(futPin)));
    g_signal_connect(op, "failed", G_CALLBACK(onLinuxPrintFailed),
                     reinterpret_cast<gpointer>(static_cast<intptr_t>(futPin)));
    webkit_print_operation_print(op);
}

void wvBackendClearBrowsingDataAsync(WinEntry* e, const std::string& kind, int futPin) {
    WebKitWebView* wv = getLinuxWebView(e);
    WebKitWebsiteDataManager* wdm = wv ? webkit_web_view_get_website_data_manager(wv) : nullptr;
    if (!wdm) {
        wvResolveAndUnpin(rt().vm, futPin, zera_valBool(false));
        return;
    }
    WebKitWebsiteDataTypes types = WEBKIT_WEBSITE_DATA_ALL;
    if (kind == "cache") types = static_cast<WebKitWebsiteDataTypes>(WEBKIT_WEBSITE_DATA_DISK_CACHE | WEBKIT_WEBSITE_DATA_MEMORY_CACHE);
    else if (kind == "cookies") types = WEBKIT_WEBSITE_DATA_COOKIES;
    else if (kind == "storage") types = static_cast<WebKitWebsiteDataTypes>(WEBKIT_WEBSITE_DATA_LOCAL_STORAGE | WEBKIT_WEBSITE_DATA_INDEXEDDB_DATABASES);

    webkit_website_data_manager_clear(wdm, types, 0, nullptr, onLinuxDataClearedDone,
                                      reinterpret_cast<gpointer>(static_cast<intptr_t>(futPin)));
}

void wvBackendCookiesAsync(WinEntry* e, const std::string& url, int futPin) {
#if WEBKIT_CHECK_VERSION(2, 20, 0)
    WebKitWebView* wv = getLinuxWebView(e);
    WebKitWebsiteDataManager* wdm = wv ? webkit_web_view_get_website_data_manager(wv) : nullptr;
    WebKitCookieManager* cm = wdm ? webkit_website_data_manager_get_cookie_manager(wdm) : nullptr;
    if (!cm) {
        wvResolveAndUnpin(rt().vm, futPin, zera_valArray(rt().vm));
        return;
    }
    std::string target = url.empty() ? wvBackendGetUrl(e) : url;
    webkit_cookie_manager_get_cookies(cm, target.c_str(), nullptr, onLinuxCookiesDone,
                                      reinterpret_cast<gpointer>(static_cast<intptr_t>(futPin)));
#else
    (void)e; (void)url;
    wvResolveAndUnpin(rt().vm, futPin, zera_valArray(rt().vm));
#endif
}

void wvBackendSetCookie(WinEntry* e, const std::string& name, const std::string& value,
                        const std::string& domain, const std::string& path,
                        bool httpOnly, bool secure) {
#if WEBKIT_CHECK_VERSION(2, 20, 0)
    WebKitWebView* wv = getLinuxWebView(e);
    WebKitWebsiteDataManager* wdm = wv ? webkit_web_view_get_website_data_manager(wv) : nullptr;
    WebKitCookieManager* cm = wdm ? webkit_website_data_manager_get_cookie_manager(wdm) : nullptr;
    if (!cm) return;
    SoupCookie* ck = soup_cookie_new(name.c_str(), value.c_str(), domain.c_str(),
                                     path.empty() ? "/" : path.c_str(), -1);
    if (!ck) return;
    soup_cookie_set_http_only(ck, httpOnly ? TRUE : FALSE);
    soup_cookie_set_secure(ck, secure ? TRUE : FALSE);
    webkit_cookie_manager_add_cookie(cm, ck, nullptr, nullptr, nullptr);
    soup_cookie_free(ck);
#else
    (void)e; (void)name; (void)value; (void)domain; (void)path; (void)httpOnly; (void)secure;
#endif
}

void wvBackendDeleteCookies(WinEntry* e, const std::string& name, const std::string& url) {
#if WEBKIT_CHECK_VERSION(2, 20, 0)
    WebKitWebView* wv = getLinuxWebView(e);
    WebKitWebsiteDataManager* wdm = wv ? webkit_web_view_get_website_data_manager(wv) : nullptr;
    WebKitCookieManager* cm = wdm ? webkit_website_data_manager_get_cookie_manager(wdm) : nullptr;
    if (!cm) return;
    std::string target = url.empty() ? wvBackendGetUrl(e) : url;
    if (!target.empty()) {
        webkit_cookie_manager_delete_cookies_for_domain(cm, target.c_str());
    }
    (void)name;
#else
    (void)e; (void)name; (void)url;
#endif
}

bool wvBackendWatchFolder(WinEntry* e, const std::string& dir, std::string& errOut) {
    wvBackendUnwatchFolder(e);
    int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (fd < 0) {
        errOut = "watchFolder(): inotify_init1 failed.";
        return false;
    }
    int wd = inotify_add_watch(fd, dir.c_str(),
                               IN_CLOSE_WRITE | IN_CREATE | IN_DELETE | IN_MOVED_TO | IN_MOVED_FROM);
    if (wd < 0) {
        close(fd);
        errOut = "watchFolder(): failed to watch directory '" + dir + "'.";
        return false;
    }
    e->watchFd = fd;
    e->watchDirFd = wd;
    e->watchFolderPath = dir;
    e->watchLastMs = 0;
    return true;
}

void wvBackendUnwatchFolder(WinEntry* e) {
    if (e->watchFd >= 0) {
        if (e->watchDirFd >= 0) {
            inotify_rm_watch(e->watchFd, e->watchDirFd);
            e->watchDirFd = -1;
        }
        close(e->watchFd);
        e->watchFd = -1;
    }
    e->watchFolderPath.clear();
}

bool wvBackendPollWatchers() {
    bool didWork = false;
    uint64_t nowMs = monotonicMs();
    char buf[4096];
    for (auto& kv : rt().windows) {
        WinEntry* win = kv.second.get();
        if (!win || win->closed || win->watchFd < 0) continue;
        bool sawEvent = false;
        ssize_t n = 0;
        while ((n = read(win->watchFd, buf, sizeof(buf))) > 0) {
            sawEvent = true;
        }
        if (sawEvent && (win->watchLastMs == 0 || nowMs - win->watchLastMs >= 80)) {
            win->watchLastMs = nowMs;
            didWork = true;
            wvBackendNotifyWatchTrigger(win);
        }
    }
    return didWork;
}

bool wvPlatformTick() {
    int n = 0;
    while (n < 128 && gtk_events_pending()) {
        gtk_main_iteration_do(FALSE);
        n++;
    }
    return n > 0;
}

bool wvBackendIsAvailable() {
    return webkit_get_major_version() >= 2;
}

void wvBackendRuntimeInfo(bool& avail, std::string& rtVer, std::string& engine, std::string& plat) {
    plat = "linux";
    engine = "webkitgtk";
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%u.%u.%u",
                  webkit_get_major_version(), webkit_get_minor_version(), webkit_get_micro_version());
    rtVer = buf;
    avail = true;
}

} // namespace zwv

#endif // __linux__
