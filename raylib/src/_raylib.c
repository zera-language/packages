#include "rl_common.h"

ZERA_EXPORT bool zera_plugin_init(zeraVM* vm, zeraObjModule* mod) {
    zeraValue ver = zera_valCString(vm, RAYLIB_VERSION);
    zera_push(vm, ver);
    zera_moduleExportVal(vm, mod, "VERSION", ver);
    zera_pop(vm);

    return rl_registerCore(vm, mod) &&
           rl_registerInput(vm, mod) &&
           rl_registerShapes(vm, mod) &&
           rl_registerTextures(vm, mod) &&
           rl_registerText(vm, mod) &&
           rl_registerModels(vm, mod) &&
           rl_registerAudio(vm, mod);
}
