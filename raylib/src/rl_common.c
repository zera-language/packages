#include "rl_common.h"

bool rl_requireWindowReady(zeraVM* vm, const char* fn) {
    if (!IsWindowReady()) {
        return zera_throwError(
            vm, ZERA_ERR_RUNTIME,
            "%s() requires an initialized window (call open() first).", fn);
    }
    return true;
}

bool rl_checkArity(zeraVM* vm, int argc, int minA, int maxA, const char* fn) {
    if (argc < minA || (maxA >= 0 && argc > maxA)) {
        if (minA == maxA) {
            return zera_throwError(vm, ZERA_ERR_VALUE, "%s() expects %d argument(s), got %d.", fn, minA, argc);
        }
        return zera_throwError(vm, ZERA_ERR_VALUE, "%s() expects %d..%d argument(s), got %d.", fn, minA, maxA, argc);
    }
    return true;
}

unsigned char rl_clampByte(double v) {
    if (v < 0.0) return 0;
    if (v > 255.0) return 255;
    return (unsigned char)(v + 0.5);
}

bool rl_expectNum(zeraVM* vm, zeraValue v, const char* fn, double* out) {
    if (!zera_isNumber(v)) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects a number.", fn);
    }
    *out = zera_asNumber(v);
    return true;
}

bool rl_expectFloat(zeraVM* vm, zeraValue v, const char* fn, float* out) {
    double d = 0.0;
    if (!rl_expectNum(vm, v, fn, &d)) return false;
    *out = (float)d;
    return true;
}

bool rl_expectInt(zeraVM* vm, zeraValue v, const char* fn, int* out) {
    double d = 0.0;
    if (!rl_expectNum(vm, v, fn, &d)) return false;
    *out = (int)d;
    return true;
}

bool rl_expectBool(zeraVM* vm, zeraValue v, const char* fn, bool* out) {
    if (!zera_isBool(v)) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects a boolean.", fn);
    }
    *out = zera_asBool(v);
    return true;
}

bool rl_expectStr(zeraVM* vm, zeraValue v, const char* fn, const char** out) {
    if (!zera_isString(v)) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects a string.", fn);
    }
    *out = zera_asCString(v);
    return true;
}

static bool rl_readNumArray(zeraVM* vm, zeraValue arr, const char* fn,
                            int minLen, int maxLen, double* buf, int* outLen) {
    int count = zera_arrayLength(arr);
    if (count < minLen) {
        return zera_throwError(vm, ZERA_ERR_VALUE, "%s() expects at least %d elements.", fn, minLen);
    }
    int n = count < maxLen ? count : maxLen;
    for (int i = 0; i < n; i++) {
        zeraValue item = zera_arrayGet(arr, i);
        if (!zera_isNumber(item)) {
            return zera_throwError(vm, ZERA_ERR_TYPE, "%s() numeric elements required.", fn);
        }
        buf[i] = zera_asNumber(item);
    }
    if (outLen != NULL) *outLen = n;
    return true;
}

static bool rl_mapGetFloatReq(zeraVM* vm, zeraValue map, const char* key, const char* fn, float* out) {
    zeraValue val = zera_valNull();
    if (!zera_mapGetStr(map, key, &val)) {
        return zera_throwError(vm, ZERA_ERR_VALUE, "%s() missing field '%s'.", fn, key);
    }
    return rl_expectFloat(vm, val, fn, out);
}

static bool rl_mapGetFloatOpt(zeraVM* vm, zeraValue map, const char* key, const char* fn,
                              float fallback, float* out) {
    zeraValue val = zera_valNull();
    if (!zera_mapGetStr(map, key, &val) || zera_isNull(val)) {
        *out = fallback;
        return true;
    }
    return rl_expectFloat(vm, val, fn, out);
}

bool rl_expectVec2(zeraVM* vm, zeraValue v, const char* fn, Vector2* out) {
    if (zera_isArray(v)) {
        double d[2];
        if (!rl_readNumArray(vm, v, fn, 2, 2, d, NULL)) return false;
        out->x = (float)d[0];
        out->y = (float)d[1];
        return true;
    }
    if (zera_isMap(v)) {
        return rl_mapGetFloatReq(vm, v, "x", fn, &out->x) &&
               rl_mapGetFloatReq(vm, v, "y", fn, &out->y);
    }
    return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects Vector2 as [x,y] or {x,y}.", fn);
}

bool rl_expectVec3(zeraVM* vm, zeraValue v, const char* fn, Vector3* out) {
    if (zera_isArray(v)) {
        double d[3];
        if (!rl_readNumArray(vm, v, fn, 3, 3, d, NULL)) return false;
        out->x = (float)d[0];
        out->y = (float)d[1];
        out->z = (float)d[2];
        return true;
    }
    if (zera_isMap(v)) {
        return rl_mapGetFloatReq(vm, v, "x", fn, &out->x) &&
               rl_mapGetFloatReq(vm, v, "y", fn, &out->y) &&
               rl_mapGetFloatReq(vm, v, "z", fn, &out->z);
    }
    return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects Vector3 as [x,y,z] or {x,y,z}.", fn);
}

bool rl_expectVec4(zeraVM* vm, zeraValue v, const char* fn, Vector4* out) {
    if (zera_isArray(v)) {
        double d[4];
        if (!rl_readNumArray(vm, v, fn, 4, 4, d, NULL)) return false;
        out->x = (float)d[0];
        out->y = (float)d[1];
        out->z = (float)d[2];
        out->w = (float)d[3];
        return true;
    }
    if (zera_isMap(v)) {
        return rl_mapGetFloatReq(vm, v, "x", fn, &out->x) &&
               rl_mapGetFloatReq(vm, v, "y", fn, &out->y) &&
               rl_mapGetFloatReq(vm, v, "z", fn, &out->z) &&
               rl_mapGetFloatReq(vm, v, "w", fn, &out->w);
    }
    return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects Vector4 as [x,y,z,w] or {x,y,z,w}.", fn);
}

bool rl_expectRect(zeraVM* vm, zeraValue v, const char* fn, Rectangle* out) {
    if (zera_isArray(v)) {
        double d[4];
        if (!rl_readNumArray(vm, v, fn, 4, 4, d, NULL)) return false;
        out->x = (float)d[0];
        out->y = (float)d[1];
        out->width = (float)d[2];
        out->height = (float)d[3];
        return true;
    }
    if (zera_isMap(v)) {
        zeraValue vw = zera_valNull(), vh = zera_valNull();
        if (!rl_mapGetFloatReq(vm, v, "x", fn, &out->x) ||
            !rl_mapGetFloatReq(vm, v, "y", fn, &out->y)) return false;
        if (!zera_mapGetStr(v, "width", &vw) && !zera_mapGetStr(v, "w", &vw)) {
            return zera_throwError(vm, ZERA_ERR_VALUE, "%s() rectangle requires 'width'.", fn);
        }
        if (!zera_mapGetStr(v, "height", &vh) && !zera_mapGetStr(v, "h", &vh)) {
            return zera_throwError(vm, ZERA_ERR_VALUE, "%s() rectangle requires 'height'.", fn);
        }
        return rl_expectFloat(vm, vw, fn, &out->width) &&
               rl_expectFloat(vm, vh, fn, &out->height);
    }
    return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects Rectangle as [x,y,w,h] or {x,y,width,height}.", fn);
}

bool rl_expectColor(zeraVM* vm, zeraValue v, const char* fn, Color* out) {
    if (zera_isArray(v)) {
        double d[4] = {0, 0, 0, 255.0};
        int n = 0;
        if (!rl_readNumArray(vm, v, fn, 3, 4, d, &n)) return false;
        out->r = rl_clampByte(d[0]);
        out->g = rl_clampByte(d[1]);
        out->b = rl_clampByte(d[2]);
        out->a = (n >= 4) ? rl_clampByte(d[3]) : 255;
        return true;
    }
    if (zera_isMap(v)) {
        float r = 0, g = 0, b = 0, a = 255.0f;
        if (!rl_mapGetFloatReq(vm, v, "r", fn, &r) ||
            !rl_mapGetFloatReq(vm, v, "g", fn, &g) ||
            !rl_mapGetFloatReq(vm, v, "b", fn, &b) ||
            !rl_mapGetFloatOpt(vm, v, "a", fn, 255.0f, &a)) return false;
        out->r = rl_clampByte(r);
        out->g = rl_clampByte(g);
        out->b = rl_clampByte(b);
        out->a = rl_clampByte(a);
        return true;
    }
    return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects Color as [r,g,b,(a)] or {r,g,b,(a)}.", fn);
}

bool rl_expectMatrix(zeraVM* vm, zeraValue v, const char* fn, Matrix* out) {
    if (zera_isArray(v)) {
        double d[16];
        if (!rl_readNumArray(vm, v, fn, 16, 16, d, NULL)) return false;
        float* f = (float*)out;
        /* Stored in column-major layout matching Matrix struct m0,m4,m8,m12, m1,m5... or m0..m15 */
        out->m0 = (float)d[0];   out->m1 = (float)d[1];   out->m2 = (float)d[2];   out->m3 = (float)d[3];
        out->m4 = (float)d[4];   out->m5 = (float)d[5];   out->m6 = (float)d[6];   out->m7 = (float)d[7];
        out->m8 = (float)d[8];   out->m9 = (float)d[9];   out->m10 = (float)d[10]; out->m11 = (float)d[11];
        out->m12 = (float)d[12]; out->m13 = (float)d[13]; out->m14 = (float)d[14]; out->m15 = (float)d[15];
        (void)f;
        return true;
    }
    return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects Matrix as 16-number array [m0..m15].", fn);
}

bool rl_expectRay(zeraVM* vm, zeraValue v, const char* fn, Ray* out) {
    if (zera_isArray(v)) {
        int n = zera_arrayLength(v);
        if (n == 2) {
            return rl_expectVec3(vm, zera_arrayGet(v, 0), fn, &out->position) &&
                   rl_expectVec3(vm, zera_arrayGet(v, 1), fn, &out->direction);
        }
        double d[6];
        if (!rl_readNumArray(vm, v, fn, 6, 6, d, NULL)) return false;
        out->position = (Vector3){(float)d[0], (float)d[1], (float)d[2]};
        out->direction = (Vector3){(float)d[3], (float)d[4], (float)d[5]};
        return true;
    }
    if (zera_isMap(v)) {
        zeraValue pos = zera_valNull(), dir = zera_valNull();
        if (!zera_mapGetStr(v, "position", &pos) || !zera_mapGetStr(v, "direction", &dir)) {
            return zera_throwError(vm, ZERA_ERR_VALUE, "%s() Ray requires 'position' and 'direction'.", fn);
        }
        return rl_expectVec3(vm, pos, fn, &out->position) &&
               rl_expectVec3(vm, dir, fn, &out->direction);
    }
    return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects Ray.", fn);
}

bool rl_expectBBox(zeraVM* vm, zeraValue v, const char* fn, BoundingBox* out) {
    if (zera_isArray(v)) {
        int n = zera_arrayLength(v);
        if (n == 2) {
            return rl_expectVec3(vm, zera_arrayGet(v, 0), fn, &out->min) &&
                   rl_expectVec3(vm, zera_arrayGet(v, 1), fn, &out->max);
        }
        double d[6];
        if (!rl_readNumArray(vm, v, fn, 6, 6, d, NULL)) return false;
        out->min = (Vector3){(float)d[0], (float)d[1], (float)d[2]};
        out->max = (Vector3){(float)d[3], (float)d[4], (float)d[5]};
        return true;
    }
    if (zera_isMap(v)) {
        zeraValue vmin = zera_valNull(), vmax = zera_valNull();
        if (!zera_mapGetStr(v, "min", &vmin) || !zera_mapGetStr(v, "max", &vmax)) {
            return zera_throwError(vm, ZERA_ERR_VALUE, "%s() BoundingBox requires 'min' and 'max'.", fn);
        }
        return rl_expectVec3(vm, vmin, fn, &out->min) &&
               rl_expectVec3(vm, vmax, fn, &out->max);
    }
    return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects BoundingBox.", fn);
}

bool rl_expectCam2D(zeraVM* vm, zeraValue v, const char* fn, Camera2D* out) {
    if (zera_isArray(v)) {
        double d[6];
        if (!rl_readNumArray(vm, v, fn, 6, 6, d, NULL)) return false;
        out->offset = (Vector2){(float)d[0], (float)d[1]};
        out->target = (Vector2){(float)d[2], (float)d[3]};
        out->rotation = (float)d[4];
        out->zoom = (float)d[5];
        return true;
    }
    if (zera_isMap(v)) {
        zeraValue off = zera_valNull(), tgt = zera_valNull();
        if (!zera_mapGetStr(v, "offset", &off) || !zera_mapGetStr(v, "target", &tgt)) {
            return zera_throwError(vm, ZERA_ERR_VALUE, "%s() Camera2D requires 'offset' and 'target'.", fn);
        }
        return rl_expectVec2(vm, off, fn, &out->offset) &&
               rl_expectVec2(vm, tgt, fn, &out->target) &&
               rl_mapGetFloatOpt(vm, v, "rotation", fn, 0.0f, &out->rotation) &&
               rl_mapGetFloatOpt(vm, v, "zoom", fn, 1.0f, &out->zoom);
    }
    return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects Camera2D.", fn);
}

bool rl_expectCam3D(zeraVM* vm, zeraValue v, const char* fn, Camera3D* out) {
    if (zera_isArray(v)) {
        double d[11];
        if (!rl_readNumArray(vm, v, fn, 11, 11, d, NULL)) return false;
        out->position = (Vector3){(float)d[0], (float)d[1], (float)d[2]};
        out->target = (Vector3){(float)d[3], (float)d[4], (float)d[5]};
        out->up = (Vector3){(float)d[6], (float)d[7], (float)d[8]};
        out->fovy = (float)d[9];
        out->projection = (int)d[10];
        return true;
    }
    if (zera_isMap(v)) {
        zeraValue pos = zera_valNull(), tgt = zera_valNull(), up = zera_valNull();
        if (!zera_mapGetStr(v, "position", &pos) || !zera_mapGetStr(v, "target", &tgt)) {
            return zera_throwError(vm, ZERA_ERR_VALUE, "%s() Camera3D requires 'position' and 'target'.", fn);
        }
        if (!rl_expectVec3(vm, pos, fn, &out->position) ||
            !rl_expectVec3(vm, tgt, fn, &out->target)) return false;
        if (zera_mapGetStr(v, "up", &up) && !zera_isNull(up)) {
            if (!rl_expectVec3(vm, up, fn, &out->up)) return false;
        } else {
            out->up = (Vector3){0.0f, 1.0f, 0.0f};
        }
        float proj = 0.0f;
        if (!rl_mapGetFloatOpt(vm, v, "fovy", fn, 45.0f, &out->fovy) ||
            !rl_mapGetFloatOpt(vm, v, "projection", fn, (float)CAMERA_PERSPECTIVE, &proj)) return false;
        out->projection = (int)proj;
        return true;
    }
    return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects Camera3D.", fn);
}

bool rl_expectNPatch(zeraVM* vm, zeraValue v, const char* fn, NPatchInfo* out) {
    if (zera_isArray(v)) {
        double d[9];
        if (!rl_readNumArray(vm, v, fn, 9, 9, d, NULL)) return false;
        out->source = (Rectangle){(float)d[0], (float)d[1], (float)d[2], (float)d[3]};
        out->left = (int)d[4];
        out->top = (int)d[5];
        out->right = (int)d[6];
        out->bottom = (int)d[7];
        out->layout = (int)d[8];
        return true;
    }
    if (zera_isMap(v)) {
        zeraValue src = zera_valNull();
        if (!zera_mapGetStr(v, "source", &src) || !rl_expectRect(vm, src, fn, &out->source)) {
            return false;
        }
        float l = 0, t = 0, r = 0, b = 0, lay = 0;
        if (!rl_mapGetFloatReq(vm, v, "left", fn, &l) ||
            !rl_mapGetFloatReq(vm, v, "top", fn, &t) ||
            !rl_mapGetFloatReq(vm, v, "right", fn, &r) ||
            !rl_mapGetFloatReq(vm, v, "bottom", fn, &b) ||
            !rl_mapGetFloatOpt(vm, v, "layout", fn, (float)NPATCH_NINE_PATCH, &lay)) return false;
        out->left = (int)l;
        out->top = (int)t;
        out->right = (int)r;
        out->bottom = (int)b;
        out->layout = (int)lay;
        return true;
    }
    return zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects NPatchInfo.", fn);
}

Vector2* rl_expectVec2Array(zeraVM* vm, zeraValue v, const char* fn, int minCount, int* outCount) {
    if (!zera_isArray(v)) {
        zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects an array of points.", fn);
        return NULL;
    }
    int n = zera_arrayLength(v);
    if (n < minCount) {
        zera_throwError(vm, ZERA_ERR_VALUE, "%s() expects at least %d points.", fn, minCount);
        return NULL;
    }
    Vector2* pts = (Vector2*)malloc(sizeof(Vector2) * (size_t)n);
    if (pts == NULL) {
        zera_throwError(vm, ZERA_ERR_RUNTIME, "Out of memory in %s().", fn);
        return NULL;
    }
    for (int i = 0; i < n; i++) {
        if (!rl_expectVec2(vm, zera_arrayGet(v, i), fn, &pts[i])) {
            free(pts);
            return NULL;
        }
    }
    *outCount = n;
    return pts;
}

Vector3* rl_expectVec3Array(zeraVM* vm, zeraValue v, const char* fn, int minCount, int* outCount) {
    if (!zera_isArray(v)) {
        zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects an array of 3D points.", fn);
        return NULL;
    }
    int n = zera_arrayLength(v);
    if (n < minCount) {
        zera_throwError(vm, ZERA_ERR_VALUE, "%s() expects at least %d 3D points.", fn, minCount);
        return NULL;
    }
    Vector3* pts = (Vector3*)malloc(sizeof(Vector3) * (size_t)n);
    if (pts == NULL) {
        zera_throwError(vm, ZERA_ERR_RUNTIME, "Out of memory in %s().", fn);
        return NULL;
    }
    for (int i = 0; i < n; i++) {
        if (!rl_expectVec3(vm, zera_arrayGet(v, i), fn, &pts[i])) {
            free(pts);
            return NULL;
        }
    }
    *outCount = n;
    return pts;
}

/* ---- GC-safe Zera value builders ---- */

void rl_setStrField(zeraVM* vm, zeraValue mapVal, const char* key, const char* str) {
    zeraValue v = zera_valCString(vm, str != NULL ? str : "");
    zera_push(vm, v);
    zera_mapSetStr(vm, mapVal, key, v);
    zera_pop(vm);
}

zeraValue rl_makeVec2(zeraVM* vm, Vector2 v) {
    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    zera_mapSetStr(vm, m, "x", zera_valFloat((double)v.x));
    zera_mapSetStr(vm, m, "y", zera_valFloat((double)v.y));
    zera_pop(vm);
    return m;
}

zeraValue rl_makeVec3(zeraVM* vm, Vector3 v) {
    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    zera_mapSetStr(vm, m, "x", zera_valFloat((double)v.x));
    zera_mapSetStr(vm, m, "y", zera_valFloat((double)v.y));
    zera_mapSetStr(vm, m, "z", zera_valFloat((double)v.z));
    zera_pop(vm);
    return m;
}

zeraValue rl_makeVec4(zeraVM* vm, Vector4 v) {
    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    zera_mapSetStr(vm, m, "x", zera_valFloat((double)v.x));
    zera_mapSetStr(vm, m, "y", zera_valFloat((double)v.y));
    zera_mapSetStr(vm, m, "z", zera_valFloat((double)v.z));
    zera_mapSetStr(vm, m, "w", zera_valFloat((double)v.w));
    zera_pop(vm);
    return m;
}

zeraValue rl_makeRect(zeraVM* vm, Rectangle r) {
    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    zera_mapSetStr(vm, m, "x", zera_valFloat((double)r.x));
    zera_mapSetStr(vm, m, "y", zera_valFloat((double)r.y));
    zera_mapSetStr(vm, m, "width", zera_valFloat((double)r.width));
    zera_mapSetStr(vm, m, "height", zera_valFloat((double)r.height));
    zera_pop(vm);
    return m;
}

zeraValue rl_makeColor(zeraVM* vm, Color c) {
    zeraValue arr = zera_valArray(vm);
    zera_push(vm, arr);
    zera_arrayAppend(vm, arr, zera_valInt(vm, (int64_t)c.r));
    zera_arrayAppend(vm, arr, zera_valInt(vm, (int64_t)c.g));
    zera_arrayAppend(vm, arr, zera_valInt(vm, (int64_t)c.b));
    zera_arrayAppend(vm, arr, zera_valInt(vm, (int64_t)c.a));
    zera_pop(vm);
    return arr;
}

zeraValue rl_makeMatrix(zeraVM* vm, Matrix mat) {
    zeraValue arr = zera_valArray(vm);
    zera_push(vm, arr);
    const float vals[16] = {
        mat.m0, mat.m1, mat.m2, mat.m3,
        mat.m4, mat.m5, mat.m6, mat.m7,
        mat.m8, mat.m9, mat.m10, mat.m11,
        mat.m12, mat.m13, mat.m14, mat.m15
    };
    for (int i = 0; i < 16; i++) {
        zera_arrayAppend(vm, arr, zera_valFloat((double)vals[i]));
    }
    zera_pop(vm);
    return arr;
}

zeraValue rl_makeRay(zeraVM* vm, Ray r) {
    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    zeraValue pos = rl_makeVec3(vm, r.position);
    zera_push(vm, pos);
    zera_mapSetStr(vm, m, "position", pos);
    zera_pop(vm);
    zeraValue dir = rl_makeVec3(vm, r.direction);
    zera_push(vm, dir);
    zera_mapSetStr(vm, m, "direction", dir);
    zera_pop(vm);
    zera_pop(vm);
    return m;
}

zeraValue rl_makeBBox(zeraVM* vm, BoundingBox b) {
    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    zeraValue vmin = rl_makeVec3(vm, b.min);
    zera_push(vm, vmin);
    zera_mapSetStr(vm, m, "min", vmin);
    zera_pop(vm);
    zeraValue vmax = rl_makeVec3(vm, b.max);
    zera_push(vm, vmax);
    zera_mapSetStr(vm, m, "max", vmax);
    zera_pop(vm);
    zera_pop(vm);
    return m;
}

zeraValue rl_makeRayCollision(zeraVM* vm, RayCollision rc) {
    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    zera_mapSetStr(vm, m, "hit", zera_valBool(rc.hit));
    zera_mapSetStr(vm, m, "distance", zera_valFloat((double)rc.distance));
    zeraValue pt = rl_makeVec3(vm, rc.point);
    zera_push(vm, pt);
    zera_mapSetStr(vm, m, "point", pt);
    zera_pop(vm);
    zeraValue nrm = rl_makeVec3(vm, rc.normal);
    zera_push(vm, nrm);
    zera_mapSetStr(vm, m, "normal", nrm);
    zera_pop(vm);
    zera_pop(vm);
    return m;
}

/* ---- Handle boxing/unboxing & context-safe GC finalizers ---- */

void* rl_allocHandleBox(zeraVM* vm, size_t size, const void* initData,
                        const char* tag, zeraFinalizerFn finalizer, zeraValue* outVal) {
    void* box = malloc(size);
    if (box == NULL) {
        zera_throwError(vm, ZERA_ERR_RUNTIME, "Out of memory allocating %s.", tag);
        return NULL;
    }
    if (initData != NULL) memcpy(box, initData, size);
    else memset(box, 0, size);
    *outVal = zera_valHandle(vm, box, tag, finalizer);
    return box;
}

void* rl_expectHandlePtr(zeraVM* vm, zeraValue v, const char* tag, const char* fn) {
    if (!zera_isHandle(v, tag)) {
        zera_throwError(vm, ZERA_ERR_TYPE, "%s() expects an open %s handle.", fn, tag);
        return NULL;
    }
    void* ptr = zera_asHandleData(v);
    if (ptr == NULL) {
        zera_throwError(vm, ZERA_ERR_VALUE, "%s() handle (%s) is already unloaded.", fn, tag);
        return NULL;
    }
    return ptr;
}

static void rl_finImage(zeraVM* vm, void* p) {
    (void)vm;
    Image* img = (Image*)p;
    if (img) {
        if (img->data != NULL) UnloadImage(*img);
        free(img);
    }
}

static void rl_finTexture(zeraVM* vm, void* p) {
    (void)vm;
    Texture2D* tex = (Texture2D*)p;
    if (tex) {
        if (IsWindowReady() && tex->id > 0) UnloadTexture(*tex);
        free(tex);
    }
}

static void rl_finRenderTex(zeraVM* vm, void* p) {
    (void)vm;
    RenderTexture2D* rt = (RenderTexture2D*)p;
    if (rt) {
        if (IsWindowReady() && rt->id > 0) UnloadRenderTexture(*rt);
        free(rt);
    }
}

static void rl_finShader(zeraVM* vm, void* p) {
    (void)vm;
    Shader* sh = (Shader*)p;
    if (sh) {
        if (IsWindowReady() && sh->id > 0) UnloadShader(*sh);
        free(sh);
    }
}

static void rl_finFont(zeraVM* vm, void* p) {
    (void)vm;
    rlFontBox* fb = (rlFontBox*)p;
    if (fb) {
        if (fb->owned && IsWindowReady() && fb->font.texture.id > 0) {
            UnloadFont(fb->font);
        }
        free(fb);
    }
}

static void rl_finMesh(zeraVM* vm, void* p) {
    (void)vm;
    Mesh* mesh = (Mesh*)p;
    if (mesh) {
        if (mesh->vaoId == 0 || IsWindowReady()) {
            UnloadMesh(*mesh);
        }
        free(mesh);
    }
}

static void rl_finModel(zeraVM* vm, void* p) {
    (void)vm;
    Model* model = (Model*)p;
    if (model) {
        if (IsWindowReady() && (model->meshCount > 0 || model->materialCount > 0)) {
            UnloadModel(*model);
        }
        free(model);
    }
}

static void rl_finMaterial(zeraVM* vm, void* p) {
    (void)vm;
    Material* mat = (Material*)p;
    if (mat) {
        if (IsWindowReady() && mat->maps != NULL) UnloadMaterial(*mat);
        free(mat);
    }
}

static void rl_finAnimList(zeraVM* vm, void* p) {
    (void)vm;
    rlAnimListBox* box = (rlAnimListBox*)p;
    if (box) {
        if (box->anims != NULL && box->count > 0) {
            UnloadModelAnimations(box->anims, box->count);
        }
        free(box);
    }
}

static void rl_finWave(zeraVM* vm, void* p) {
    (void)vm;
    Wave* wave = (Wave*)p;
    if (wave) {
        if (wave->data != NULL) UnloadWave(*wave);
        free(wave);
    }
}

static void rl_finSound(zeraVM* vm, void* p) {
    (void)vm;
    rlSoundBox* sb = (rlSoundBox*)p;
    if (sb) {
        if (IsAudioDeviceReady()) {
            if (sb->isAlias) UnloadSoundAlias(sb->sound);
            else UnloadSound(sb->sound);
        }
        free(sb);
    }
}

static void rl_finMusic(zeraVM* vm, void* p) {
    (void)vm;
    Music* m = (Music*)p;
    if (m) {
        if (IsAudioDeviceReady() && m->ctxData != NULL) UnloadMusicStream(*m);
        free(m);
    }
}

static void rl_finAudioStream(zeraVM* vm, void* p) {
    (void)vm;
    AudioStream* s = (AudioStream*)p;
    if (s) {
        if (IsAudioDeviceReady() && s->buffer != NULL) UnloadAudioStream(*s);
        free(s);
    }
}

static void rl_finAutoEvents(zeraVM* vm, void* p) {
    (void)vm;
    AutomationEventList* list = (AutomationEventList*)p;
    if (list) {
        if (list->events != NULL) UnloadAutomationEventList(*list);
        free(list);
    }
}

Image* rl_expectImage(zeraVM* vm, zeraValue v, const char* fn) {
    Image* p = (Image*)rl_expectHandlePtr(vm, v, RL_TAG_IMAGE, fn);
    if (p != NULL && p->data == NULL) {
        zera_throwError(vm, ZERA_ERR_VALUE, "%s() invalid or unloaded Image.", fn);
        return NULL;
    }
    return p;
}

Texture2D* rl_expectTexture(zeraVM* vm, zeraValue v, const char* fn) {
    Texture2D* p = (Texture2D*)rl_expectHandlePtr(vm, v, RL_TAG_TEXTURE, fn);
    if (p != NULL && !IsTextureValid(*p)) {
        zera_throwError(vm, ZERA_ERR_VALUE, "%s() invalid Texture.", fn);
        return NULL;
    }
    return p;
}

RenderTexture2D* rl_expectRenderTexture(zeraVM* vm, zeraValue v, const char* fn) {
    RenderTexture2D* p = (RenderTexture2D*)rl_expectHandlePtr(vm, v, RL_TAG_RENDERTEX, fn);
    if (p != NULL && !IsRenderTextureValid(*p)) {
        zera_throwError(vm, ZERA_ERR_VALUE, "%s() invalid RenderTexture.", fn);
        return NULL;
    }
    return p;
}

Shader* rl_expectShader(zeraVM* vm, zeraValue v, const char* fn) {
    return (Shader*)rl_expectHandlePtr(vm, v, RL_TAG_SHADER, fn);
}

rlFontBox* rl_expectFontBox(zeraVM* vm, zeraValue v, const char* fn) {
    return (rlFontBox*)rl_expectHandlePtr(vm, v, RL_TAG_FONT, fn);
}

Mesh* rl_expectMesh(zeraVM* vm, zeraValue v, const char* fn) {
    return (Mesh*)rl_expectHandlePtr(vm, v, RL_TAG_MESH, fn);
}

Model* rl_expectModel(zeraVM* vm, zeraValue v, const char* fn) {
    return (Model*)rl_expectHandlePtr(vm, v, RL_TAG_MODEL, fn);
}

Material* rl_expectMaterial(zeraVM* vm, zeraValue v, const char* fn) {
    return (Material*)rl_expectHandlePtr(vm, v, RL_TAG_MATERIAL, fn);
}

rlAnimListBox* rl_expectAnimList(zeraVM* vm, zeraValue v, const char* fn) {
    return (rlAnimListBox*)rl_expectHandlePtr(vm, v, RL_TAG_MODEL_ANIMS, fn);
}

Wave* rl_expectWave(zeraVM* vm, zeraValue v, const char* fn) {
    Wave* p = (Wave*)rl_expectHandlePtr(vm, v, RL_TAG_WAVE, fn);
    if (p != NULL && p->data == NULL) {
        zera_throwError(vm, ZERA_ERR_VALUE, "%s() invalid Wave.", fn);
        return NULL;
    }
    return p;
}

rlSoundBox* rl_expectSoundBox(zeraVM* vm, zeraValue v, const char* fn) {
    return (rlSoundBox*)rl_expectHandlePtr(vm, v, RL_TAG_SOUND, fn);
}

Music* rl_expectMusic(zeraVM* vm, zeraValue v, const char* fn) {
    return (Music*)rl_expectHandlePtr(vm, v, RL_TAG_MUSIC, fn);
}

AudioStream* rl_expectAudioStream(zeraVM* vm, zeraValue v, const char* fn) {
    return (AudioStream*)rl_expectHandlePtr(vm, v, RL_TAG_AUDIO_STREAM, fn);
}

AutomationEventList* rl_expectAutoEvents(zeraVM* vm, zeraValue v, const char* fn) {
    return (AutomationEventList*)rl_expectHandlePtr(vm, v, RL_TAG_AUTO_EVENTS, fn);
}

zeraValue rl_boxImage(zeraVM* vm, Image img) {
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(Image), &img, RL_TAG_IMAGE, rl_finImage, &out);
    return out;
}

zeraValue rl_boxTexture(zeraVM* vm, Texture2D tex) {
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(Texture2D), &tex, RL_TAG_TEXTURE, rl_finTexture, &out);
    return out;
}

zeraValue rl_boxRenderTexture(zeraVM* vm, RenderTexture2D rt) {
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(RenderTexture2D), &rt, RL_TAG_RENDERTEX, rl_finRenderTex, &out);
    return out;
}

zeraValue rl_boxShader(zeraVM* vm, Shader sh) {
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(Shader), &sh, RL_TAG_SHADER, rl_finShader, &out);
    return out;
}

zeraValue rl_boxFont(zeraVM* vm, Font font, bool owned) {
    rlFontBox box = { font, owned };
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(rlFontBox), &box, RL_TAG_FONT, rl_finFont, &out);
    return out;
}

zeraValue rl_boxMesh(zeraVM* vm, Mesh mesh) {
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(Mesh), &mesh, RL_TAG_MESH, rl_finMesh, &out);
    return out;
}

zeraValue rl_boxModel(zeraVM* vm, Model model) {
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(Model), &model, RL_TAG_MODEL, rl_finModel, &out);
    return out;
}

zeraValue rl_boxMaterial(zeraVM* vm, Material mat) {
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(Material), &mat, RL_TAG_MATERIAL, rl_finMaterial, &out);
    return out;
}

zeraValue rl_boxAnimList(zeraVM* vm, ModelAnimation* anims, int count) {
    rlAnimListBox box = { anims, count };
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(rlAnimListBox), &box, RL_TAG_MODEL_ANIMS, rl_finAnimList, &out);
    return out;
}

zeraValue rl_boxWave(zeraVM* vm, Wave wave) {
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(Wave), &wave, RL_TAG_WAVE, rl_finWave, &out);
    return out;
}

zeraValue rl_boxSound(zeraVM* vm, Sound sound, bool isAlias) {
    rlSoundBox box = { sound, isAlias };
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(rlSoundBox), &box, RL_TAG_SOUND, rl_finSound, &out);
    return out;
}

zeraValue rl_boxMusic(zeraVM* vm, Music music) {
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(Music), &music, RL_TAG_MUSIC, rl_finMusic, &out);
    return out;
}

zeraValue rl_boxAudioStream(zeraVM* vm, AudioStream stream) {
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(AudioStream), &stream, RL_TAG_AUDIO_STREAM, rl_finAudioStream, &out);
    return out;
}

zeraValue rl_boxAutoEvents(zeraVM* vm, AutomationEventList list) {
    zeraValue out = zera_valNull();
    rl_allocHandleBox(vm, sizeof(AutomationEventList), &list, RL_TAG_AUTO_EVENTS, rl_finAutoEvents, &out);
    return out;
}
