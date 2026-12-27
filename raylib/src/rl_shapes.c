#include "rl_common.h"

static bool rl_setShapesTexture(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "setShapesTexture");
    Rectangle src;
    if (tex == NULL || !rl_expectRect(vm, args[1], "setShapesTexture", &src)) return false;
    SetShapesTexture(*tex, src);
    *out = zera_valNull();
    return true;
}

static bool rl_getShapesTextureRectangle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    *out = rl_makeRect(vm, GetShapesTextureRectangle());
    return true;
}

/* ---- Basic 2D Shapes ---- */

static bool rl_drawPixel(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int x = 0, y = 0; Color c;
    if (!rl_expectInt(vm, args[0], "drawPixel", &x) ||
        !rl_expectInt(vm, args[1], "drawPixel", &y) ||
        !rl_expectColor(vm, args[2], "drawPixel", &c)) return false;
    DrawPixel(x, y, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawPixelV(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 p; Color c;
    if (!rl_expectVec2(vm, args[0], "drawPixelV", &p) ||
        !rl_expectColor(vm, args[1], "drawPixelV", &c)) return false;
    DrawPixelV(p, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawLine(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0; Color c;
    if (!rl_expectInt(vm, args[0], "drawLine", &x1) ||
        !rl_expectInt(vm, args[1], "drawLine", &y1) ||
        !rl_expectInt(vm, args[2], "drawLine", &x2) ||
        !rl_expectInt(vm, args[3], "drawLine", &y2) ||
        !rl_expectColor(vm, args[4], "drawLine", &c)) return false;
    DrawLine(x1, y1, x2, y2, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawLineV(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 a, b; Color c;
    if (!rl_expectVec2(vm, args[0], "drawLineV", &a) ||
        !rl_expectVec2(vm, args[1], "drawLineV", &b) ||
        !rl_expectColor(vm, args[2], "drawLineV", &c)) return false;
    DrawLineV(a, b, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawLineEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 a, b; float thick = 1.0f; Color c;
    if (!rl_expectVec2(vm, args[0], "drawLineEx", &a) ||
        !rl_expectVec2(vm, args[1], "drawLineEx", &b) ||
        !rl_expectFloat(vm, args[2], "drawLineEx", &thick) ||
        !rl_expectColor(vm, args[3], "drawLineEx", &c)) return false;
    DrawLineEx(a, b, thick, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawLineStrip(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int count = 0; Color c;
    Vector2* pts = rl_expectVec2Array(vm, args[0], "drawLineStrip", 2, &count);
    if (pts == NULL) return false;
    if (!rl_expectColor(vm, args[1], "drawLineStrip", &c)) {
        free(pts);
        return false;
    }
    DrawLineStrip(pts, count, c);
    free(pts);
    *out = zera_valNull();
    return true;
}

static bool rl_drawLineBezier(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 a, b; float thick = 1.0f; Color c;
    if (!rl_expectVec2(vm, args[0], "drawLineBezier", &a) ||
        !rl_expectVec2(vm, args[1], "drawLineBezier", &b) ||
        !rl_expectFloat(vm, args[2], "drawLineBezier", &thick) ||
        !rl_expectColor(vm, args[3], "drawLineBezier", &c)) return false;
    DrawLineBezier(a, b, thick, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawCircle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int cx = 0, cy = 0; float r = 0.0f; Color c;
    if (!rl_expectInt(vm, args[0], "drawCircle", &cx) ||
        !rl_expectInt(vm, args[1], "drawCircle", &cy) ||
        !rl_expectFloat(vm, args[2], "drawCircle", &r) ||
        !rl_expectColor(vm, args[3], "drawCircle", &c)) return false;
    DrawCircle(cx, cy, r, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawCircleV(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 center; float r = 0.0f; Color c;
    if (!rl_expectVec2(vm, args[0], "drawCircleV", &center) ||
        !rl_expectFloat(vm, args[1], "drawCircleV", &r) ||
        !rl_expectColor(vm, args[2], "drawCircleV", &c)) return false;
    DrawCircleV(center, r, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawCircleLines(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int cx = 0, cy = 0; float r = 0.0f; Color c;
    if (!rl_expectInt(vm, args[0], "drawCircleLines", &cx) ||
        !rl_expectInt(vm, args[1], "drawCircleLines", &cy) ||
        !rl_expectFloat(vm, args[2], "drawCircleLines", &r) ||
        !rl_expectColor(vm, args[3], "drawCircleLines", &c)) return false;
    DrawCircleLines(cx, cy, r, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawCircleLinesV(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 center; float r = 0.0f; Color c;
    if (!rl_expectVec2(vm, args[0], "drawCircleLinesV", &center) ||
        !rl_expectFloat(vm, args[1], "drawCircleLinesV", &r) ||
        !rl_expectColor(vm, args[2], "drawCircleLinesV", &c)) return false;
    DrawCircleLinesV(center, r, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawCircleGradient(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int cx = 0, cy = 0; float r = 0.0f; Color c1, c2;
    if (!rl_expectInt(vm, args[0], "drawCircleGradient", &cx) ||
        !rl_expectInt(vm, args[1], "drawCircleGradient", &cy) ||
        !rl_expectFloat(vm, args[2], "drawCircleGradient", &r) ||
        !rl_expectColor(vm, args[3], "drawCircleGradient", &c1) ||
        !rl_expectColor(vm, args[4], "drawCircleGradient", &c2)) return false;
    DrawCircleGradient(cx, cy, r, c1, c2);
    *out = zera_valNull();
    return true;
}

typedef void (*rlSectorFn)(Vector2, float, float, float, int, Color);
static bool rl_circleSectorHelper(zeraVM* vm, zeraValue* args, zeraValue* out,
                                  const char* fn, rlSectorFn drawFn) {
    Vector2 center; float r = 0, a1 = 0, a2 = 0; int segs = 0; Color c;
    if (!rl_expectVec2(vm, args[0], fn, &center) ||
        !rl_expectFloat(vm, args[1], fn, &r) ||
        !rl_expectFloat(vm, args[2], fn, &a1) ||
        !rl_expectFloat(vm, args[3], fn, &a2) ||
        !rl_expectInt(vm, args[4], fn, &segs) ||
        !rl_expectColor(vm, args[5], fn, &c)) return false;
    drawFn(center, r, a1, a2, segs, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawCircleSector(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    return rl_circleSectorHelper(vm, args, out, "drawCircleSector", DrawCircleSector);
}

static bool rl_drawCircleSectorLines(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    return rl_circleSectorHelper(vm, args, out, "drawCircleSectorLines", DrawCircleSectorLines);
}

static bool rl_drawEllipse(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int cx = 0, cy = 0; float rx = 0, ry = 0; Color c;
    if (!rl_expectInt(vm, args[0], "drawEllipse", &cx) ||
        !rl_expectInt(vm, args[1], "drawEllipse", &cy) ||
        !rl_expectFloat(vm, args[2], "drawEllipse", &rx) ||
        !rl_expectFloat(vm, args[3], "drawEllipse", &ry) ||
        !rl_expectColor(vm, args[4], "drawEllipse", &c)) return false;
    DrawEllipse(cx, cy, rx, ry, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawEllipseLines(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int cx = 0, cy = 0; float rx = 0, ry = 0; Color c;
    if (!rl_expectInt(vm, args[0], "drawEllipseLines", &cx) ||
        !rl_expectInt(vm, args[1], "drawEllipseLines", &cy) ||
        !rl_expectFloat(vm, args[2], "drawEllipseLines", &rx) ||
        !rl_expectFloat(vm, args[3], "drawEllipseLines", &ry) ||
        !rl_expectColor(vm, args[4], "drawEllipseLines", &c)) return false;
    DrawEllipseLines(cx, cy, rx, ry, c);
    *out = zera_valNull();
    return true;
}

typedef void (*rlRingFn)(Vector2, float, float, float, float, int, Color);
static bool rl_ringHelper(zeraVM* vm, zeraValue* args, zeraValue* out,
                          const char* fn, rlRingFn drawFn) {
    Vector2 center; float rIn = 0, rOut = 0, a1 = 0, a2 = 0; int segs = 0; Color c;
    if (!rl_expectVec2(vm, args[0], fn, &center) ||
        !rl_expectFloat(vm, args[1], fn, &rIn) ||
        !rl_expectFloat(vm, args[2], fn, &rOut) ||
        !rl_expectFloat(vm, args[3], fn, &a1) ||
        !rl_expectFloat(vm, args[4], fn, &a2) ||
        !rl_expectInt(vm, args[5], fn, &segs) ||
        !rl_expectColor(vm, args[6], fn, &c)) return false;
    drawFn(center, rIn, rOut, a1, a2, segs, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRing(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    return rl_ringHelper(vm, args, out, "drawRing", DrawRing);
}

static bool rl_drawRingLines(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    return rl_ringHelper(vm, args, out, "drawRingLines", DrawRingLines);
}

static bool rl_drawRectangle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int x = 0, y = 0, w = 0, h = 0; Color c;
    if (!rl_expectInt(vm, args[0], "drawRectangle", &x) ||
        !rl_expectInt(vm, args[1], "drawRectangle", &y) ||
        !rl_expectInt(vm, args[2], "drawRectangle", &w) ||
        !rl_expectInt(vm, args[3], "drawRectangle", &h) ||
        !rl_expectColor(vm, args[4], "drawRectangle", &c)) return false;
    DrawRectangle(x, y, w, h, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRectangleV(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 pos, sz; Color c;
    if (!rl_expectVec2(vm, args[0], "drawRectangleV", &pos) ||
        !rl_expectVec2(vm, args[1], "drawRectangleV", &sz) ||
        !rl_expectColor(vm, args[2], "drawRectangleV", &c)) return false;
    DrawRectangleV(pos, sz, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRectangleRec(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Rectangle rec; Color c;
    if (!rl_expectRect(vm, args[0], "drawRectangleRec", &rec) ||
        !rl_expectColor(vm, args[1], "drawRectangleRec", &c)) return false;
    DrawRectangleRec(rec, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRectanglePro(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Rectangle rec; Vector2 org; float rot = 0.0f; Color c;
    if (!rl_expectRect(vm, args[0], "drawRectanglePro", &rec) ||
        !rl_expectVec2(vm, args[1], "drawRectanglePro", &org) ||
        !rl_expectFloat(vm, args[2], "drawRectanglePro", &rot) ||
        !rl_expectColor(vm, args[3], "drawRectanglePro", &c)) return false;
    DrawRectanglePro(rec, org, rot, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRectangleGradientV(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int x = 0, y = 0, w = 0, h = 0; Color c1, c2;
    if (!rl_expectInt(vm, args[0], "drawRectangleGradientV", &x) ||
        !rl_expectInt(vm, args[1], "drawRectangleGradientV", &y) ||
        !rl_expectInt(vm, args[2], "drawRectangleGradientV", &w) ||
        !rl_expectInt(vm, args[3], "drawRectangleGradientV", &h) ||
        !rl_expectColor(vm, args[4], "drawRectangleGradientV", &c1) ||
        !rl_expectColor(vm, args[5], "drawRectangleGradientV", &c2)) return false;
    DrawRectangleGradientV(x, y, w, h, c1, c2);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRectangleGradientH(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int x = 0, y = 0, w = 0, h = 0; Color c1, c2;
    if (!rl_expectInt(vm, args[0], "drawRectangleGradientH", &x) ||
        !rl_expectInt(vm, args[1], "drawRectangleGradientH", &y) ||
        !rl_expectInt(vm, args[2], "drawRectangleGradientH", &w) ||
        !rl_expectInt(vm, args[3], "drawRectangleGradientH", &h) ||
        !rl_expectColor(vm, args[4], "drawRectangleGradientH", &c1) ||
        !rl_expectColor(vm, args[5], "drawRectangleGradientH", &c2)) return false;
    DrawRectangleGradientH(x, y, w, h, c1, c2);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRectangleGradientEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Rectangle rec; Color tl, bl, tr, br;
    if (!rl_expectRect(vm, args[0], "drawRectangleGradientEx", &rec) ||
        !rl_expectColor(vm, args[1], "drawRectangleGradientEx", &tl) ||
        !rl_expectColor(vm, args[2], "drawRectangleGradientEx", &bl) ||
        !rl_expectColor(vm, args[3], "drawRectangleGradientEx", &tr) ||
        !rl_expectColor(vm, args[4], "drawRectangleGradientEx", &br)) return false;
    DrawRectangleGradientEx(rec, tl, bl, tr, br);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRectangleLines(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int x = 0, y = 0, w = 0, h = 0; Color c;
    if (!rl_expectInt(vm, args[0], "drawRectangleLines", &x) ||
        !rl_expectInt(vm, args[1], "drawRectangleLines", &y) ||
        !rl_expectInt(vm, args[2], "drawRectangleLines", &w) ||
        !rl_expectInt(vm, args[3], "drawRectangleLines", &h) ||
        !rl_expectColor(vm, args[4], "drawRectangleLines", &c)) return false;
    DrawRectangleLines(x, y, w, h, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRectangleLinesEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Rectangle rec; float thick = 1.0f; Color c;
    if (!rl_expectRect(vm, args[0], "drawRectangleLinesEx", &rec) ||
        !rl_expectFloat(vm, args[1], "drawRectangleLinesEx", &thick) ||
        !rl_expectColor(vm, args[2], "drawRectangleLinesEx", &c)) return false;
    DrawRectangleLinesEx(rec, thick, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRectangleRounded(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Rectangle rec; float roundness = 0.0f; int segs = 0; Color c;
    if (!rl_expectRect(vm, args[0], "drawRectangleRounded", &rec) ||
        !rl_expectFloat(vm, args[1], "drawRectangleRounded", &roundness) ||
        !rl_expectInt(vm, args[2], "drawRectangleRounded", &segs) ||
        !rl_expectColor(vm, args[3], "drawRectangleRounded", &c)) return false;
    DrawRectangleRounded(rec, roundness, segs, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRectangleRoundedLines(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Rectangle rec; float roundness = 0.0f; int segs = 0; Color c;
    if (!rl_expectRect(vm, args[0], "drawRectangleRoundedLines", &rec) ||
        !rl_expectFloat(vm, args[1], "drawRectangleRoundedLines", &roundness) ||
        !rl_expectInt(vm, args[2], "drawRectangleRoundedLines", &segs) ||
        !rl_expectColor(vm, args[3], "drawRectangleRoundedLines", &c)) return false;
    DrawRectangleRoundedLines(rec, roundness, segs, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRectangleRoundedLinesEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Rectangle rec; float roundness = 0.0f, thick = 1.0f; int segs = 0; Color c;
    if (!rl_expectRect(vm, args[0], "drawRectangleRoundedLinesEx", &rec) ||
        !rl_expectFloat(vm, args[1], "drawRectangleRoundedLinesEx", &roundness) ||
        !rl_expectInt(vm, args[2], "drawRectangleRoundedLinesEx", &segs) ||
        !rl_expectFloat(vm, args[3], "drawRectangleRoundedLinesEx", &thick) ||
        !rl_expectColor(vm, args[4], "drawRectangleRoundedLinesEx", &c)) return false;
    DrawRectangleRoundedLinesEx(rec, roundness, segs, thick, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTriangle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 v1, v2, v3; Color c;
    if (!rl_expectVec2(vm, args[0], "drawTriangle", &v1) ||
        !rl_expectVec2(vm, args[1], "drawTriangle", &v2) ||
        !rl_expectVec2(vm, args[2], "drawTriangle", &v3) ||
        !rl_expectColor(vm, args[3], "drawTriangle", &c)) return false;
    DrawTriangle(v1, v2, v3, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTriangleLines(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 v1, v2, v3; Color c;
    if (!rl_expectVec2(vm, args[0], "drawTriangleLines", &v1) ||
        !rl_expectVec2(vm, args[1], "drawTriangleLines", &v2) ||
        !rl_expectVec2(vm, args[2], "drawTriangleLines", &v3) ||
        !rl_expectColor(vm, args[3], "drawTriangleLines", &c)) return false;
    DrawTriangleLines(v1, v2, v3, c);
    *out = zera_valNull();
    return true;
}

typedef void (*rlVec2ListFn)(const Vector2*, int, Color);
static bool rl_vec2ListDrawHelper(zeraVM* vm, zeraValue* args, zeraValue* out,
                                  const char* fn, int minPts, rlVec2ListFn drawFn) {
    int count = 0; Color c;
    Vector2* pts = rl_expectVec2Array(vm, args[0], fn, minPts, &count);
    if (pts == NULL) return false;
    if (!rl_expectColor(vm, args[1], fn, &c)) {
        free(pts);
        return false;
    }
    drawFn(pts, count, c);
    free(pts);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTriangleFan(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    return rl_vec2ListDrawHelper(vm, args, out, "drawTriangleFan", 3, DrawTriangleFan);
}

static bool rl_drawTriangleStrip(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    return rl_vec2ListDrawHelper(vm, args, out, "drawTriangleStrip", 3, DrawTriangleStrip);
}

static bool rl_drawPoly(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 cpos; int sides = 0; float r = 0, rot = 0; Color c;
    if (!rl_expectVec2(vm, args[0], "drawPoly", &cpos) ||
        !rl_expectInt(vm, args[1], "drawPoly", &sides) ||
        !rl_expectFloat(vm, args[2], "drawPoly", &r) ||
        !rl_expectFloat(vm, args[3], "drawPoly", &rot) ||
        !rl_expectColor(vm, args[4], "drawPoly", &c)) return false;
    DrawPoly(cpos, sides, r, rot, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawPolyLines(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 cpos; int sides = 0; float r = 0, rot = 0; Color c;
    if (!rl_expectVec2(vm, args[0], "drawPolyLines", &cpos) ||
        !rl_expectInt(vm, args[1], "drawPolyLines", &sides) ||
        !rl_expectFloat(vm, args[2], "drawPolyLines", &r) ||
        !rl_expectFloat(vm, args[3], "drawPolyLines", &rot) ||
        !rl_expectColor(vm, args[4], "drawPolyLines", &c)) return false;
    DrawPolyLines(cpos, sides, r, rot, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawPolyLinesEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 cpos; int sides = 0; float r = 0, rot = 0, thick = 1.0f; Color c;
    if (!rl_expectVec2(vm, args[0], "drawPolyLinesEx", &cpos) ||
        !rl_expectInt(vm, args[1], "drawPolyLinesEx", &sides) ||
        !rl_expectFloat(vm, args[2], "drawPolyLinesEx", &r) ||
        !rl_expectFloat(vm, args[3], "drawPolyLinesEx", &rot) ||
        !rl_expectFloat(vm, args[4], "drawPolyLinesEx", &thick) ||
        !rl_expectColor(vm, args[5], "drawPolyLinesEx", &c)) return false;
    DrawPolyLinesEx(cpos, sides, r, rot, thick, c);
    *out = zera_valNull();
    return true;
}

/* ---- Splines ---- */

typedef void (*rlSplineListFn)(const Vector2*, int, float, Color);
static bool rl_splineListHelper(zeraVM* vm, zeraValue* args, zeraValue* out,
                                const char* fn, int minPts, rlSplineListFn drawFn) {
    int count = 0; float thick = 1.0f; Color c;
    Vector2* pts = rl_expectVec2Array(vm, args[0], fn, minPts, &count);
    if (pts == NULL) return false;
    if (!rl_expectFloat(vm, args[1], fn, &thick) ||
        !rl_expectColor(vm, args[2], fn, &c)) {
        free(pts);
        return false;
    }
    drawFn(pts, count, thick, c);
    free(pts);
    *out = zera_valNull();
    return true;
}

static bool rl_drawSplineLinear(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_splineListHelper(vm, args, out, "drawSplineLinear", 2, DrawSplineLinear);
}
static bool rl_drawSplineBasis(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_splineListHelper(vm, args, out, "drawSplineBasis", 4, DrawSplineBasis);
}
static bool rl_drawSplineCatmullRom(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_splineListHelper(vm, args, out, "drawSplineCatmullRom", 4, DrawSplineCatmullRom);
}
static bool rl_drawSplineBezierQuadratic(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_splineListHelper(vm, args, out, "drawSplineBezierQuadratic", 3, DrawSplineBezierQuadratic);
}
static bool rl_drawSplineBezierCubic(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_splineListHelper(vm, args, out, "drawSplineBezierCubic", 4, DrawSplineBezierCubic);
}

static bool rl_getSplinePointLinear(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 a, b; float t = 0.0f;
    if (!rl_expectVec2(vm, args[0], "getSplinePointLinear", &a) ||
        !rl_expectVec2(vm, args[1], "getSplinePointLinear", &b) ||
        !rl_expectFloat(vm, args[2], "getSplinePointLinear", &t)) return false;
    *out = rl_makeVec2(vm, GetSplinePointLinear(a, b, t));
    return true;
}

static bool rl_getSplinePointBezierQuad(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 p1, c2, p3; float t = 0.0f;
    if (!rl_expectVec2(vm, args[0], "getSplinePointBezierQuad", &p1) ||
        !rl_expectVec2(vm, args[1], "getSplinePointBezierQuad", &c2) ||
        !rl_expectVec2(vm, args[2], "getSplinePointBezierQuad", &p3) ||
        !rl_expectFloat(vm, args[3], "getSplinePointBezierQuad", &t)) return false;
    *out = rl_makeVec2(vm, GetSplinePointBezierQuad(p1, c2, p3, t));
    return true;
}

typedef Vector2 (*rlSplineEval4Fn)(Vector2, Vector2, Vector2, Vector2, float);
static bool rl_splineEval4Helper(zeraVM* vm, zeraValue* args, zeraValue* out,
                                 const char* fn, rlSplineEval4Fn evalFn) {
    Vector2 p1, p2, p3, p4; float t = 0.0f;
    if (!rl_expectVec2(vm, args[0], fn, &p1) ||
        !rl_expectVec2(vm, args[1], fn, &p2) ||
        !rl_expectVec2(vm, args[2], fn, &p3) ||
        !rl_expectVec2(vm, args[3], fn, &p4) ||
        !rl_expectFloat(vm, args[4], fn, &t)) return false;
    *out = rl_makeVec2(vm, evalFn(p1, p2, p3, p4, t));
    return true;
}

static bool rl_getSplinePointBasis(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_splineEval4Helper(vm, args, out, "getSplinePointBasis", GetSplinePointBasis);
}
static bool rl_getSplinePointCatmullRom(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_splineEval4Helper(vm, args, out, "getSplinePointCatmullRom", GetSplinePointCatmullRom);
}
static bool rl_getSplinePointBezierCubic(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_splineEval4Helper(vm, args, out, "getSplinePointBezierCubic", GetSplinePointBezierCubic);
}

/* ---- 2D Collisions ---- */

static bool rl_checkCollisionRecs(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Rectangle r1, r2;
    if (!rl_expectRect(vm, args[0], "checkCollisionRecs", &r1) ||
        !rl_expectRect(vm, args[1], "checkCollisionRecs", &r2)) return false;
    *out = zera_valBool(CheckCollisionRecs(r1, r2));
    return true;
}

static bool rl_checkCollisionCircles(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 c1, c2; float r1 = 0, r2 = 0;
    if (!rl_expectVec2(vm, args[0], "checkCollisionCircles", &c1) ||
        !rl_expectFloat(vm, args[1], "checkCollisionCircles", &r1) ||
        !rl_expectVec2(vm, args[2], "checkCollisionCircles", &c2) ||
        !rl_expectFloat(vm, args[3], "checkCollisionCircles", &r2)) return false;
    *out = zera_valBool(CheckCollisionCircles(c1, r1, c2, r2));
    return true;
}

static bool rl_checkCollisionCircleRec(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 c; float r = 0; Rectangle rec;
    if (!rl_expectVec2(vm, args[0], "checkCollisionCircleRec", &c) ||
        !rl_expectFloat(vm, args[1], "checkCollisionCircleRec", &r) ||
        !rl_expectRect(vm, args[2], "checkCollisionCircleRec", &rec)) return false;
    *out = zera_valBool(CheckCollisionCircleRec(c, r, rec));
    return true;
}

static bool rl_checkCollisionCircleLine(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 c, p1, p2; float r = 0;
    if (!rl_expectVec2(vm, args[0], "checkCollisionCircleLine", &c) ||
        !rl_expectFloat(vm, args[1], "checkCollisionCircleLine", &r) ||
        !rl_expectVec2(vm, args[2], "checkCollisionCircleLine", &p1) ||
        !rl_expectVec2(vm, args[3], "checkCollisionCircleLine", &p2)) return false;
    *out = zera_valBool(CheckCollisionCircleLine(c, r, p1, p2));
    return true;
}

static bool rl_checkCollisionPointRec(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 pt; Rectangle rec;
    if (!rl_expectVec2(vm, args[0], "checkCollisionPointRec", &pt) ||
        !rl_expectRect(vm, args[1], "checkCollisionPointRec", &rec)) return false;
    *out = zera_valBool(CheckCollisionPointRec(pt, rec));
    return true;
}

static bool rl_checkCollisionPointCircle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 pt, c; float r = 0;
    if (!rl_expectVec2(vm, args[0], "checkCollisionPointCircle", &pt) ||
        !rl_expectVec2(vm, args[1], "checkCollisionPointCircle", &c) ||
        !rl_expectFloat(vm, args[2], "checkCollisionPointCircle", &r)) return false;
    *out = zera_valBool(CheckCollisionPointCircle(pt, c, r));
    return true;
}

static bool rl_checkCollisionPointTriangle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 pt, p1, p2, p3;
    if (!rl_expectVec2(vm, args[0], "checkCollisionPointTriangle", &pt) ||
        !rl_expectVec2(vm, args[1], "checkCollisionPointTriangle", &p1) ||
        !rl_expectVec2(vm, args[2], "checkCollisionPointTriangle", &p2) ||
        !rl_expectVec2(vm, args[3], "checkCollisionPointTriangle", &p3)) return false;
    *out = zera_valBool(CheckCollisionPointTriangle(pt, p1, p2, p3));
    return true;
}

static bool rl_checkCollisionPointLine(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 pt, p1, p2; int thresh = 0;
    if (!rl_expectVec2(vm, args[0], "checkCollisionPointLine", &pt) ||
        !rl_expectVec2(vm, args[1], "checkCollisionPointLine", &p1) ||
        !rl_expectVec2(vm, args[2], "checkCollisionPointLine", &p2) ||
        !rl_expectInt(vm, args[3], "checkCollisionPointLine", &thresh)) return false;
    *out = zera_valBool(CheckCollisionPointLine(pt, p1, p2, thresh));
    return true;
}

static bool rl_checkCollisionPointPoly(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 pt; int count = 0;
    if (!rl_expectVec2(vm, args[0], "checkCollisionPointPoly", &pt)) return false;
    Vector2* pts = rl_expectVec2Array(vm, args[1], "checkCollisionPointPoly", 3, &count);
    if (pts == NULL) return false;
    *out = zera_valBool(CheckCollisionPointPoly(pt, pts, count));
    free(pts);
    return true;
}

static bool rl_checkCollisionLines(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector2 s1, e1, s2, e2, hit = {0, 0};
    if (!rl_expectVec2(vm, args[0], "checkCollisionLines", &s1) ||
        !rl_expectVec2(vm, args[1], "checkCollisionLines", &e1) ||
        !rl_expectVec2(vm, args[2], "checkCollisionLines", &s2) ||
        !rl_expectVec2(vm, args[3], "checkCollisionLines", &e2)) return false;
    if (CheckCollisionLines(s1, e1, s2, e2, &hit)) {
        *out = rl_makeVec2(vm, hit);
    } else {
        *out = zera_valNull();
    }
    return true;
}

static bool rl_getCollisionRec(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Rectangle r1, r2;
    if (!rl_expectRect(vm, args[0], "getCollisionRec", &r1) ||
        !rl_expectRect(vm, args[1], "getCollisionRec", &r2)) return false;
    *out = rl_makeRect(vm, GetCollisionRec(r1, r2));
    return true;
}

static const zeraModuleEntry rl_shapesEntries[] = {
    ZERA_MODULE_FN("setShapesTexture",            rl_setShapesTexture,            2),
    ZERA_MODULE_FN("getShapesTextureRectangle",   rl_getShapesTextureRectangle,   0),
    ZERA_MODULE_FN("drawPixel",                   rl_drawPixel,                   3),
    ZERA_MODULE_FN("drawPixelV",                  rl_drawPixelV,                  2),
    ZERA_MODULE_FN("drawLine",                    rl_drawLine,                    5),
    ZERA_MODULE_FN("drawLineV",                   rl_drawLineV,                   3),
    ZERA_MODULE_FN("drawLineEx",                  rl_drawLineEx,                  4),
    ZERA_MODULE_FN("drawLineStrip",               rl_drawLineStrip,               2),
    ZERA_MODULE_FN("drawLineBezier",              rl_drawLineBezier,              4),
    ZERA_MODULE_FN("drawCircle",                  rl_drawCircle,                  4),
    ZERA_MODULE_FN("drawCircleV",                 rl_drawCircleV,                 3),
    ZERA_MODULE_FN("drawCircleLines",             rl_drawCircleLines,             4),
    ZERA_MODULE_FN("drawCircleLinesV",            rl_drawCircleLinesV,            3),
    ZERA_MODULE_FN("drawCircleGradient",          rl_drawCircleGradient,          5),
    ZERA_MODULE_FN("drawCircleSector",            rl_drawCircleSector,            6),
    ZERA_MODULE_FN("drawCircleSectorLines",       rl_drawCircleSectorLines,       6),
    ZERA_MODULE_FN("drawEllipse",                 rl_drawEllipse,                 5),
    ZERA_MODULE_FN("drawEllipseLines",            rl_drawEllipseLines,            5),
    ZERA_MODULE_FN("drawRing",                    rl_drawRing,                    7),
    ZERA_MODULE_FN("drawRingLines",               rl_drawRingLines,               7),
    ZERA_MODULE_FN("drawRectangle",               rl_drawRectangle,               5),
    ZERA_MODULE_FN("drawRectangleV",              rl_drawRectangleV,              3),
    ZERA_MODULE_FN("drawRectangleRec",            rl_drawRectangleRec,            2),
    ZERA_MODULE_FN("drawRectanglePro",            rl_drawRectanglePro,            4),
    ZERA_MODULE_FN("drawRectangleGradientV",      rl_drawRectangleGradientV,      6),
    ZERA_MODULE_FN("drawRectangleGradientH",      rl_drawRectangleGradientH,      6),
    ZERA_MODULE_FN("drawRectangleGradientEx",     rl_drawRectangleGradientEx,     5),
    ZERA_MODULE_FN("drawRectangleLines",          rl_drawRectangleLines,          5),
    ZERA_MODULE_FN("drawRectangleLinesEx",        rl_drawRectangleLinesEx,        3),
    ZERA_MODULE_FN("drawRectangleRounded",        rl_drawRectangleRounded,        4),
    ZERA_MODULE_FN("drawRectangleRoundedLines",   rl_drawRectangleRoundedLines,   4),
    ZERA_MODULE_FN("drawRectangleRoundedLinesEx", rl_drawRectangleRoundedLinesEx, 5),
    ZERA_MODULE_FN("drawTriangle",                rl_drawTriangle,                4),
    ZERA_MODULE_FN("drawTriangleLines",           rl_drawTriangleLines,           4),
    ZERA_MODULE_FN("drawTriangleFan",             rl_drawTriangleFan,             2),
    ZERA_MODULE_FN("drawTriangleStrip",           rl_drawTriangleStrip,           2),
    ZERA_MODULE_FN("drawPoly",                    rl_drawPoly,                    5),
    ZERA_MODULE_FN("drawPolyLines",               rl_drawPolyLines,               5),
    ZERA_MODULE_FN("drawPolyLinesEx",             rl_drawPolyLinesEx,             6),
    ZERA_MODULE_FN("drawSplineLinear",            rl_drawSplineLinear,            3),
    ZERA_MODULE_FN("drawSplineBasis",             rl_drawSplineBasis,             3),
    ZERA_MODULE_FN("drawSplineCatmullRom",        rl_drawSplineCatmullRom,        3),
    ZERA_MODULE_FN("drawSplineBezierQuadratic",   rl_drawSplineBezierQuadratic,   3),
    ZERA_MODULE_FN("drawSplineBezierCubic",       rl_drawSplineBezierCubic,       3),
    ZERA_MODULE_FN("getSplinePointLinear",        rl_getSplinePointLinear,        3),
    ZERA_MODULE_FN("getSplinePointBasis",         rl_getSplinePointBasis,         5),
    ZERA_MODULE_FN("getSplinePointCatmullRom",    rl_getSplinePointCatmullRom,    5),
    ZERA_MODULE_FN("getSplinePointBezierQuad",    rl_getSplinePointBezierQuad,    4),
    ZERA_MODULE_FN("getSplinePointBezierCubic",   rl_getSplinePointBezierCubic,   5),
    ZERA_MODULE_FN("checkCollisionRecs",          rl_checkCollisionRecs,          2),
    ZERA_MODULE_FN("checkCollisionCircles",       rl_checkCollisionCircles,       4),
    ZERA_MODULE_FN("checkCollisionCircleRec",     rl_checkCollisionCircleRec,     3),
    ZERA_MODULE_FN("checkCollisionCircleLine",    rl_checkCollisionCircleLine,    4),
    ZERA_MODULE_FN("checkCollisionPointRec",      rl_checkCollisionPointRec,      2),
    ZERA_MODULE_FN("checkCollisionPointCircle",   rl_checkCollisionPointCircle,   3),
    ZERA_MODULE_FN("checkCollisionPointTriangle", rl_checkCollisionPointTriangle, 4),
    ZERA_MODULE_FN("checkCollisionPointLine",     rl_checkCollisionPointLine,     4),
    ZERA_MODULE_FN("checkCollisionPointPoly",     rl_checkCollisionPointPoly,     2),
    ZERA_MODULE_FN("checkCollisionLines",         rl_checkCollisionLines,         4),
    ZERA_MODULE_FN("getCollisionRec",             rl_getCollisionRec,             2),
};

bool rl_registerShapes(zeraVM* vm, zeraObjModule* mod) {
    return zera_moduleExportEntries(
        vm, mod, rl_shapesEntries, (int)(sizeof(rl_shapesEntries) / sizeof(rl_shapesEntries[0])));
}
