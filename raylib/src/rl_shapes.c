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

/* ---- Basic 2D Shapes (Unified Polymorphic Fast Paths) ---- */

static bool rl_pixel(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (!rl_checkArity(vm, argc, 1, 3, "pixel")) return false;
    Vector2 p; Color c = WHITE;
    if (zera_isNumber(args[0])) {
        if (!rl_checkArity(vm, argc, 2, 3, "pixel")) return false;
        int x = 0, y = 0;
        if (!rl_expectInt(vm, args[0], "pixel", &x) ||
            !rl_expectInt(vm, args[1], "pixel", &y)) return false;
        if (argc >= 3 && !zera_isNull(args[2]) && !rl_expectColor(vm, args[2], "pixel", &c)) return false;
        DrawPixel(x, y, c);
    } else {
        if (!rl_expectVec2(vm, args[0], "pixel", &p)) return false;
        if (argc >= 2 && !zera_isNull(args[1]) && !rl_expectColor(vm, args[1], "pixel", &c)) return false;
        DrawPixelV(p, c);
    }
    *out = zera_valNull();
    return true;
}

static bool rl_line(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (!rl_checkArity(vm, argc, 2, 6, "line")) return false;
    Vector2 a, b; float thick = 1.0f; Color c = WHITE;
    if (zera_isNumber(args[0])) {
        if (!rl_checkArity(vm, argc, 4, 6, "line")) return false;
        if (!rl_expectFloat(vm, args[0], "line", &a.x) ||
            !rl_expectFloat(vm, args[1], "line", &a.y) ||
            !rl_expectFloat(vm, args[2], "line", &b.x) ||
            !rl_expectFloat(vm, args[3], "line", &b.y)) return false;
        if (argc >= 5 && !zera_isNull(args[4]) && !rl_expectColor(vm, args[4], "line", &c)) return false;
        bool hasThick = (argc >= 6 && !zera_isNull(args[5]));
        if (hasThick && !rl_expectFloat(vm, args[5], "line", &thick)) return false;
        if (!hasThick) {
            DrawLine((int)a.x, (int)a.y, (int)b.x, (int)b.y, c);
        } else {
            DrawLineEx(a, b, thick, c);
        }
    } else {
        if (!rl_expectVec2(vm, args[0], "line", &a) ||
            !rl_expectVec2(vm, args[1], "line", &b)) return false;
        if (argc >= 3 && !zera_isNull(args[2]) && !rl_expectColor(vm, args[2], "line", &c)) return false;
        bool hasThick = (argc >= 4 && !zera_isNull(args[3]));
        if (hasThick && !rl_expectFloat(vm, args[3], "line", &thick)) return false;
        if (!hasThick) DrawLineV(a, b, c);
        else DrawLineEx(a, b, thick, c);
    }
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

static bool rl_circleCommon(zeraVM* vm, int argc, zeraValue* args, zeraValue* out,
                            const char* fn, bool lines) {
    if (!rl_checkArity(vm, argc, 2, 4, fn)) return false;
    Vector2 center; float r = 0.0f; Color c = WHITE;
    if (zera_isNumber(args[0])) {
        if (!rl_checkArity(vm, argc, 3, 4, fn)) return false;
        int cx = 0, cy = 0;
        if (!rl_expectInt(vm, args[0], fn, &cx) ||
            !rl_expectInt(vm, args[1], fn, &cy) ||
            !rl_expectFloat(vm, args[2], fn, &r)) return false;
        if (argc >= 4 && !zera_isNull(args[3]) && !rl_expectColor(vm, args[3], fn, &c)) return false;
        if (lines) DrawCircleLines(cx, cy, r, c);
        else DrawCircle(cx, cy, r, c);
    } else {
        if (!rl_expectVec2(vm, args[0], fn, &center) ||
            !rl_expectFloat(vm, args[1], fn, &r)) return false;
        if (argc >= 3 && !zera_isNull(args[2]) && !rl_expectColor(vm, args[2], fn, &c)) return false;
        if (lines) DrawCircleLinesV(center, r, c);
        else DrawCircleV(center, r, c);
    }
    *out = zera_valNull();
    return true;
}

static bool rl_circle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    return rl_circleCommon(vm, argc, args, out, "circle", false);
}

static bool rl_circleLines(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    return rl_circleCommon(vm, argc, args, out, "circleLines", true);
}

static bool rl_circleGradient(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (!rl_checkArity(vm, argc, 4, 5, "circleGradient")) return false;
    int cx = 0, cy = 0; float r = 0.0f; Color c1, c2;
    if (zera_isNumber(args[0])) {
        if (!rl_checkArity(vm, argc, 5, 5, "circleGradient")) return false;
        if (!rl_expectInt(vm, args[0], "circleGradient", &cx) ||
            !rl_expectInt(vm, args[1], "circleGradient", &cy) ||
            !rl_expectFloat(vm, args[2], "circleGradient", &r) ||
            !rl_expectColor(vm, args[3], "circleGradient", &c1) ||
            !rl_expectColor(vm, args[4], "circleGradient", &c2)) return false;
    } else {
        Vector2 p;
        if (!rl_expectVec2(vm, args[0], "circleGradient", &p) ||
            !rl_expectFloat(vm, args[1], "circleGradient", &r) ||
            !rl_expectColor(vm, args[2], "circleGradient", &c1) ||
            !rl_expectColor(vm, args[3], "circleGradient", &c2)) return false;
        cx = (int)p.x; cy = (int)p.y;
    }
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

static bool rl_rect(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (!rl_checkArity(vm, argc, 1, 7, "rect")) return false;
    Rectangle rec; Color c = WHITE; float roundness = 0.0f; int segs = 8; int next = 1;
    if (zera_isNumber(args[0])) {
        if (!rl_checkArity(vm, argc, 4, 7, "rect")) return false;
        if (!rl_expectFloat(vm, args[0], "rect", &rec.x) ||
            !rl_expectFloat(vm, args[1], "rect", &rec.y) ||
            !rl_expectFloat(vm, args[2], "rect", &rec.width) ||
            !rl_expectFloat(vm, args[3], "rect", &rec.height)) return false;
        next = 4;
    } else {
        if (!rl_expectRect(vm, args[0], "rect", &rec)) return false;
    }
    if (argc > next && !zera_isNull(args[next]) && !rl_expectColor(vm, args[next], "rect", &c)) return false;
    if (argc > next + 1 && !zera_isNull(args[next + 1]) && !rl_expectFloat(vm, args[next + 1], "rect", &roundness)) return false;
    if (argc > next + 2 && !zera_isNull(args[next + 2]) && !rl_expectInt(vm, args[next + 2], "rect", &segs)) return false;
    if (roundness > 0.0f) DrawRectangleRounded(rec, roundness, segs, c);
    else DrawRectangleRec(rec, c);
    *out = zera_valNull();
    return true;
}

static bool rl_rectLines(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (!rl_checkArity(vm, argc, 1, 8, "rectLines")) return false;
    Rectangle rec; Color c = WHITE; float thick = 1.0f, roundness = 0.0f; int segs = 8; int next = 1;
    if (zera_isNumber(args[0])) {
        if (!rl_checkArity(vm, argc, 4, 8, "rectLines")) return false;
        if (!rl_expectFloat(vm, args[0], "rectLines", &rec.x) ||
            !rl_expectFloat(vm, args[1], "rectLines", &rec.y) ||
            !rl_expectFloat(vm, args[2], "rectLines", &rec.width) ||
            !rl_expectFloat(vm, args[3], "rectLines", &rec.height)) return false;
        next = 4;
    } else {
        if (!rl_expectRect(vm, args[0], "rectLines", &rec)) return false;
    }
    if (argc > next && !zera_isNull(args[next]) && !rl_expectColor(vm, args[next], "rectLines", &c)) return false;
    bool hasThick = (argc > next + 1 && !zera_isNull(args[next + 1]));
    if (hasThick && !rl_expectFloat(vm, args[next + 1], "rectLines", &thick)) return false;
    if (argc > next + 2 && !zera_isNull(args[next + 2]) && !rl_expectFloat(vm, args[next + 2], "rectLines", &roundness)) return false;
    if (argc > next + 3 && !zera_isNull(args[next + 3]) && !rl_expectInt(vm, args[next + 3], "rectLines", &segs)) return false;
    if (roundness > 0.0f) DrawRectangleRoundedLinesEx(rec, roundness, segs, thick, c);
    else if (!hasThick) DrawRectangleLines((int)rec.x, (int)rec.y, (int)rec.width, (int)rec.height, c);
    else DrawRectangleLinesEx(rec, thick, c);
    *out = zera_valNull();
    return true;
}

static bool rl_rectGradHelper(zeraVM* vm, int argc, zeraValue* args, zeraValue* out,
                              const char* fn, void (*gradFn)(int, int, int, int, Color, Color)) {
    if (!rl_checkArity(vm, argc, 3, 6, fn)) return false;
    int x = 0, y = 0, w = 0, h = 0; Color c1, c2;
    if (zera_isNumber(args[0])) {
        if (!rl_checkArity(vm, argc, 6, 6, fn)) return false;
        if (!rl_expectInt(vm, args[0], fn, &x) ||
            !rl_expectInt(vm, args[1], fn, &y) ||
            !rl_expectInt(vm, args[2], fn, &w) ||
            !rl_expectInt(vm, args[3], fn, &h) ||
            !rl_expectColor(vm, args[4], fn, &c1) ||
            !rl_expectColor(vm, args[5], fn, &c2)) return false;
    } else {
        Rectangle r;
        if (!rl_checkArity(vm, argc, 3, 3, fn)) return false;
        if (!rl_expectRect(vm, args[0], fn, &r) ||
            !rl_expectColor(vm, args[1], fn, &c1) ||
            !rl_expectColor(vm, args[2], fn, &c2)) return false;
        x = (int)r.x; y = (int)r.y; w = (int)r.width; h = (int)r.height;
    }
    gradFn(x, y, w, h, c1, c2);
    *out = zera_valNull();
    return true;
}

static bool rl_rectGradientV(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    return rl_rectGradHelper(vm, argc, args, out, "rectGradientV", DrawRectangleGradientV);
}
static bool rl_rectGradientH(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    return rl_rectGradHelper(vm, argc, args, out, "rectGradientH", DrawRectangleGradientH);
}

static bool rl_drawRectanglePro(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Rectangle rec; Vector2 org; float rot = 0.0f; Color c;
    if (!rl_expectRect(vm, args[0], "rectPro", &rec) ||
        !rl_expectVec2(vm, args[1], "rectPro", &org) ||
        !rl_expectFloat(vm, args[2], "rectPro", &rot) ||
        !rl_expectColor(vm, args[3], "rectPro", &c)) return false;
    DrawRectanglePro(rec, org, rot, c);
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
    ZERA_MODULE_FN("setShapesTexture",         rl_setShapesTexture,          2),
    ZERA_MODULE_FN("shapesTextureRect",        rl_getShapesTextureRectangle, 0),
    ZERA_MODULE_FN("pixel",                    rl_pixel,                    -1),
    ZERA_MODULE_FN("line",                     rl_line,                     -1),
    ZERA_MODULE_FN("lineStrip",                rl_drawLineStrip,             2),
    ZERA_MODULE_FN("bezier",                   rl_drawLineBezier,            4),
    ZERA_MODULE_FN("circle",                   rl_circle,                   -1),
    ZERA_MODULE_FN("circleLines",              rl_circleLines,              -1),
    ZERA_MODULE_FN("circleGradient",           rl_circleGradient,           -1),
    ZERA_MODULE_FN("circleSector",             rl_drawCircleSector,          6),
    ZERA_MODULE_FN("circleSectorLines",        rl_drawCircleSectorLines,     6),
    ZERA_MODULE_FN("ellipse",                  rl_drawEllipse,               5),
    ZERA_MODULE_FN("ellipseLines",             rl_drawEllipseLines,          5),
    ZERA_MODULE_FN("ring",                     rl_drawRing,                  7),
    ZERA_MODULE_FN("ringLines",                rl_drawRingLines,             7),
    ZERA_MODULE_FN("rect",                     rl_rect,                     -1),
    ZERA_MODULE_FN("rectLines",                rl_rectLines,                -1),
    ZERA_MODULE_FN("rectPro",                  rl_drawRectanglePro,          4),
    ZERA_MODULE_FN("rectGradientV",            rl_rectGradientV,            -1),
    ZERA_MODULE_FN("rectGradientH",            rl_rectGradientH,            -1),
    ZERA_MODULE_FN("rectGradientEx",           rl_drawRectangleGradientEx,   5),
    ZERA_MODULE_FN("triangle",                 rl_drawTriangle,              4),
    ZERA_MODULE_FN("triangleLines",            rl_drawTriangleLines,         4),
    ZERA_MODULE_FN("triangleFan",              rl_drawTriangleFan,           2),
    ZERA_MODULE_FN("triangleStrip",            rl_drawTriangleStrip,         2),
    ZERA_MODULE_FN("poly",                     rl_drawPoly,                  5),
    ZERA_MODULE_FN("polyLines",                rl_drawPolyLines,             5),
    ZERA_MODULE_FN("polyLinesEx",              rl_drawPolyLinesEx,           6),
    ZERA_MODULE_FN("splineLinear",             rl_drawSplineLinear,          3),
    ZERA_MODULE_FN("splineBasis",              rl_drawSplineBasis,           3),
    ZERA_MODULE_FN("splineCatmull",            rl_drawSplineCatmullRom,      3),
    ZERA_MODULE_FN("splineBezierQuad",         rl_drawSplineBezierQuadratic, 3),
    ZERA_MODULE_FN("splineBezierCubic",        rl_drawSplineBezierCubic,     3),
    ZERA_MODULE_FN("splinePointLinear",        rl_getSplinePointLinear,      3),
    ZERA_MODULE_FN("splinePointBasis",         rl_getSplinePointBasis,       5),
    ZERA_MODULE_FN("splinePointCatmull",       rl_getSplinePointCatmullRom,  5),
    ZERA_MODULE_FN("splinePointBezierQuad",    rl_getSplinePointBezierQuad,  4),
    ZERA_MODULE_FN("splinePointBezierCubic",   rl_getSplinePointBezierCubic, 5),
    ZERA_MODULE_FN("hitRects",                 rl_checkCollisionRecs,        2),
    ZERA_MODULE_FN("hitCircles",               rl_checkCollisionCircles,     4),
    ZERA_MODULE_FN("hitCircleRect",            rl_checkCollisionCircleRec,   3),
    ZERA_MODULE_FN("hitCircleLine",            rl_checkCollisionCircleLine,  4),
    ZERA_MODULE_FN("hitPointRect",             rl_checkCollisionPointRec,    2),
    ZERA_MODULE_FN("hitPointCircle",           rl_checkCollisionPointCircle, 3),
    ZERA_MODULE_FN("hitPointTriangle",         rl_checkCollisionPointTriangle,4),
    ZERA_MODULE_FN("hitPointLine",             rl_checkCollisionPointLine,   4),
    ZERA_MODULE_FN("hitPointPoly",             rl_checkCollisionPointPoly,   2),
    ZERA_MODULE_FN("hitLines",                 rl_checkCollisionLines,       4),
    ZERA_MODULE_FN("overlapRect",              rl_getCollisionRec,           2),
};

bool rl_registerShapes(zeraVM* vm, zeraObjModule* mod) {
    return zera_moduleExportEntries(
        vm, mod, rl_shapesEntries, (int)(sizeof(rl_shapesEntries) / sizeof(rl_shapesEntries[0])));
}
