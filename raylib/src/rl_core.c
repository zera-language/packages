#include "rl_common.h"

/* ---- Window & Monitor ---- */

RL_DEFINE_VOID0(rl_closeWindow, CloseWindow)
RL_DEFINE_BOOL0(rl_windowShouldClose, WindowShouldClose)
RL_DEFINE_BOOL0(rl_isWindowReady, IsWindowReady)
RL_DEFINE_BOOL0(rl_isWindowFullscreen, IsWindowFullscreen)
RL_DEFINE_BOOL0(rl_isWindowHidden, IsWindowHidden)
RL_DEFINE_BOOL0(rl_isWindowMinimized, IsWindowMinimized)
RL_DEFINE_BOOL0(rl_isWindowMaximized, IsWindowMaximized)
RL_DEFINE_BOOL0(rl_isWindowFocused, IsWindowFocused)
RL_DEFINE_BOOL0(rl_isWindowResized, IsWindowResized)
RL_DEFINE_BOOL0(rl_isCursorHidden, IsCursorHidden)
RL_DEFINE_BOOL0(rl_isCursorOnScreen, IsCursorOnScreen)
RL_DEFINE_BOOL0(rl_isFileDropped, IsFileDropped)

RL_DEFINE_VOID0(rl_toggleFullscreen, ToggleFullscreen)
RL_DEFINE_VOID0(rl_toggleBorderlessWindowed, ToggleBorderlessWindowed)
RL_DEFINE_VOID0(rl_maximizeWindow, MaximizeWindow)
RL_DEFINE_VOID0(rl_minimizeWindow, MinimizeWindow)
RL_DEFINE_VOID0(rl_restoreWindow, RestoreWindow)
RL_DEFINE_VOID0(rl_setWindowFocused, SetWindowFocused)
RL_DEFINE_VOID0(rl_enableEventWaiting, EnableEventWaiting)
RL_DEFINE_VOID0(rl_disableEventWaiting, DisableEventWaiting)
RL_DEFINE_VOID0(rl_showCursor, ShowCursor)
RL_DEFINE_VOID0(rl_hideCursor, HideCursor)
RL_DEFINE_VOID0(rl_enableCursor, EnableCursor)
RL_DEFINE_VOID0(rl_disableCursor, DisableCursor)
RL_DEFINE_VOID0(rl_beginDrawing, BeginDrawing)
RL_DEFINE_VOID0(rl_endDrawing, EndDrawing)
RL_DEFINE_VOID0(rl_endMode2D, EndMode2D)
RL_DEFINE_VOID0(rl_endMode3D, EndMode3D)
RL_DEFINE_VOID0(rl_endTextureMode, EndTextureMode)
RL_DEFINE_VOID0(rl_endShaderMode, EndShaderMode)
RL_DEFINE_VOID0(rl_endBlendMode, EndBlendMode)
RL_DEFINE_VOID0(rl_endScissorMode, EndScissorMode)
RL_DEFINE_VOID0(rl_swapScreenBuffer, SwapScreenBuffer)
RL_DEFINE_VOID0(rl_pollInputEvents, PollInputEvents)

RL_DEFINE_INT0(rl_getScreenWidth, GetScreenWidth)
RL_DEFINE_INT0(rl_getScreenHeight, GetScreenHeight)
RL_DEFINE_INT0(rl_getRenderWidth, GetRenderWidth)
RL_DEFINE_INT0(rl_getRenderHeight, GetRenderHeight)
RL_DEFINE_INT0(rl_getMonitorCount, GetMonitorCount)
RL_DEFINE_INT0(rl_getCurrentMonitor, GetCurrentMonitor)
RL_DEFINE_INT0(rl_getFPS, GetFPS)

RL_DEFINE_FLT0(rl_getFrameTime, GetFrameTime)
RL_DEFINE_FLT0(rl_getTime, GetTime)

static bool rl_initWindow(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0; const char* title = NULL;
    if (!rl_expectInt(vm, args[0], "initWindow", &w) ||
        !rl_expectInt(vm, args[1], "initWindow", &h) ||
        !rl_expectStr(vm, args[2], "initWindow", &title)) return false;
    InitWindow(w, h, title);
    *out = zera_valNull();
    return true;
}

static bool rl_isWindowState(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int flag = 0;
    if (!rl_expectInt(vm, args[0], "isWindowState", &flag)) return false;
    *out = zera_valBool(IsWindowState((unsigned int)flag));
    return true;
}

static bool rl_setWindowState(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int flags = 0;
    if (!rl_expectInt(vm, args[0], "setWindowState", &flags)) return false;
    SetWindowState((unsigned int)flags);
    *out = zera_valNull();
    return true;
}

static bool rl_clearWindowState(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int flags = 0;
    if (!rl_expectInt(vm, args[0], "clearWindowState", &flags)) return false;
    ClearWindowState((unsigned int)flags);
    *out = zera_valNull();
    return true;
}

static bool rl_setWindowIcon(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "setWindowIcon");
    if (img == NULL) return false;
    SetWindowIcon(*img);
    *out = zera_valNull();
    return true;
}

static bool rl_setWindowTitle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* title = NULL;
    if (!rl_expectStr(vm, args[0], "setWindowTitle", &title)) return false;
    SetWindowTitle(title);
    *out = zera_valNull();
    return true;
}

static bool rl_setWindowPosition(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int x = 0, y = 0;
    if (!rl_expectInt(vm, args[0], "setWindowPosition", &x) ||
        !rl_expectInt(vm, args[1], "setWindowPosition", &y)) return false;
    SetWindowPosition(x, y);
    *out = zera_valNull();
    return true;
}

RL_DEFINE_INT1_VOID(rl_setWindowMonitor, "setWindowMonitor", SetWindowMonitor)

static bool rl_setWindowMinSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0;
    if (!rl_expectInt(vm, args[0], "setWindowMinSize", &w) ||
        !rl_expectInt(vm, args[1], "setWindowMinSize", &h)) return false;
    SetWindowMinSize(w, h);
    *out = zera_valNull();
    return true;
}

static bool rl_setWindowMaxSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0;
    if (!rl_expectInt(vm, args[0], "setWindowMaxSize", &w) ||
        !rl_expectInt(vm, args[1], "setWindowMaxSize", &h)) return false;
    SetWindowMaxSize(w, h);
    *out = zera_valNull();
    return true;
}

static bool rl_setWindowSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0;
    if (!rl_expectInt(vm, args[0], "setWindowSize", &w) ||
        !rl_expectInt(vm, args[1], "setWindowSize", &h)) return false;
    SetWindowSize(w, h);
    *out = zera_valNull();
    return true;
}

static bool rl_setWindowOpacity(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    float op = 1.0f;
    if (!rl_expectFloat(vm, args[0], "setWindowOpacity", &op)) return false;
    SetWindowOpacity(op);
    *out = zera_valNull();
    return true;
}

static bool rl_getMonitorPosition(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int m = 0;
    if (!rl_expectInt(vm, args[0], "getMonitorPosition", &m)) return false;
    *out = rl_makeVec2(vm, GetMonitorPosition(m));
    return true;
}

static bool rl_getMonitorWidth(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int m = 0;
    if (!rl_expectInt(vm, args[0], "getMonitorWidth", &m)) return false;
    *out = zera_valInt(vm, GetMonitorWidth(m));
    return true;
}

static bool rl_getMonitorHeight(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int m = 0;
    if (!rl_expectInt(vm, args[0], "getMonitorHeight", &m)) return false;
    *out = zera_valInt(vm, GetMonitorHeight(m));
    return true;
}

static bool rl_getMonitorPhysicalWidth(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int m = 0;
    if (!rl_expectInt(vm, args[0], "getMonitorPhysicalWidth", &m)) return false;
    *out = zera_valInt(vm, GetMonitorPhysicalWidth(m));
    return true;
}

static bool rl_getMonitorPhysicalHeight(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int m = 0;
    if (!rl_expectInt(vm, args[0], "getMonitorPhysicalHeight", &m)) return false;
    *out = zera_valInt(vm, GetMonitorPhysicalHeight(m));
    return true;
}

static bool rl_getMonitorRefreshRate(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int m = 0;
    if (!rl_expectInt(vm, args[0], "getMonitorRefreshRate", &m)) return false;
    *out = zera_valInt(vm, GetMonitorRefreshRate(m));
    return true;
}

static bool rl_getMonitorName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int m = 0;
    if (!rl_expectInt(vm, args[0], "getMonitorName", &m)) return false;
    const char* name = GetMonitorName(m);
    *out = zera_valCString(vm, name != NULL ? name : "");
    return true;
}

static bool rl_getWindowPosition(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    *out = rl_makeVec2(vm, GetWindowPosition());
    return true;
}

static bool rl_getWindowScaleDPI(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    *out = rl_makeVec2(vm, GetWindowScaleDPI());
    return true;
}

static bool rl_setClipboardText(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* s = NULL;
    if (!rl_expectStr(vm, args[0], "setClipboardText", &s)) return false;
    SetClipboardText(s);
    *out = zera_valNull();
    return true;
}

static bool rl_getClipboardText(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    const char* s = GetClipboardText();
    *out = zera_valCString(vm, s != NULL ? s : "");
    return true;
}

/* ---- Drawing Modes ---- */

static bool rl_clearBackground(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Color c;
    if (!rl_expectColor(vm, args[0], "clearBackground", &c)) return false;
    ClearBackground(c);
    *out = zera_valNull();
    return true;
}

static bool rl_beginMode2D(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Camera2D cam;
    if (!rl_expectCam2D(vm, args[0], "beginMode2D", &cam)) return false;
    BeginMode2D(cam);
    *out = zera_valNull();
    return true;
}

static bool rl_beginMode3D(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Camera3D cam;
    if (!rl_expectCam3D(vm, args[0], "beginMode3D", &cam)) return false;
    BeginMode3D(cam);
    *out = zera_valNull();
    return true;
}

static bool rl_beginTextureMode(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    RenderTexture2D* rt = rl_expectRenderTexture(vm, args[0], "beginTextureMode");
    if (rt == NULL) return false;
    BeginTextureMode(*rt);
    *out = zera_valNull();
    return true;
}

static bool rl_beginShaderMode(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Shader* sh = rl_expectShader(vm, args[0], "beginShaderMode");
    if (sh == NULL) return false;
    BeginShaderMode(*sh);
    *out = zera_valNull();
    return true;
}

RL_DEFINE_INT1_VOID(rl_beginBlendMode, "beginBlendMode", BeginBlendMode)

static bool rl_beginScissorMode(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int x = 0, y = 0, w = 0, h = 0;
    if (!rl_expectInt(vm, args[0], "beginScissorMode", &x) ||
        !rl_expectInt(vm, args[1], "beginScissorMode", &y) ||
        !rl_expectInt(vm, args[2], "beginScissorMode", &w) ||
        !rl_expectInt(vm, args[3], "beginScissorMode", &h)) return false;
    BeginScissorMode(x, y, w, h);
    *out = zera_valNull();
    return true;
}

/* ---- Shaders ---- */

static bool rl_loadShader(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* vs = NULL;
    const char* fs = NULL;
    if (!zera_isNull(args[0]) && !rl_expectStr(vm, args[0], "loadShader", &vs)) return false;
    if (!zera_isNull(args[1]) && !rl_expectStr(vm, args[1], "loadShader", &fs)) return false;
    Shader sh = LoadShader(vs, fs);
    *out = rl_boxShader(vm, sh);
    return !ZERA_IS_NULL(*out);
}

static bool rl_loadShaderFromMemory(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* vs = NULL;
    const char* fs = NULL;
    if (!zera_isNull(args[0]) && !rl_expectStr(vm, args[0], "loadShaderFromMemory", &vs)) return false;
    if (!zera_isNull(args[1]) && !rl_expectStr(vm, args[1], "loadShaderFromMemory", &fs)) return false;
    Shader sh = LoadShaderFromMemory(vs, fs);
    *out = rl_boxShader(vm, sh);
    return !ZERA_IS_NULL(*out);
}

RL_DEFINE_VALID(rl_isShaderValid, RL_TAG_SHADER, Shader, IsShaderValid(*p))

static bool rl_getShaderLocation(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Shader* sh = rl_expectShader(vm, args[0], "getShaderLocation");
    const char* uname = NULL;
    if (sh == NULL || !rl_expectStr(vm, args[1], "getShaderLocation", &uname)) return false;
    *out = zera_valInt(vm, GetShaderLocation(*sh, uname));
    return true;
}

static bool rl_getShaderLocationAttrib(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Shader* sh = rl_expectShader(vm, args[0], "getShaderLocationAttrib");
    const char* aname = NULL;
    if (sh == NULL || !rl_expectStr(vm, args[1], "getShaderLocationAttrib", &aname)) return false;
    *out = zera_valInt(vm, GetShaderLocationAttrib(*sh, aname));
    return true;
}

static bool rl_setShaderValue(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Shader* sh = rl_expectShader(vm, args[0], "setShaderValue");
    int loc = 0, utype = 0;
    if (sh == NULL ||
        !rl_expectInt(vm, args[1], "setShaderValue", &loc) ||
        !rl_expectInt(vm, args[3], "setShaderValue", &utype)) return false;

    if (utype == SHADER_UNIFORM_FLOAT) {
        float v = 0.0f;
        if (!rl_expectFloat(vm, args[2], "setShaderValue", &v)) return false;
        SetShaderValue(*sh, loc, &v, utype);
    } else if (utype == SHADER_UNIFORM_INT) {
        int v = 0;
        if (!rl_expectInt(vm, args[2], "setShaderValue", &v)) return false;
        SetShaderValue(*sh, loc, &v, utype);
    } else if (utype == SHADER_UNIFORM_VEC2) {
        Vector2 v;
        if (!rl_expectVec2(vm, args[2], "setShaderValue", &v)) return false;
        SetShaderValue(*sh, loc, &v, utype);
    } else if (utype == SHADER_UNIFORM_VEC3) {
        Vector3 v;
        if (!rl_expectVec3(vm, args[2], "setShaderValue", &v)) return false;
        SetShaderValue(*sh, loc, &v, utype);
    } else if (utype == SHADER_UNIFORM_VEC4) {
        Vector4 v;
        if (!rl_expectVec4(vm, args[2], "setShaderValue", &v)) return false;
        SetShaderValue(*sh, loc, &v, utype);
    } else {
        return zera_raiseError(vm, ZERA_ERR_VALUE, "setShaderValue() unsupported uniform type %d.", utype);
    }
    *out = zera_valNull();
    return true;
}

static bool rl_setShaderValueMatrix(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Shader* sh = rl_expectShader(vm, args[0], "setShaderValueMatrix");
    int loc = 0; Matrix m;
    if (sh == NULL ||
        !rl_expectInt(vm, args[1], "setShaderValueMatrix", &loc) ||
        !rl_expectMatrix(vm, args[2], "setShaderValueMatrix", &m)) return false;
    SetShaderValueMatrix(*sh, loc, m);
    *out = zera_valNull();
    return true;
}

static bool rl_setShaderValueTexture(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Shader* sh = rl_expectShader(vm, args[0], "setShaderValueTexture");
    int loc = 0;
    Texture2D* tex = rl_expectTexture(vm, args[2], "setShaderValueTexture");
    if (sh == NULL || tex == NULL ||
        !rl_expectInt(vm, args[1], "setShaderValueTexture", &loc)) return false;
    SetShaderValueTexture(*sh, loc, *tex);
    *out = zera_valNull();
    return true;
}

static bool rl_unloadShader(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectShader(vm, args[0], "unloadShader") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

/* ---- Screen-space & Camera ---- */

static bool rl_getScreenToWorldRay(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 pos; Camera3D cam;
    if (!rl_expectVec2(vm, args[0], "getScreenToWorldRay", &pos) ||
        !rl_expectCam3D(vm, args[1], "getScreenToWorldRay", &cam)) return false;
    *out = rl_makeRay(vm, GetScreenToWorldRay(pos, cam));
    return true;
}

static bool rl_getScreenToWorldRayEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 pos; Camera3D cam; int w = 0, h = 0;
    if (!rl_expectVec2(vm, args[0], "getScreenToWorldRayEx", &pos) ||
        !rl_expectCam3D(vm, args[1], "getScreenToWorldRayEx", &cam) ||
        !rl_expectInt(vm, args[2], "getScreenToWorldRayEx", &w) ||
        !rl_expectInt(vm, args[3], "getScreenToWorldRayEx", &h)) return false;
    *out = rl_makeRay(vm, GetScreenToWorldRayEx(pos, cam, w, h));
    return true;
}

static bool rl_getWorldToScreen(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector3 pos; Camera3D cam;
    if (!rl_expectVec3(vm, args[0], "getWorldToScreen", &pos) ||
        !rl_expectCam3D(vm, args[1], "getWorldToScreen", &cam)) return false;
    *out = rl_makeVec2(vm, GetWorldToScreen(pos, cam));
    return true;
}

static bool rl_getWorldToScreenEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector3 pos; Camera3D cam; int w = 0, h = 0;
    if (!rl_expectVec3(vm, args[0], "getWorldToScreenEx", &pos) ||
        !rl_expectCam3D(vm, args[1], "getWorldToScreenEx", &cam) ||
        !rl_expectInt(vm, args[2], "getWorldToScreenEx", &w) ||
        !rl_expectInt(vm, args[3], "getWorldToScreenEx", &h)) return false;
    *out = rl_makeVec2(vm, GetWorldToScreenEx(pos, cam, w, h));
    return true;
}

static bool rl_getWorldToScreen2D(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 pos; Camera2D cam;
    if (!rl_expectVec2(vm, args[0], "getWorldToScreen2D", &pos) ||
        !rl_expectCam2D(vm, args[1], "getWorldToScreen2D", &cam)) return false;
    *out = rl_makeVec2(vm, GetWorldToScreen2D(pos, cam));
    return true;
}

static bool rl_getScreenToWorld2D(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 pos; Camera2D cam;
    if (!rl_expectVec2(vm, args[0], "getScreenToWorld2D", &pos) ||
        !rl_expectCam2D(vm, args[1], "getScreenToWorld2D", &cam)) return false;
    *out = rl_makeVec2(vm, GetScreenToWorld2D(pos, cam));
    return true;
}

static bool rl_getCameraMatrix(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Camera3D cam;
    if (!rl_expectCam3D(vm, args[0], "getCameraMatrix", &cam)) return false;
    *out = rl_makeMatrix(vm, GetCameraMatrix(cam));
    return true;
}

static bool rl_getCameraMatrix2D(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Camera2D cam;
    if (!rl_expectCam2D(vm, args[0], "getCameraMatrix2D", &cam)) return false;
    *out = rl_makeMatrix(vm, GetCameraMatrix2D(cam));
    return true;
}

static zeraValue rl_cam3DToMap(zeraVM* vm, Camera3D cam) {
    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    zeraValue pos = rl_makeVec3(vm, cam.position);
    zera_push(vm, pos);
    zera_mapSetStr(vm, m, "position", pos);
    zera_pop(vm);
    zeraValue tgt = rl_makeVec3(vm, cam.target);
    zera_push(vm, tgt);
    zera_mapSetStr(vm, m, "target", tgt);
    zera_pop(vm);
    zeraValue up = rl_makeVec3(vm, cam.up);
    zera_push(vm, up);
    zera_mapSetStr(vm, m, "up", up);
    zera_pop(vm);
    zera_mapSetStr(vm, m, "fovy", zera_valFloat((double)cam.fovy));
    zera_mapSetStr(vm, m, "projection", zera_valInt(vm, cam.projection));
    zera_pop(vm);
    return m;
}

static bool rl_updateCamera(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Camera3D cam; int mode = 0;
    if (!rl_expectCam3D(vm, args[0], "updateCamera", &cam) ||
        !rl_expectInt(vm, args[1], "updateCamera", &mode)) return false;
    UpdateCamera(&cam, mode);
    *out = rl_cam3DToMap(vm, cam);
    return true;
}

static bool rl_updateCameraPro(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Camera3D cam; Vector3 mov, rot; float zoom = 0.0f;
    if (!rl_expectCam3D(vm, args[0], "updateCameraPro", &cam) ||
        !rl_expectVec3(vm, args[1], "updateCameraPro", &mov) ||
        !rl_expectVec3(vm, args[2], "updateCameraPro", &rot) ||
        !rl_expectFloat(vm, args[3], "updateCameraPro", &zoom)) return false;
    UpdateCameraPro(&cam, mov, rot, zoom);
    *out = rl_cam3DToMap(vm, cam);
    return true;
}

/* ---- Timing, Random, Misc, Compression & Hashing ---- */

RL_DEFINE_INT1_VOID(rl_setTargetFPS, "setTargetFPS", SetTargetFPS)

static bool rl_waitTime(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    double sec = 0.0;
    if (!rl_expectNum(vm, args[0], "waitTime", &sec)) return false;
    WaitTime(sec);
    *out = zera_valNull();
    return true;
}

static bool rl_setRandomSeed(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int seed = 0;
    if (!rl_expectInt(vm, args[0], "setRandomSeed", &seed)) return false;
    SetRandomSeed((unsigned int)seed);
    *out = zera_valNull();
    return true;
}

static bool rl_getRandomValue(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int lo = 0, hi = 0;
    if (!rl_expectInt(vm, args[0], "getRandomValue", &lo) ||
        !rl_expectInt(vm, args[1], "getRandomValue", &hi)) return false;
    *out = zera_valInt(vm, GetRandomValue(lo, hi));
    return true;
}

static bool rl_takeScreenshot(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* path = NULL;
    if (!rl_expectStr(vm, args[0], "takeScreenshot", &path)) return false;
    TakeScreenshot(path);
    *out = zera_valNull();
    return true;
}

static bool rl_setConfigFlags(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int flags = 0;
    if (!rl_expectInt(vm, args[0], "setConfigFlags", &flags)) return false;
    SetConfigFlags((unsigned int)flags);
    *out = zera_valNull();
    return true;
}

RL_DEFINE_INT1_VOID(rl_setTraceLogLevel, "setTraceLogLevel", SetTraceLogLevel)

static bool rl_openURL(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* url = NULL;
    if (!rl_expectStr(vm, args[0], "openURL", &url)) return false;
    OpenURL(url);
    *out = zera_valNull();
    return true;
}

static bool rl_compressText(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (!zera_isString(args[0])) return zera_raiseError(vm, ZERA_ERR_TYPE, "compressData() expects a string.");
    const char* src = zera_asCString(args[0]);
    int srcLen = (int)strlen(src);
    int compSize = 0;
    unsigned char* comp = CompressData((const unsigned char*)src, srcLen, &compSize);
    if (comp == NULL) {
        *out = zera_valNull();
        return true;
    }
    int b64Len = 0;
    char* b64 = EncodeDataBase64(comp, compSize, &b64Len);
    MemFree(comp);
    *out = b64 != NULL ? zera_valString(vm, b64, b64Len) : zera_valNull();
    if (b64 != NULL) MemFree(b64);
    return true;
}

static bool rl_decompressText(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* b64 = NULL;
    if (!rl_expectStr(vm, args[0], "decompressData", &b64)) return false;
    int compLen = 0;
    unsigned char* comp = DecodeDataBase64((const unsigned char*)b64, &compLen);
    if (comp == NULL) return zera_raiseError(vm, ZERA_ERR_VALUE, "decompressData() invalid base64 payload.");
    int dataLen = 0;
    unsigned char* raw = DecompressData(comp, compLen, &dataLen);
    MemFree(comp);
    if (raw == NULL) return zera_raiseError(vm, ZERA_ERR_VALUE, "decompressData() decompression failed.");
    *out = zera_valString(vm, (const char*)raw, dataLen);
    MemFree(raw);
    return true;
}

static bool rl_encodeBase64(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* s = NULL;
    if (!rl_expectStr(vm, args[0], "encodeDataBase64", &s)) return false;
    int outLen = 0;
    char* b64 = EncodeDataBase64((const unsigned char*)s, (int)strlen(s), &outLen);
    *out = b64 != NULL ? zera_valString(vm, b64, outLen) : zera_valNull();
    if (b64 != NULL) MemFree(b64);
    return true;
}

static bool rl_decodeBase64(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* b64 = NULL;
    if (!rl_expectStr(vm, args[0], "decodeDataBase64", &b64)) return false;
    int outLen = 0;
    unsigned char* raw = DecodeDataBase64((const unsigned char*)b64, &outLen);
    if (raw == NULL) {
        *out = zera_valNull();
        return true;
    }
    *out = zera_valString(vm, (const char*)raw, outLen);
    MemFree(raw);
    return true;
}

static bool rl_computeCRC32(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* s = NULL;
    if (!rl_expectStr(vm, args[0], "computeCRC32", &s)) return false;
    int len = (int)strlen(s);
    unsigned int crc = ComputeCRC32((unsigned char*)s, len);
    *out = zera_valInt(vm, (int64_t)crc);
    return true;
}

static bool rl_loadDroppedFiles(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    FilePathList files = LoadDroppedFiles();
    zeraValue arr = zera_valArray(vm);
    zera_push(vm, arr);
    for (unsigned int i = 0; i < files.count; i++) {
        zeraValue p = zera_valCString(vm, files.paths[i]);
        zera_arrayAppend(vm, arr, p);
    }
    zera_pop(vm);
    UnloadDroppedFiles(files);
    *out = arr;
    return true;
}

/* ---- Automation Events ---- */

static bool rl_loadAutomationEventList(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* path = NULL;
    if (!zera_isNull(args[0]) && !rl_expectStr(vm, args[0], "loadAutomationEventList", &path)) return false;
    AutomationEventList list = LoadAutomationEventList(path);
    *out = rl_boxAutoEvents(vm, list);
    return !ZERA_IS_NULL(*out);
}

static bool rl_exportAutomationEventList(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    AutomationEventList* list = rl_expectAutoEvents(vm, args[0], "exportAutomationEventList");
    const char* path = NULL;
    if (list == NULL || !rl_expectStr(vm, args[1], "exportAutomationEventList", &path)) return false;
    *out = zera_valBool(ExportAutomationEventList(*list, path));
    return true;
}

static bool rl_unloadAutomationEventList(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectAutoEvents(vm, args[0], "unloadAutomationEventList") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

static bool rl_setAutomationEventList(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    AutomationEventList* list = rl_expectAutoEvents(vm, args[0], "setAutomationEventList");
    if (list == NULL) return false;
    SetAutomationEventList(list);
    *out = zera_valNull();
    return true;
}

RL_DEFINE_INT1_VOID(rl_setAutomationEventBaseFrame, "setAutomationEventBaseFrame", SetAutomationEventBaseFrame)
RL_DEFINE_VOID0(rl_startAutomationEventRecording, StartAutomationEventRecording)
RL_DEFINE_VOID0(rl_stopAutomationEventRecording, StopAutomationEventRecording)

static const zeraModuleEntry rl_coreEntries[] = {
    ZERA_MODULE_FN("initWindow",               rl_initWindow,               3),
    ZERA_MODULE_FN("closeWindow",              rl_closeWindow,              0),
    ZERA_MODULE_FN("windowShouldClose",        rl_windowShouldClose,        0),
    ZERA_MODULE_FN("isWindowReady",            rl_isWindowReady,            0),
    ZERA_MODULE_FN("isWindowFullscreen",       rl_isWindowFullscreen,       0),
    ZERA_MODULE_FN("isWindowHidden",           rl_isWindowHidden,           0),
    ZERA_MODULE_FN("isWindowMinimized",        rl_isWindowMinimized,        0),
    ZERA_MODULE_FN("isWindowMaximized",        rl_isWindowMaximized,        0),
    ZERA_MODULE_FN("isWindowFocused",          rl_isWindowFocused,          0),
    ZERA_MODULE_FN("isWindowResized",          rl_isWindowResized,          0),
    ZERA_MODULE_FN("isWindowState",            rl_isWindowState,            1),
    ZERA_MODULE_FN("setWindowState",           rl_setWindowState,           1),
    ZERA_MODULE_FN("clearWindowState",         rl_clearWindowState,         1),
    ZERA_MODULE_FN("toggleFullscreen",         rl_toggleFullscreen,         0),
    ZERA_MODULE_FN("toggleBorderlessWindowed", rl_toggleBorderlessWindowed, 0),
    ZERA_MODULE_FN("maximizeWindow",           rl_maximizeWindow,           0),
    ZERA_MODULE_FN("minimizeWindow",           rl_minimizeWindow,           0),
    ZERA_MODULE_FN("restoreWindow",            rl_restoreWindow,            0),
    ZERA_MODULE_FN("setWindowIcon",            rl_setWindowIcon,            1),
    ZERA_MODULE_FN("setWindowTitle",           rl_setWindowTitle,           1),
    ZERA_MODULE_FN("setWindowPosition",        rl_setWindowPosition,        2),
    ZERA_MODULE_FN("setWindowMonitor",         rl_setWindowMonitor,         1),
    ZERA_MODULE_FN("setWindowMinSize",         rl_setWindowMinSize,         2),
    ZERA_MODULE_FN("setWindowMaxSize",         rl_setWindowMaxSize,         2),
    ZERA_MODULE_FN("setWindowSize",            rl_setWindowSize,            2),
    ZERA_MODULE_FN("setWindowOpacity",         rl_setWindowOpacity,         1),
    ZERA_MODULE_FN("setWindowFocused",         rl_setWindowFocused,         0),
    ZERA_MODULE_FN("getScreenWidth",           rl_getScreenWidth,           0),
    ZERA_MODULE_FN("getScreenHeight",          rl_getScreenHeight,          0),
    ZERA_MODULE_FN("getRenderWidth",           rl_getRenderWidth,           0),
    ZERA_MODULE_FN("getRenderHeight",          rl_getRenderHeight,          0),
    ZERA_MODULE_FN("getMonitorCount",          rl_getMonitorCount,          0),
    ZERA_MODULE_FN("getCurrentMonitor",        rl_getCurrentMonitor,        0),
    ZERA_MODULE_FN("getMonitorPosition",       rl_getMonitorPosition,       1),
    ZERA_MODULE_FN("getMonitorWidth",          rl_getMonitorWidth,          1),
    ZERA_MODULE_FN("getMonitorHeight",         rl_getMonitorHeight,         1),
    ZERA_MODULE_FN("getMonitorPhysicalWidth",  rl_getMonitorPhysicalWidth,  1),
    ZERA_MODULE_FN("getMonitorPhysicalHeight", rl_getMonitorPhysicalHeight, 1),
    ZERA_MODULE_FN("getMonitorRefreshRate",    rl_getMonitorRefreshRate,    1),
    ZERA_MODULE_FN("getMonitorName",           rl_getMonitorName,           1),
    ZERA_MODULE_FN("getWindowPosition",        rl_getWindowPosition,        0),
    ZERA_MODULE_FN("getWindowScaleDPI",        rl_getWindowScaleDPI,        0),
    ZERA_MODULE_FN("setClipboardText",         rl_setClipboardText,         1),
    ZERA_MODULE_FN("getClipboardText",         rl_getClipboardText,         0),
    ZERA_MODULE_FN("enableEventWaiting",       rl_enableEventWaiting,       0),
    ZERA_MODULE_FN("disableEventWaiting",      rl_disableEventWaiting,      0),
    ZERA_MODULE_FN("showCursor",               rl_showCursor,               0),
    ZERA_MODULE_FN("hideCursor",               rl_hideCursor,               0),
    ZERA_MODULE_FN("isCursorHidden",           rl_isCursorHidden,           0),
    ZERA_MODULE_FN("enableCursor",             rl_enableCursor,             0),
    ZERA_MODULE_FN("disableCursor",            rl_disableCursor,            0),
    ZERA_MODULE_FN("isCursorOnScreen",         rl_isCursorOnScreen,         0),
    ZERA_MODULE_FN("clearBackground",          rl_clearBackground,          1),
    ZERA_MODULE_FN("beginDrawing",             rl_beginDrawing,             0),
    ZERA_MODULE_FN("endDrawing",               rl_endDrawing,               0),
    ZERA_MODULE_FN("beginMode2D",              rl_beginMode2D,              1),
    ZERA_MODULE_FN("endMode2D",                rl_endMode2D,                0),
    ZERA_MODULE_FN("beginMode3D",              rl_beginMode3D,              1),
    ZERA_MODULE_FN("endMode3D",                rl_endMode3D,                0),
    ZERA_MODULE_FN("beginTextureMode",         rl_beginTextureMode,         1),
    ZERA_MODULE_FN("endTextureMode",           rl_endTextureMode,           0),
    ZERA_MODULE_FN("beginShaderMode",          rl_beginShaderMode,          1),
    ZERA_MODULE_FN("endShaderMode",            rl_endShaderMode,            0),
    ZERA_MODULE_FN("beginBlendMode",           rl_beginBlendMode,           1),
    ZERA_MODULE_FN("endBlendMode",             rl_endBlendMode,             0),
    ZERA_MODULE_FN("beginScissorMode",         rl_beginScissorMode,         4),
    ZERA_MODULE_FN("endScissorMode",           rl_endScissorMode,           0),
    ZERA_MODULE_FN("loadShader",               rl_loadShader,               2),
    ZERA_MODULE_FN("loadShaderFromMemory",     rl_loadShaderFromMemory,     2),
    ZERA_MODULE_FN("isShaderValid",            rl_isShaderValid,            1),
    ZERA_MODULE_FN("getShaderLocation",        rl_getShaderLocation,        2),
    ZERA_MODULE_FN("getShaderLocationAttrib",  rl_getShaderLocationAttrib,  2),
    ZERA_MODULE_FN("setShaderValue",           rl_setShaderValue,           4),
    ZERA_MODULE_FN("setShaderValueMatrix",     rl_setShaderValueMatrix,     3),
    ZERA_MODULE_FN("setShaderValueTexture",    rl_setShaderValueTexture,    3),
    ZERA_MODULE_FN("unloadShader",             rl_unloadShader,             1),
    ZERA_MODULE_FN("getScreenToWorldRay",      rl_getScreenToWorldRay,      2),
    ZERA_MODULE_FN("getScreenToWorldRayEx",    rl_getScreenToWorldRayEx,    4),
    ZERA_MODULE_FN("getWorldToScreen",         rl_getWorldToScreen,         2),
    ZERA_MODULE_FN("getWorldToScreenEx",       rl_getWorldToScreenEx,       4),
    ZERA_MODULE_FN("getWorldToScreen2D",       rl_getWorldToScreen2D,       2),
    ZERA_MODULE_FN("getScreenToWorld2D",       rl_getScreenToWorld2D,       2),
    ZERA_MODULE_FN("getCameraMatrix",          rl_getCameraMatrix,          1),
    ZERA_MODULE_FN("getCameraMatrix2D",        rl_getCameraMatrix2D,        1),
    ZERA_MODULE_FN("updateCamera",             rl_updateCamera,             2),
    ZERA_MODULE_FN("updateCameraPro",          rl_updateCameraPro,          4),
    ZERA_MODULE_FN("setTargetFPS",             rl_setTargetFPS,             1),
    ZERA_MODULE_FN("getFrameTime",             rl_getFrameTime,             0),
    ZERA_MODULE_FN("getTime",                  rl_getTime,                  0),
    ZERA_MODULE_FN("getFPS",                   rl_getFPS,                   0),
    ZERA_MODULE_FN("swapScreenBuffer",         rl_swapScreenBuffer,         0),
    ZERA_MODULE_FN("pollInputEvents",          rl_pollInputEvents,          0),
    ZERA_MODULE_FN("waitTime",                 rl_waitTime,                 1),
    ZERA_MODULE_FN("setRandomSeed",            rl_setRandomSeed,            1),
    ZERA_MODULE_FN("getRandomValue",           rl_getRandomValue,           2),
    ZERA_MODULE_FN("takeScreenshot",           rl_takeScreenshot,           1),
    ZERA_MODULE_FN("setConfigFlags",           rl_setConfigFlags,           1),
    ZERA_MODULE_FN("setTraceLogLevel",         rl_setTraceLogLevel,         1),
    ZERA_MODULE_FN("openURL",                  rl_openURL,                  1),
    ZERA_MODULE_FN("compressData",             rl_compressText,             1),
    ZERA_MODULE_FN("decompressData",           rl_decompressText,           1),
    ZERA_MODULE_FN("encodeDataBase64",         rl_encodeBase64,             1),
    ZERA_MODULE_FN("decodeDataBase64",         rl_decodeBase64,             1),
    ZERA_MODULE_FN("computeCRC32",             rl_computeCRC32,             1),
    ZERA_MODULE_FN("isFileDropped",            rl_isFileDropped,            0),
    ZERA_MODULE_FN("loadDroppedFiles",         rl_loadDroppedFiles,         0),
    ZERA_MODULE_FN("loadAutomationEventList",  rl_loadAutomationEventList,  1),
    ZERA_MODULE_FN("exportAutomationEventList",rl_exportAutomationEventList,2),
    ZERA_MODULE_FN("unloadAutomationEventList",rl_unloadAutomationEventList,1),
    ZERA_MODULE_FN("setAutomationEventList",   rl_setAutomationEventList,   1),
    ZERA_MODULE_FN("setAutomationEventBaseFrame",rl_setAutomationEventBaseFrame,1),
    ZERA_MODULE_FN("startAutomationEventRecording",rl_startAutomationEventRecording,0),
    ZERA_MODULE_FN("stopAutomationEventRecording", rl_stopAutomationEventRecording, 0),
};

bool rl_registerCore(zeraVM* vm, zeraObjModule* mod) {
    return zera_moduleExportEntries(
        vm, mod, rl_coreEntries, (int)(sizeof(rl_coreEntries) / sizeof(rl_coreEntries[0])));
}
