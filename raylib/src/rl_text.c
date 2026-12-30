#include "rl_common.h"

/* ---- Fonts ---- */

static bool rl_getFontDefault(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    if (!rl_requireWindowReady(vm, "defaultFont")) return false;
    *out = rl_boxFont(vm, GetFontDefault(), false);
    return !ZERA_IS_NULL(*out);
}

static bool rl_loadFont(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* path = NULL;
    if (!rl_expectStr(vm, args[0], "loadFont", &path) ||
        !rl_requireWindowReady(vm, "loadFont")) return false;
    *out = rl_boxFont(vm, LoadFont(path), true);
    return !ZERA_IS_NULL(*out);
}

static bool rl_loadFontEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* path = NULL; int fontSize = 32;
    if (!rl_expectStr(vm, args[0], "loadFontEx", &path) ||
        !rl_expectInt(vm, args[1], "loadFontEx", &fontSize) ||
        !rl_requireWindowReady(vm, "loadFontEx")) return false;
    *out = rl_boxFont(vm, LoadFontEx(path, fontSize, NULL, 0), true);
    return !ZERA_IS_NULL(*out);
}

static bool rl_loadFontFromImage(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "loadFontFromImage");
    Color key; int firstChar = 32;
    if (img == NULL ||
        !rl_expectColor(vm, args[1], "loadFontFromImage", &key) ||
        !rl_expectInt(vm, args[2], "loadFontFromImage", &firstChar)) return false;
    *out = rl_boxFont(vm, LoadFontFromImage(*img, key, firstChar), true);
    return !ZERA_IS_NULL(*out);
}

RL_DEFINE_VALID(rl_isFontValid, RL_TAG_FONT, rlFontBox, IsFontValid(p->font))

static bool rl_unloadFont(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectFontBox(vm, args[0], "unloadFont") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

static bool rl_fontBaseSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlFontBox* fb = rl_expectFontBox(vm, args[0], "fontBaseSize");
    if (fb == NULL) return false;
    *out = zera_valInt(vm, fb->font.baseSize);
    return true;
}

static bool rl_fontGlyphCount(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlFontBox* fb = rl_expectFontBox(vm, args[0], "fontGlyphCount");
    if (fb == NULL) return false;
    *out = zera_valInt(vm, fb->font.glyphCount);
    return true;
}

static bool rl_exportFontAsCode(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlFontBox* fb = rl_expectFontBox(vm, args[0], "exportFontAsCode");
    const char* path = NULL;
    if (fb == NULL || !rl_expectStr(vm, args[1], "exportFontAsCode", &path)) return false;
    *out = zera_valBool(ExportFontAsCode(fb->font, path));
    return true;
}

/* ---- Text Drawing & Measuring ---- */

static bool rl_drawFPS(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (!rl_checkArity(vm, argc, 0, 2, "drawFPS")) return false;
    int x = 10, y = 10;
    if (argc >= 1 && !rl_expectInt(vm, args[0], "drawFPS", &x)) return false;
    if (argc >= 2 && !rl_expectInt(vm, args[1], "drawFPS", &y)) return false;
    DrawFPS(x, y);
    *out = zera_valNull();
    return true;
}

static bool rl_drawText(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (!rl_checkArity(vm, argc, 2, 5, "text")) return false;
    const char* msg = NULL;
    if (!rl_expectStr(vm, args[0], "text", &msg)) return false;
    int x = 0, y = 0, size = 20;
    Color c = RAYWHITE;
    if (zera_isNumber(args[1])) {
        if (!rl_checkArity(vm, argc, 3, 5, "text")) return false;
        if (!rl_expectInt(vm, args[1], "text", &x) ||
            !rl_expectInt(vm, args[2], "text", &y)) return false;
        if (argc >= 4 && !zera_isNull(args[3]) && !rl_expectInt(vm, args[3], "text", &size)) return false;
        if (argc >= 5 && !zera_isNull(args[4]) && !rl_expectColor(vm, args[4], "text", &c)) return false;
    } else {
        Vector2 pos;
        if (!rl_expectVec2(vm, args[1], "text", &pos)) return false;
        x = (int)pos.x;
        y = (int)pos.y;
        if (argc >= 3 && !zera_isNull(args[2]) && !rl_expectInt(vm, args[2], "text", &size)) return false;
        if (argc >= 4 && !zera_isNull(args[3]) && !rl_expectColor(vm, args[3], "text", &c)) return false;
    }
    DrawText(msg, x, y, size, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTextEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlFontBox* fb = rl_expectFontBox(vm, args[0], "drawTextEx");
    const char* text = NULL; Vector2 pos; float size = 20.0f, spacing = 1.0f; Color c;
    if (fb == NULL ||
        !rl_expectStr(vm, args[1], "drawTextEx", &text) ||
        !rl_expectVec2(vm, args[2], "drawTextEx", &pos) ||
        !rl_expectFloat(vm, args[3], "drawTextEx", &size) ||
        !rl_expectFloat(vm, args[4], "drawTextEx", &spacing) ||
        !rl_expectColor(vm, args[5], "drawTextEx", &c)) return false;
    DrawTextEx(fb->font, text, pos, size, spacing, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTextPro(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlFontBox* fb = rl_expectFontBox(vm, args[0], "drawTextPro");
    const char* text = NULL; Vector2 pos, org; float rot = 0.0f, size = 20.0f, spacing = 1.0f; Color c;
    if (fb == NULL ||
        !rl_expectStr(vm, args[1], "drawTextPro", &text) ||
        !rl_expectVec2(vm, args[2], "drawTextPro", &pos) ||
        !rl_expectVec2(vm, args[3], "drawTextPro", &org) ||
        !rl_expectFloat(vm, args[4], "drawTextPro", &rot) ||
        !rl_expectFloat(vm, args[5], "drawTextPro", &size) ||
        !rl_expectFloat(vm, args[6], "drawTextPro", &spacing) ||
        !rl_expectColor(vm, args[7], "drawTextPro", &c)) return false;
    DrawTextPro(fb->font, text, pos, org, rot, size, spacing, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTextCodepoint(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlFontBox* fb = rl_expectFontBox(vm, args[0], "drawTextCodepoint");
    int cp = 0; Vector2 pos; float size = 20.0f; Color c;
    if (fb == NULL ||
        !rl_expectInt(vm, args[1], "drawTextCodepoint", &cp) ||
        !rl_expectVec2(vm, args[2], "drawTextCodepoint", &pos) ||
        !rl_expectFloat(vm, args[3], "drawTextCodepoint", &size) ||
        !rl_expectColor(vm, args[4], "drawTextCodepoint", &c)) return false;
    DrawTextCodepoint(fb->font, cp, pos, size, c);
    *out = zera_valNull();
    return true;
}

RL_DEFINE_INT1_VOID(rl_setTextLineSpacing, "setTextLineSpacing", SetTextLineSpacing)

static bool rl_measureText(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (!rl_checkArity(vm, argc, 1, 2, "measureText")) return false;
    const char* msg = NULL; int size = 20;
    if (!rl_expectStr(vm, args[0], "measureText", &msg)) return false;
    if (argc >= 2 && !zera_isNull(args[1]) && !rl_expectInt(vm, args[1], "measureText", &size)) return false;
    *out = zera_valInt(vm, MeasureText(msg, size));
    return true;
}

static bool rl_measureTextEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlFontBox* fb = rl_expectFontBox(vm, args[0], "measureTextEx");
    const char* text = NULL; float size = 20.0f, spacing = 1.0f;
    if (fb == NULL ||
        !rl_expectStr(vm, args[1], "measureTextEx", &text) ||
        !rl_expectFloat(vm, args[2], "measureTextEx", &size) ||
        !rl_expectFloat(vm, args[3], "measureTextEx", &spacing)) return false;
    *out = rl_makeVec2(vm, MeasureTextEx(fb->font, text, size, spacing));
    return true;
}

static bool rl_getGlyphIndex(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlFontBox* fb = rl_expectFontBox(vm, args[0], "getGlyphIndex");
    int cp = 0;
    if (fb == NULL || !rl_expectInt(vm, args[1], "getGlyphIndex", &cp)) return false;
    *out = zera_valInt(vm, GetGlyphIndex(fb->font, cp));
    return true;
}

static bool rl_getGlyphAtlasRec(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlFontBox* fb = rl_expectFontBox(vm, args[0], "getGlyphAtlasRec");
    int cp = 0;
    if (fb == NULL || !rl_expectInt(vm, args[1], "getGlyphAtlasRec", &cp)) return false;
    *out = rl_makeRect(vm, GetGlyphAtlasRec(fb->font, cp));
    return true;
}

static bool rl_getCodepointCount(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* text = NULL;
    if (!rl_expectStr(vm, args[0], "getCodepointCount", &text)) return false;
    *out = zera_valInt(vm, GetCodepointCount(text));
    return true;
}

static bool rl_loadCodepoints(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* text = NULL;
    if (!rl_expectStr(vm, args[0], "loadCodepoints", &text)) return false;
    int count = 0;
    int* cps = LoadCodepoints(text, &count);
    zeraValue arr = zera_valArray(vm);
    zera_push(vm, arr);
    for (int i = 0; i < count; i++) {
        zera_arrayAppend(vm, arr, zera_valInt(vm, cps[i]));
    }
    zera_pop(vm);
    if (cps != NULL) UnloadCodepoints(cps);
    *out = arr;
    return true;
}

typedef const char* (*rlTextCvtFn)(const char*);
static bool rl_textConvertHelper(zeraVM* vm, zeraValue* args, zeraValue* out,
                                 const char* fn, rlTextCvtFn cvt) {
    const char* s = NULL;
    if (!rl_expectStr(vm, args[0], fn, &s)) return false;
    const char* res = cvt(s);
    *out = zera_valCString(vm, res != NULL ? res : "");
    return true;
}

static bool rl_textToUpper(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_textConvertHelper(vm, args, out, "textToUpper", TextToUpper);
}
static bool rl_textToLower(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_textConvertHelper(vm, args, out, "textToLower", TextToLower);
}
static bool rl_textToPascal(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_textConvertHelper(vm, args, out, "textToPascal", TextToPascal);
}
static bool rl_textToSnake(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_textConvertHelper(vm, args, out, "textToSnake", TextToSnake);
}
static bool rl_textToCamel(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_textConvertHelper(vm, args, out, "textToCamel", TextToCamel);
}

static const zeraModuleEntry rl_textEntries[] = {
    ZERA_MODULE_FN("defaultFont",        rl_getFontDefault,     0),
    ZERA_MODULE_FN("loadFont",           rl_loadFont,           1),
    ZERA_MODULE_FN("loadFontEx",         rl_loadFontEx,         2),
    ZERA_MODULE_FN("loadFontFromImage",  rl_loadFontFromImage,  3),
    ZERA_MODULE_FN("isFontValid",        rl_isFontValid,        1),
    ZERA_MODULE_FN("unloadFont",         rl_unloadFont,         1),
    ZERA_MODULE_FN("fontBaseSize",       rl_fontBaseSize,       1),
    ZERA_MODULE_FN("fontGlyphCount",     rl_fontGlyphCount,     1),
    ZERA_MODULE_FN("exportFontAsCode",   rl_exportFontAsCode,   2),
    ZERA_MODULE_FN("drawFPS",            rl_drawFPS,           -1),
    ZERA_MODULE_FN("text",               rl_drawText,          -1),
    ZERA_MODULE_FN("drawTextEx",         rl_drawTextEx,         6),
    ZERA_MODULE_FN("drawTextPro",        rl_drawTextPro,        8),
    ZERA_MODULE_FN("drawTextCodepoint",  rl_drawTextCodepoint,  5),
    ZERA_MODULE_FN("setLineSpacing",     rl_setTextLineSpacing, 1),
    ZERA_MODULE_FN("measureText",        rl_measureText,       -1),
    ZERA_MODULE_FN("measureTextEx",      rl_measureTextEx,      4),
    ZERA_MODULE_FN("glyphIndex",         rl_getGlyphIndex,      2),
    ZERA_MODULE_FN("glyphAtlasRec",      rl_getGlyphAtlasRec,   2),
    ZERA_MODULE_FN("codepointCount",     rl_getCodepointCount,  1),
    ZERA_MODULE_FN("codepoints",         rl_loadCodepoints,     1),
    ZERA_MODULE_FN("toUpper",            rl_textToUpper,        1),
    ZERA_MODULE_FN("toLower",            rl_textToLower,        1),
    ZERA_MODULE_FN("toPascal",           rl_textToPascal,       1),
    ZERA_MODULE_FN("toSnake",            rl_textToSnake,        1),
    ZERA_MODULE_FN("toCamel",            rl_textToCamel,        1),
};

bool rl_registerText(zeraVM* vm, zeraObjModule* mod) {
    return zera_moduleExportEntries(
        vm, mod, rl_textEntries, (int)(sizeof(rl_textEntries) / sizeof(rl_textEntries[0])));
}
