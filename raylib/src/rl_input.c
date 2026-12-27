#include "rl_common.h"

/* ---- Keyboard ---- */

RL_DEFINE_INT1_BOOL(rl_isKeyPressed, "isKeyPressed", IsKeyPressed)
RL_DEFINE_INT1_BOOL(rl_isKeyPressedRepeat, "isKeyPressedRepeat", IsKeyPressedRepeat)
RL_DEFINE_INT1_BOOL(rl_isKeyDown, "isKeyDown", IsKeyDown)
RL_DEFINE_INT1_BOOL(rl_isKeyReleased, "isKeyReleased", IsKeyReleased)
RL_DEFINE_INT1_BOOL(rl_isKeyUp, "isKeyUp", IsKeyUp)
RL_DEFINE_INT0(rl_getKeyPressed, GetKeyPressed)
RL_DEFINE_INT0(rl_getCharPressed, GetCharPressed)
RL_DEFINE_INT1_VOID(rl_setExitKey, "setExitKey", SetExitKey)

/* ---- Gamepad ---- */

RL_DEFINE_INT1_BOOL(rl_isGamepadAvailable, "isGamepadAvailable", IsGamepadAvailable)

static bool rl_getGamepadName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int gp = 0;
    if (!rl_expectInt(vm, args[0], "getGamepadName", &gp)) return false;
    const char* name = GetGamepadName(gp);
    *out = zera_valCString(vm, name != NULL ? name : "");
    return true;
}

static bool rl_isGamepadButtonPressed(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int gp = 0, btn = 0;
    if (!rl_expectInt(vm, args[0], "isGamepadButtonPressed", &gp) ||
        !rl_expectInt(vm, args[1], "isGamepadButtonPressed", &btn)) return false;
    *out = zera_valBool(IsGamepadButtonPressed(gp, btn));
    return true;
}

static bool rl_isGamepadButtonDown(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int gp = 0, btn = 0;
    if (!rl_expectInt(vm, args[0], "isGamepadButtonDown", &gp) ||
        !rl_expectInt(vm, args[1], "isGamepadButtonDown", &btn)) return false;
    *out = zera_valBool(IsGamepadButtonDown(gp, btn));
    return true;
}

static bool rl_isGamepadButtonReleased(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int gp = 0, btn = 0;
    if (!rl_expectInt(vm, args[0], "isGamepadButtonReleased", &gp) ||
        !rl_expectInt(vm, args[1], "isGamepadButtonReleased", &btn)) return false;
    *out = zera_valBool(IsGamepadButtonReleased(gp, btn));
    return true;
}

static bool rl_isGamepadButtonUp(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int gp = 0, btn = 0;
    if (!rl_expectInt(vm, args[0], "isGamepadButtonUp", &gp) ||
        !rl_expectInt(vm, args[1], "isGamepadButtonUp", &btn)) return false;
    *out = zera_valBool(IsGamepadButtonUp(gp, btn));
    return true;
}

RL_DEFINE_INT0(rl_getGamepadButtonPressed, GetGamepadButtonPressed)

static bool rl_getGamepadAxisCount(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int gp = 0;
    if (!rl_expectInt(vm, args[0], "getGamepadAxisCount", &gp)) return false;
    *out = zera_valInt(vm, GetGamepadAxisCount(gp));
    return true;
}

static bool rl_getGamepadAxisMovement(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int gp = 0, ax = 0;
    if (!rl_expectInt(vm, args[0], "getGamepadAxisMovement", &gp) ||
        !rl_expectInt(vm, args[1], "getGamepadAxisMovement", &ax)) return false;
    *out = zera_valFloat((double)GetGamepadAxisMovement(gp, ax));
    return true;
}

static bool rl_setGamepadMappings(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* map = NULL;
    if (!rl_expectStr(vm, args[0], "setGamepadMappings", &map)) return false;
    *out = zera_valInt(vm, SetGamepadMappings(map));
    return true;
}

static bool rl_setGamepadVibration(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int gp = 0; float l = 0, r = 0, dur = 0;
    if (!rl_expectInt(vm, args[0], "setGamepadVibration", &gp) ||
        !rl_expectFloat(vm, args[1], "setGamepadVibration", &l) ||
        !rl_expectFloat(vm, args[2], "setGamepadVibration", &r) ||
        !rl_expectFloat(vm, args[3], "setGamepadVibration", &dur)) return false;
    SetGamepadVibration(gp, l, r, dur);
    *out = zera_valNull();
    return true;
}

/* ---- Mouse ---- */

RL_DEFINE_INT0(rl_getMouseX, GetMouseX)
RL_DEFINE_INT0(rl_getMouseY, GetMouseY)
RL_DEFINE_FLT0(rl_getMouseWheelMove, GetMouseWheelMove)
RL_DEFINE_INT1_VOID(rl_setMouseCursor, "setMouseCursor", SetMouseCursor)

static bool rl_getMousePosition(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    *out = rl_makeVec2(vm, GetMousePosition());
    return true;
}

static bool rl_getMouseDelta(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    *out = rl_makeVec2(vm, GetMouseDelta());
    return true;
}

static bool rl_setMousePosition(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int x = 0, y = 0;
    if (!rl_expectInt(vm, args[0], "setMousePosition", &x) ||
        !rl_expectInt(vm, args[1], "setMousePosition", &y)) return false;
    SetMousePosition(x, y);
    *out = zera_valNull();
    return true;
}

static bool rl_setMouseOffset(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int x = 0, y = 0;
    if (!rl_expectInt(vm, args[0], "setMouseOffset", &x) ||
        !rl_expectInt(vm, args[1], "setMouseOffset", &y)) return false;
    SetMouseOffset(x, y);
    *out = zera_valNull();
    return true;
}

static bool rl_setMouseScale(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    float sx = 1.0f, sy = 1.0f;
    if (!rl_expectFloat(vm, args[0], "setMouseScale", &sx) ||
        !rl_expectFloat(vm, args[1], "setMouseScale", &sy)) return false;
    SetMouseScale(sx, sy);
    *out = zera_valNull();
    return true;
}

static bool rl_getMouseWheelMoveV(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    *out = rl_makeVec2(vm, GetMouseWheelMoveV());
    return true;
}

/* ---- Touch & Gestures ---- */

RL_DEFINE_INT0(rl_getTouchX, GetTouchX)
RL_DEFINE_INT0(rl_getTouchY, GetTouchY)
RL_DEFINE_INT0(rl_getTouchPointCount, GetTouchPointCount)

static bool rl_getTouchPointId(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int idx = 0;
    if (!rl_expectInt(vm, args[0], "getTouchPointId", &idx)) return false;
    *out = zera_valInt(vm, GetTouchPointId(idx));
    return true;
}

static bool rl_setGesturesEnabled(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int flags = 0;
    if (!rl_expectInt(vm, args[0], "setGesturesEnabled", &flags)) return false;
    SetGesturesEnabled((unsigned int)flags);
    *out = zera_valNull();
    return true;
}

static bool rl_isGestureDetected(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int g = 0;
    if (!rl_expectInt(vm, args[0], "isGestureDetected", &g)) return false;
    *out = zera_valBool(IsGestureDetected((unsigned int)g));
    return true;
}

RL_DEFINE_INT0(rl_getGestureDetected, GetGestureDetected)
RL_DEFINE_FLT0(rl_getGestureHoldDuration, GetGestureHoldDuration)
RL_DEFINE_FLT0(rl_getGestureDragAngle, GetGestureDragAngle)
RL_DEFINE_FLT0(rl_getGesturePinchAngle, GetGesturePinchAngle)

static bool rl_getGestureDragVector(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    *out = rl_makeVec2(vm, GetGestureDragVector());
    return true;
}

static bool rl_getGesturePinchVector(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    *out = rl_makeVec2(vm, GetGesturePinchVector());
    return true;
}

static bool rl_mouseBtnHelper(zeraVM* vm, int argc, zeraValue* args, zeraValue* out,
                              const char* fn, bool (*rayFn)(int)) {
    if (!rl_checkArity(vm, argc, 0, 1, fn)) return false;
    int btn = MOUSE_BUTTON_LEFT;
    if (argc == 1 && !zera_isNull(args[0]) && !rl_expectInt(vm, args[0], fn, &btn)) return false;
    *out = zera_valBool(rayFn(btn));
    return true;
}

static bool rl_mousePressed(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    return rl_mouseBtnHelper(vm, argc, args, out, "mousePressed", IsMouseButtonPressed);
}
static bool rl_mouseDown(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    return rl_mouseBtnHelper(vm, argc, args, out, "mouseDown", IsMouseButtonDown);
}
static bool rl_mouseReleased(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    return rl_mouseBtnHelper(vm, argc, args, out, "mouseReleased", IsMouseButtonReleased);
}
static bool rl_mouseUp(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    return rl_mouseBtnHelper(vm, argc, args, out, "mouseUp", IsMouseButtonUp);
}

static bool rl_touchPosOpt(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (!rl_checkArity(vm, argc, 0, 1, "touchPos")) return false;
    int idx = 0;
    if (argc == 1 && !zera_isNull(args[0]) && !rl_expectInt(vm, args[0], "touchPos", &idx)) return false;
    *out = rl_makeVec2(vm, GetTouchPosition(idx));
    return true;
}

static const zeraModuleEntry rl_inputEntries[] = {
    ZERA_MODULE_FN("keyPressed",              rl_isKeyPressed,            1),
    ZERA_MODULE_FN("keyPressedRepeat",        rl_isKeyPressedRepeat,      1),
    ZERA_MODULE_FN("keyDown",                 rl_isKeyDown,               1),
    ZERA_MODULE_FN("keyReleased",             rl_isKeyReleased,           1),
    ZERA_MODULE_FN("keyUp",                   rl_isKeyUp,                 1),
    ZERA_MODULE_FN("lastKey",                 rl_getKeyPressed,           0),
    ZERA_MODULE_FN("lastChar",                rl_getCharPressed,          0),
    ZERA_MODULE_FN("setExitKey",              rl_setExitKey,              1),
    ZERA_MODULE_FN("gamepadReady",            rl_isGamepadAvailable,      1),
    ZERA_MODULE_FN("gamepadName",             rl_getGamepadName,          1),
    ZERA_MODULE_FN("gamepadPressed",          rl_isGamepadButtonPressed,  2),
    ZERA_MODULE_FN("gamepadDown",             rl_isGamepadButtonDown,     2),
    ZERA_MODULE_FN("gamepadReleased",         rl_isGamepadButtonReleased, 2),
    ZERA_MODULE_FN("gamepadUp",               rl_isGamepadButtonUp,       2),
    ZERA_MODULE_FN("gamepadBtnPressed",       rl_getGamepadButtonPressed, 0),
    ZERA_MODULE_FN("gamepadAxisCount",        rl_getGamepadAxisCount,     1),
    ZERA_MODULE_FN("gamepadAxis",             rl_getGamepadAxisMovement,  2),
    ZERA_MODULE_FN("setGamepadMappings",      rl_setGamepadMappings,      1),
    ZERA_MODULE_FN("gamepadVibrate",          rl_setGamepadVibration,     4),
    ZERA_MODULE_FN("mousePressed",            rl_mousePressed,           -1),
    ZERA_MODULE_FN("mouseDown",               rl_mouseDown,              -1),
    ZERA_MODULE_FN("mouseReleased",           rl_mouseReleased,          -1),
    ZERA_MODULE_FN("mouseUp",                 rl_mouseUp,                -1),
    ZERA_MODULE_FN("mouseX",                  rl_getMouseX,               0),
    ZERA_MODULE_FN("mouseY",                  rl_getMouseY,               0),
    ZERA_MODULE_FN("mousePos",                rl_getMousePosition,        0),
    ZERA_MODULE_FN("mouseDelta",              rl_getMouseDelta,           0),
    ZERA_MODULE_FN("setMousePos",             rl_setMousePosition,        2),
    ZERA_MODULE_FN("setMouseOffset",          rl_setMouseOffset,          2),
    ZERA_MODULE_FN("setMouseScale",           rl_setMouseScale,           2),
    ZERA_MODULE_FN("mouseWheel",              rl_getMouseWheelMove,       0),
    ZERA_MODULE_FN("mouseWheelV",             rl_getMouseWheelMoveV,      0),
    ZERA_MODULE_FN("setCursor",               rl_setMouseCursor,          1),
    ZERA_MODULE_FN("touchX",                  rl_getTouchX,               0),
    ZERA_MODULE_FN("touchY",                  rl_getTouchY,               0),
    ZERA_MODULE_FN("touchPos",                rl_touchPosOpt,            -1),
    ZERA_MODULE_FN("touchId",                 rl_getTouchPointId,         1),
    ZERA_MODULE_FN("touchCount",              rl_getTouchPointCount,      0),
    ZERA_MODULE_FN("setGesturesEnabled",      rl_setGesturesEnabled,      1),
    ZERA_MODULE_FN("gestureDetected",         rl_isGestureDetected,       1),
    ZERA_MODULE_FN("gesture",                 rl_getGestureDetected,      0),
    ZERA_MODULE_FN("gestureHold",             rl_getGestureHoldDuration,  0),
    ZERA_MODULE_FN("gestureDrag",             rl_getGestureDragVector,    0),
    ZERA_MODULE_FN("gestureDragAngle",        rl_getGestureDragAngle,     0),
    ZERA_MODULE_FN("gesturePinch",            rl_getGesturePinchVector,   0),
    ZERA_MODULE_FN("gesturePinchAngle",       rl_getGesturePinchAngle,    0),
};

bool rl_registerInput(zeraVM* vm, zeraObjModule* mod) {
    return zera_moduleExportEntries(
        vm, mod, rl_inputEntries, (int)(sizeof(rl_inputEntries) / sizeof(rl_inputEntries[0])));
}
