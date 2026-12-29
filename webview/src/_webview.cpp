#include "wv_common.h"

extern "C" ZERA_EXPORT bool zera_plugin_init(zeraVM* vm, zeraObjModule* mod) {
    zeraValue ver = zera_valCString(vm, ZERA_WEBVIEW_VERSION);
    zera_push(vm, ver);
    zera_moduleExportVal(vm, mod, "VERSION", ver);
    zera_pop(vm);

    return wv_registerApp(vm, mod) &&
           wv_registerWindow(vm, mod) &&
           wv_registerCallbacks(vm, mod) &&
           wv_registerDialogs(vm, mod) &&
           wv_registerMenuTray(vm, mod);
}
