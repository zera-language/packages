#include "rl_common.h"

/* ---- Basic 3D Shapes ---- */

static bool rl_drawLine3D(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector3 a, b; Color c;
    if (!rl_expectVec3(vm, args[0], "drawLine3D", &a) ||
        !rl_expectVec3(vm, args[1], "drawLine3D", &b) ||
        !rl_expectColor(vm, args[2], "drawLine3D", &c)) return false;
    DrawLine3D(a, b, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawPoint3D(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector3 p; Color c;
    if (!rl_expectVec3(vm, args[0], "drawPoint3D", &p) ||
        !rl_expectColor(vm, args[1], "drawPoint3D", &c)) return false;
    DrawPoint3D(p, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawCircle3D(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector3 ctr, axis; float r = 0, ang = 0; Color c;
    if (!rl_expectVec3(vm, args[0], "drawCircle3D", &ctr) ||
        !rl_expectFloat(vm, args[1], "drawCircle3D", &r) ||
        !rl_expectVec3(vm, args[2], "drawCircle3D", &axis) ||
        !rl_expectFloat(vm, args[3], "drawCircle3D", &ang) ||
        !rl_expectColor(vm, args[4], "drawCircle3D", &c)) return false;
    DrawCircle3D(ctr, r, axis, ang, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTriangle3D(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector3 v1, v2, v3; Color c;
    if (!rl_expectVec3(vm, args[0], "drawTriangle3D", &v1) ||
        !rl_expectVec3(vm, args[1], "drawTriangle3D", &v2) ||
        !rl_expectVec3(vm, args[2], "drawTriangle3D", &v3) ||
        !rl_expectColor(vm, args[3], "drawTriangle3D", &c)) return false;
    DrawTriangle3D(v1, v2, v3, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTriangleStrip3D(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int count = 0; Color c;
    Vector3* pts = rl_expectVec3Array(vm, args[0], "drawTriangleStrip3D", 3, &count);
    if (pts == NULL) return false;
    if (!rl_expectColor(vm, args[1], "drawTriangleStrip3D", &c)) {
        free(pts);
        return false;
    }
    DrawTriangleStrip3D(pts, count, c);
    free(pts);
    *out = zera_valNull();
    return true;
}

static bool rl_cubeHelper(zeraVM* vm, int argc, zeraValue* args, zeraValue* out,
                          const char* fn, void (*whlFn)(Vector3, float, float, float, Color),
                          void (*vFn)(Vector3, Vector3, Color)) {
    if (!rl_checkArity(vm, argc, 2, 5, fn)) return false;
    Vector3 pos; Color c = WHITE;
    if (!rl_expectVec3(vm, args[0], fn, &pos)) return false;
    if (zera_isNumber(args[1])) {
        if (!rl_checkArity(vm, argc, 4, 5, fn)) return false;
        float w = 1, h = 1, l = 1;
        if (!rl_expectFloat(vm, args[1], fn, &w) ||
            !rl_expectFloat(vm, args[2], fn, &h) ||
            !rl_expectFloat(vm, args[3], fn, &l)) return false;
        if (argc >= 5 && !zera_isNull(args[4]) && !rl_expectColor(vm, args[4], fn, &c)) return false;
        whlFn(pos, w, h, l, c);
    } else {
        if (!rl_checkArity(vm, argc, 2, 3, fn)) return false;
        Vector3 sz;
        if (!rl_expectVec3(vm, args[1], fn, &sz)) return false;
        if (argc >= 3 && !zera_isNull(args[2]) && !rl_expectColor(vm, args[2], fn, &c)) return false;
        vFn(pos, sz, c);
    }
    *out = zera_valNull();
    return true;
}

static bool rl_cube(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    return rl_cubeHelper(vm, argc, args, out, "cube", DrawCube, DrawCubeV);
}
static bool rl_cubeWires(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    return rl_cubeHelper(vm, argc, args, out, "cubeWires", DrawCubeWires, DrawCubeWiresV);
}

static bool rl_sphere(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (!rl_checkArity(vm, argc, 1, 5, "sphere")) return false;
    Vector3 pos; float r = 1.0f; Color c = WHITE; int rings = 0, slices = 0;
    if (!rl_expectVec3(vm, args[0], "sphere", &pos)) return false;
    if (argc >= 2 && !zera_isNull(args[1]) && !rl_expectFloat(vm, args[1], "sphere", &r)) return false;
    if (argc >= 3 && !zera_isNull(args[2]) && !rl_expectColor(vm, args[2], "sphere", &c)) return false;
    if (argc >= 4 && !zera_isNull(args[3]) && !rl_expectInt(vm, args[3], "sphere", &rings)) return false;
    if (argc >= 5 && !zera_isNull(args[4]) && !rl_expectInt(vm, args[4], "sphere", &slices)) return false;
    if (rings > 0 || slices > 0) {
        DrawSphereEx(pos, r, rings > 0 ? rings : 16, slices > 0 ? slices : 16, c);
    } else {
        DrawSphere(pos, r, c);
    }
    *out = zera_valNull();
    return true;
}

typedef void (*rlSphereExFn)(Vector3, float, int, int, Color);
static bool rl_sphereExHelper(zeraVM* vm, zeraValue* args, zeraValue* out,
                              const char* fn, rlSphereExFn drawFn) {
    Vector3 pos; float r = 1.0f; int rings = 16, slices = 16; Color c;
    if (!rl_expectVec3(vm, args[0], fn, &pos) ||
        !rl_expectFloat(vm, args[1], fn, &r) ||
        !rl_expectInt(vm, args[2], fn, &rings) ||
        !rl_expectInt(vm, args[3], fn, &slices) ||
        !rl_expectColor(vm, args[4], fn, &c)) return false;
    drawFn(pos, r, rings, slices, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawSphereWires(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_sphereExHelper(vm, args, out, "sphereWires", DrawSphereWires);
}

typedef void (*rlCylFn)(Vector3, float, float, float, int, Color);
static bool rl_cylHelper(zeraVM* vm, zeraValue* args, zeraValue* out,
                         const char* fn, rlCylFn drawFn) {
    Vector3 pos; float rt = 1, rb = 1, h = 1; int slices = 16; Color c;
    if (!rl_expectVec3(vm, args[0], fn, &pos) ||
        !rl_expectFloat(vm, args[1], fn, &rt) ||
        !rl_expectFloat(vm, args[2], fn, &rb) ||
        !rl_expectFloat(vm, args[3], fn, &h) ||
        !rl_expectInt(vm, args[4], fn, &slices) ||
        !rl_expectColor(vm, args[5], fn, &c)) return false;
    drawFn(pos, rt, rb, h, slices, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawCylinder(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_cylHelper(vm, args, out, "drawCylinder", DrawCylinder);
}
static bool rl_drawCylinderWires(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_cylHelper(vm, args, out, "drawCylinderWires", DrawCylinderWires);
}

static bool rl_drawCapsule(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector3 a, b; float r = 1.0f; int slices = 8, rings = 8; Color c;
    if (!rl_expectVec3(vm, args[0], "drawCapsule", &a) ||
        !rl_expectVec3(vm, args[1], "drawCapsule", &b) ||
        !rl_expectFloat(vm, args[2], "drawCapsule", &r) ||
        !rl_expectInt(vm, args[3], "drawCapsule", &slices) ||
        !rl_expectInt(vm, args[4], "drawCapsule", &rings) ||
        !rl_expectColor(vm, args[5], "drawCapsule", &c)) return false;
    DrawCapsule(a, b, r, slices, rings, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawCapsuleWires(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector3 a, b; float r = 1.0f; int slices = 8, rings = 8; Color c;
    if (!rl_expectVec3(vm, args[0], "drawCapsuleWires", &a) ||
        !rl_expectVec3(vm, args[1], "drawCapsuleWires", &b) ||
        !rl_expectFloat(vm, args[2], "drawCapsuleWires", &r) ||
        !rl_expectInt(vm, args[3], "drawCapsuleWires", &slices) ||
        !rl_expectInt(vm, args[4], "drawCapsuleWires", &rings) ||
        !rl_expectColor(vm, args[5], "drawCapsuleWires", &c)) return false;
    DrawCapsuleWires(a, b, r, slices, rings, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawPlane(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector3 ctr; Vector2 sz; Color c;
    if (!rl_expectVec3(vm, args[0], "drawPlane", &ctr) ||
        !rl_expectVec2(vm, args[1], "drawPlane", &sz) ||
        !rl_expectColor(vm, args[2], "drawPlane", &c)) return false;
    DrawPlane(ctr, sz, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRay(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Ray r; Color c;
    if (!rl_expectRay(vm, args[0], "drawRay", &r) ||
        !rl_expectColor(vm, args[1], "drawRay", &c)) return false;
    DrawRay(r, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawGrid(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    if (!rl_checkArity(vm, argc, 0, 2, "grid")) return false;
    int slices = 10; float spacing = 1.0f;
    if (argc >= 1 && !zera_isNull(args[0]) && !rl_expectInt(vm, args[0], "grid", &slices)) return false;
    if (argc >= 2 && !zera_isNull(args[1]) && !rl_expectFloat(vm, args[1], "grid", &spacing)) return false;
    DrawGrid(slices, spacing);
    *out = zera_valNull();
    return true;
}

/* ---- Meshes ---- */

static bool rl_genMeshPoly(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int sides = 6; float r = 1.0f;
    if (!rl_expectInt(vm, args[0], "genMeshPoly", &sides) ||
        !rl_expectFloat(vm, args[1], "genMeshPoly", &r)) return false;
    *out = rl_boxMesh(vm, GenMeshPoly(sides, r));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genMeshPlane(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    float w = 1, l = 1; int rx = 1, rz = 1;
    if (!rl_expectFloat(vm, args[0], "genMeshPlane", &w) ||
        !rl_expectFloat(vm, args[1], "genMeshPlane", &l) ||
        !rl_expectInt(vm, args[2], "genMeshPlane", &rx) ||
        !rl_expectInt(vm, args[3], "genMeshPlane", &rz)) return false;
    *out = rl_boxMesh(vm, GenMeshPlane(w, l, rx, rz));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genMeshCube(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    float w = 1, h = 1, l = 1;
    if (!rl_expectFloat(vm, args[0], "genMeshCube", &w) ||
        !rl_expectFloat(vm, args[1], "genMeshCube", &h) ||
        !rl_expectFloat(vm, args[2], "genMeshCube", &l)) return false;
    *out = rl_boxMesh(vm, GenMeshCube(w, h, l));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genMeshSphere(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    float r = 1; int rings = 16, slices = 16;
    if (!rl_expectFloat(vm, args[0], "genMeshSphere", &r) ||
        !rl_expectInt(vm, args[1], "genMeshSphere", &rings) ||
        !rl_expectInt(vm, args[2], "genMeshSphere", &slices)) return false;
    *out = rl_boxMesh(vm, GenMeshSphere(r, rings, slices));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genMeshHemiSphere(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    float r = 1; int rings = 16, slices = 16;
    if (!rl_expectFloat(vm, args[0], "genMeshHemiSphere", &r) ||
        !rl_expectInt(vm, args[1], "genMeshHemiSphere", &rings) ||
        !rl_expectInt(vm, args[2], "genMeshHemiSphere", &slices)) return false;
    *out = rl_boxMesh(vm, GenMeshHemiSphere(r, rings, slices));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genMeshCylinder(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    float r = 1, h = 1; int slices = 16;
    if (!rl_expectFloat(vm, args[0], "genMeshCylinder", &r) ||
        !rl_expectFloat(vm, args[1], "genMeshCylinder", &h) ||
        !rl_expectInt(vm, args[2], "genMeshCylinder", &slices)) return false;
    *out = rl_boxMesh(vm, GenMeshCylinder(r, h, slices));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genMeshCone(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    float r = 1, h = 1; int slices = 16;
    if (!rl_expectFloat(vm, args[0], "genMeshCone", &r) ||
        !rl_expectFloat(vm, args[1], "genMeshCone", &h) ||
        !rl_expectInt(vm, args[2], "genMeshCone", &slices)) return false;
    *out = rl_boxMesh(vm, GenMeshCone(r, h, slices));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genMeshTorus(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    float r = 1, sz = 0.25f; int radSeg = 16, sides = 16;
    if (!rl_expectFloat(vm, args[0], "genMeshTorus", &r) ||
        !rl_expectFloat(vm, args[1], "genMeshTorus", &sz) ||
        !rl_expectInt(vm, args[2], "genMeshTorus", &radSeg) ||
        !rl_expectInt(vm, args[3], "genMeshTorus", &sides)) return false;
    *out = rl_boxMesh(vm, GenMeshTorus(r, sz, radSeg, sides));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genMeshKnot(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    float r = 1, sz = 0.25f; int radSeg = 16, sides = 16;
    if (!rl_expectFloat(vm, args[0], "genMeshKnot", &r) ||
        !rl_expectFloat(vm, args[1], "genMeshKnot", &sz) ||
        !rl_expectInt(vm, args[2], "genMeshKnot", &radSeg) ||
        !rl_expectInt(vm, args[3], "genMeshKnot", &sides)) return false;
    *out = rl_boxMesh(vm, GenMeshKnot(r, sz, radSeg, sides));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genMeshHeightmap(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "genMeshHeightmap");
    Vector3 sz;
    if (img == NULL || !rl_expectVec3(vm, args[1], "genMeshHeightmap", &sz)) return false;
    *out = rl_boxMesh(vm, GenMeshHeightmap(*img, sz));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genMeshCubicmap(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "genMeshCubicmap");
    Vector3 csz;
    if (img == NULL || !rl_expectVec3(vm, args[1], "genMeshCubicmap", &csz)) return false;
    *out = rl_boxMesh(vm, GenMeshCubicmap(*img, csz));
    return !ZERA_IS_NULL(*out);
}

static bool rl_uploadMesh(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Mesh* m = rl_expectMesh(vm, args[0], "uploadMesh");
    bool dyn = false;
    if (m == NULL || !rl_expectBool(vm, args[1], "uploadMesh", &dyn)) return false;
    UploadMesh(m, dyn);
    *out = zera_valNull();
    return true;
}

static bool rl_unloadMesh(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectMesh(vm, args[0], "unloadMesh") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

static bool rl_getMeshBoundingBox(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Mesh* m = rl_expectMesh(vm, args[0], "getMeshBoundingBox");
    if (m == NULL) return false;
    *out = rl_makeBBox(vm, GetMeshBoundingBox(*m));
    return true;
}

static bool rl_genMeshTangents(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Mesh* m = rl_expectMesh(vm, args[0], "genMeshTangents");
    if (m == NULL) return false;
    GenMeshTangents(m);
    *out = zera_valNull();
    return true;
}

static bool rl_exportMesh(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Mesh* m = rl_expectMesh(vm, args[0], "exportMesh");
    const char* path = NULL;
    if (m == NULL || !rl_expectStr(vm, args[1], "exportMesh", &path)) return false;
    *out = zera_valBool(ExportMesh(*m, path));
    return true;
}

static bool rl_meshVertexCount(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Mesh* m = rl_expectMesh(vm, args[0], "meshVertexCount");
    if (m == NULL) return false;
    *out = zera_valInt(vm, m->vertexCount);
    return true;
}

static bool rl_meshTriangleCount(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Mesh* m = rl_expectMesh(vm, args[0], "meshTriangleCount");
    if (m == NULL) return false;
    *out = zera_valInt(vm, m->triangleCount);
    return true;
}

static bool rl_drawMesh(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Mesh* m = rl_expectMesh(vm, args[0], "drawMesh");
    Material* mat = rl_expectMaterial(vm, args[1], "drawMesh");
    Matrix xform;
    if (m == NULL || mat == NULL || !rl_expectMatrix(vm, args[2], "drawMesh", &xform)) return false;
    DrawMesh(*m, *mat, xform);
    *out = zera_valNull();
    return true;
}

/* ---- Models, Materials & Animations ---- */

static bool rl_loadModel(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* path = NULL;
    if (!rl_expectStr(vm, args[0], "loadModel", &path)) return false;
    *out = rl_boxModel(vm, LoadModel(path));
    return !ZERA_IS_NULL(*out);
}

static bool rl_loadModelFromMesh(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Mesh* m = rl_expectMesh(vm, args[0], "loadModelFromMesh");
    if (m == NULL) return false;
    /* LoadModelFromMesh transfers ownership of mesh buffers into the returned Model. */
    Mesh copy = *m;
    memset(m, 0, sizeof(Mesh));
    zera_closeHandleValue(vm, args[0]);
    *out = rl_boxModel(vm, LoadModelFromMesh(copy));
    return !ZERA_IS_NULL(*out);
}

RL_DEFINE_VALID(rl_isModelValid, RL_TAG_MODEL, Model, IsModelValid(*p))

static bool rl_unloadModel(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectModel(vm, args[0], "unloadModel") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

static bool rl_getModelBoundingBox(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Model* mod = rl_expectModel(vm, args[0], "getModelBoundingBox");
    if (mod == NULL) return false;
    *out = rl_makeBBox(vm, GetModelBoundingBox(*mod));
    return true;
}

typedef void (*rlModelDrawFn)(Model, Vector3, float, Color);
static bool rl_modelDrawHelper(zeraVM* vm, zeraValue* args, zeraValue* out,
                               const char* fn, rlModelDrawFn drawFn) {
    Model* mod = rl_expectModel(vm, args[0], fn);
    Vector3 pos; float scale = 1.0f; Color tint;
    if (mod == NULL ||
        !rl_expectVec3(vm, args[1], fn, &pos) ||
        !rl_expectFloat(vm, args[2], fn, &scale) ||
        !rl_expectColor(vm, args[3], fn, &tint)) return false;
    drawFn(*mod, pos, scale, tint);
    *out = zera_valNull();
    return true;
}

static bool rl_drawModel(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_modelDrawHelper(vm, args, out, "drawModel", DrawModel);
}
static bool rl_drawModelWires(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_modelDrawHelper(vm, args, out, "drawModelWires", DrawModelWires);
}
static bool rl_drawModelPoints(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_modelDrawHelper(vm, args, out, "drawModelPoints", DrawModelPoints);
}

typedef void (*rlModelDrawExFn)(Model, Vector3, Vector3, float, Vector3, Color);
static bool rl_modelDrawExHelper(zeraVM* vm, zeraValue* args, zeraValue* out,
                                 const char* fn, rlModelDrawExFn drawFn) {
    Model* mod = rl_expectModel(vm, args[0], fn);
    Vector3 pos, axis, scale; float ang = 0.0f; Color tint;
    if (mod == NULL ||
        !rl_expectVec3(vm, args[1], fn, &pos) ||
        !rl_expectVec3(vm, args[2], fn, &axis) ||
        !rl_expectFloat(vm, args[3], fn, &ang) ||
        !rl_expectVec3(vm, args[4], fn, &scale) ||
        !rl_expectColor(vm, args[5], fn, &tint)) return false;
    drawFn(*mod, pos, axis, ang, scale, tint);
    *out = zera_valNull();
    return true;
}

static bool rl_drawModelEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_modelDrawExHelper(vm, args, out, "drawModelEx", DrawModelEx);
}
static bool rl_drawModelWiresEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_modelDrawExHelper(vm, args, out, "drawModelWiresEx", DrawModelWiresEx);
}
static bool rl_drawModelPointsEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; return rl_modelDrawExHelper(vm, args, out, "drawModelPointsEx", DrawModelPointsEx);
}

static bool rl_drawBoundingBox(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    BoundingBox bb; Color c;
    if (!rl_expectBBox(vm, args[0], "drawBoundingBox", &bb) ||
        !rl_expectColor(vm, args[1], "drawBoundingBox", &c)) return false;
    DrawBoundingBox(bb, c);
    *out = zera_valNull();
    return true;
}

static bool rl_drawBillboard(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Camera3D cam; Texture2D* tex = rl_expectTexture(vm, args[1], "drawBillboard");
    Vector3 pos; float scale = 1.0f; Color tint;
    if (tex == NULL ||
        !rl_expectCam3D(vm, args[0], "drawBillboard", &cam) ||
        !rl_expectVec3(vm, args[2], "drawBillboard", &pos) ||
        !rl_expectFloat(vm, args[3], "drawBillboard", &scale) ||
        !rl_expectColor(vm, args[4], "drawBillboard", &tint)) return false;
    DrawBillboard(cam, *tex, pos, scale, tint);
    *out = zera_valNull();
    return true;
}

static bool rl_loadMaterialDefault(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    *out = rl_boxMaterial(vm, LoadMaterialDefault());
    return !ZERA_IS_NULL(*out);
}

RL_DEFINE_VALID(rl_isMaterialValid, RL_TAG_MATERIAL, Material, IsMaterialValid(*p))

static bool rl_unloadMaterial(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectMaterial(vm, args[0], "unloadMaterial") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

static bool rl_setMaterialTexture(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Material* mat = rl_expectMaterial(vm, args[0], "setMaterialTexture");
    int mapType = 0;
    Texture2D* tex = rl_expectTexture(vm, args[2], "setMaterialTexture");
    if (mat == NULL || tex == NULL ||
        !rl_expectInt(vm, args[1], "setMaterialTexture", &mapType)) return false;
    SetMaterialTexture(mat, mapType, *tex);
    *out = zera_valNull();
    return true;
}

static bool rl_loadModelAnimations(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* path = NULL;
    if (!rl_expectStr(vm, args[0], "loadModelAnimations", &path)) return false;
    int count = 0;
    ModelAnimation* anims = LoadModelAnimations(path, &count);
    *out = rl_boxAnimList(vm, anims, count);
    return !ZERA_IS_NULL(*out);
}

static bool rl_animListCount(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlAnimListBox* box = rl_expectAnimList(vm, args[0], "animListCount");
    if (box == NULL) return false;
    *out = zera_valInt(vm, box->count);
    return true;
}

static bool rl_updateModelAnimation(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Model* mod = rl_expectModel(vm, args[0], "updateModelAnimation");
    rlAnimListBox* box = rl_expectAnimList(vm, args[1], "updateModelAnimation");
    int animIdx = 0, frame = 0;
    if (mod == NULL || box == NULL ||
        !rl_expectInt(vm, args[2], "updateModelAnimation", &animIdx) ||
        !rl_expectInt(vm, args[3], "updateModelAnimation", &frame)) return false;
    if (animIdx < 0 || animIdx >= box->count) {
        return zera_throwError(vm, ZERA_ERR_INDEX, "updateModelAnimation() animation index out of range.");
    }
    UpdateModelAnimation(*mod, box->anims[animIdx], frame);
    *out = zera_valNull();
    return true;
}

static bool rl_unloadModelAnimations(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectAnimList(vm, args[0], "unloadModelAnimations") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

/* ---- 3D Collisions & Raycasts ---- */

static bool rl_checkCollisionSpheres(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector3 c1, c2; float r1 = 0, r2 = 0;
    if (!rl_expectVec3(vm, args[0], "checkCollisionSpheres", &c1) ||
        !rl_expectFloat(vm, args[1], "checkCollisionSpheres", &r1) ||
        !rl_expectVec3(vm, args[2], "checkCollisionSpheres", &c2) ||
        !rl_expectFloat(vm, args[3], "checkCollisionSpheres", &r2)) return false;
    *out = zera_valBool(CheckCollisionSpheres(c1, r1, c2, r2));
    return true;
}

static bool rl_checkCollisionBoxes(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    BoundingBox b1, b2;
    if (!rl_expectBBox(vm, args[0], "checkCollisionBoxes", &b1) ||
        !rl_expectBBox(vm, args[1], "checkCollisionBoxes", &b2)) return false;
    *out = zera_valBool(CheckCollisionBoxes(b1, b2));
    return true;
}

static bool rl_checkCollisionBoxSphere(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    BoundingBox b; Vector3 ctr; float r = 0;
    if (!rl_expectBBox(vm, args[0], "checkCollisionBoxSphere", &b) ||
        !rl_expectVec3(vm, args[1], "checkCollisionBoxSphere", &ctr) ||
        !rl_expectFloat(vm, args[2], "checkCollisionBoxSphere", &r)) return false;
    *out = zera_valBool(CheckCollisionBoxSphere(b, ctr, r));
    return true;
}

static bool rl_getRayCollisionSphere(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Ray ray; Vector3 ctr; float r = 0;
    if (!rl_expectRay(vm, args[0], "getRayCollisionSphere", &ray) ||
        !rl_expectVec3(vm, args[1], "getRayCollisionSphere", &ctr) ||
        !rl_expectFloat(vm, args[2], "getRayCollisionSphere", &r)) return false;
    *out = rl_makeRayCollision(vm, GetRayCollisionSphere(ray, ctr, r));
    return true;
}

static bool rl_getRayCollisionBox(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Ray ray; BoundingBox b;
    if (!rl_expectRay(vm, args[0], "getRayCollisionBox", &ray) ||
        !rl_expectBBox(vm, args[1], "getRayCollisionBox", &b)) return false;
    *out = rl_makeRayCollision(vm, GetRayCollisionBox(ray, b));
    return true;
}

static bool rl_getRayCollisionMesh(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Ray ray; Mesh* m = rl_expectMesh(vm, args[1], "getRayCollisionMesh"); Matrix xf;
    if (m == NULL ||
        !rl_expectRay(vm, args[0], "getRayCollisionMesh", &ray) ||
        !rl_expectMatrix(vm, args[2], "getRayCollisionMesh", &xf)) return false;
    *out = rl_makeRayCollision(vm, GetRayCollisionMesh(ray, *m, xf));
    return true;
}

static bool rl_getRayCollisionTriangle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Ray ray; Vector3 p1, p2, p3;
    if (!rl_expectRay(vm, args[0], "getRayCollisionTriangle", &ray) ||
        !rl_expectVec3(vm, args[1], "getRayCollisionTriangle", &p1) ||
        !rl_expectVec3(vm, args[2], "getRayCollisionTriangle", &p2) ||
        !rl_expectVec3(vm, args[3], "getRayCollisionTriangle", &p3)) return false;
    *out = rl_makeRayCollision(vm, GetRayCollisionTriangle(ray, p1, p2, p3));
    return true;
}

static bool rl_getRayCollisionQuad(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Ray ray; Vector3 p1, p2, p3, p4;
    if (!rl_expectRay(vm, args[0], "getRayCollisionQuad", &ray) ||
        !rl_expectVec3(vm, args[1], "getRayCollisionQuad", &p1) ||
        !rl_expectVec3(vm, args[2], "getRayCollisionQuad", &p2) ||
        !rl_expectVec3(vm, args[3], "getRayCollisionQuad", &p3) ||
        !rl_expectVec3(vm, args[4], "getRayCollisionQuad", &p4)) return false;
    *out = rl_makeRayCollision(vm, GetRayCollisionQuad(ray, p1, p2, p3, p4));
    return true;
}

static const zeraModuleEntry rl_modelsEntries[] = {
    ZERA_MODULE_FN("line3D",                 rl_drawLine3D,             3),
    ZERA_MODULE_FN("point3D",                rl_drawPoint3D,            2),
    ZERA_MODULE_FN("circle3D",               rl_drawCircle3D,           5),
    ZERA_MODULE_FN("triangle3D",             rl_drawTriangle3D,         4),
    ZERA_MODULE_FN("triangleStrip3D",        rl_drawTriangleStrip3D,    2),
    ZERA_MODULE_FN("cube",                   rl_cube,                  -1),
    ZERA_MODULE_FN("cubeWires",              rl_cubeWires,             -1),
    ZERA_MODULE_FN("sphere",                 rl_sphere,                -1),
    ZERA_MODULE_FN("sphereWires",            rl_drawSphereWires,        5),
    ZERA_MODULE_FN("cylinder",               rl_drawCylinder,           6),
    ZERA_MODULE_FN("cylinderWires",          rl_drawCylinderWires,      6),
    ZERA_MODULE_FN("capsule",                rl_drawCapsule,            6),
    ZERA_MODULE_FN("capsuleWires",           rl_drawCapsuleWires,       6),
    ZERA_MODULE_FN("plane",                  rl_drawPlane,              3),
    ZERA_MODULE_FN("ray3D",                  rl_drawRay,                2),
    ZERA_MODULE_FN("grid",                   rl_drawGrid,              -1),
    ZERA_MODULE_FN("genMeshPoly",            rl_genMeshPoly,            2),
    ZERA_MODULE_FN("genMeshPlane",           rl_genMeshPlane,           4),
    ZERA_MODULE_FN("genMeshCube",            rl_genMeshCube,            3),
    ZERA_MODULE_FN("genMeshSphere",          rl_genMeshSphere,          3),
    ZERA_MODULE_FN("genMeshHemiSphere",      rl_genMeshHemiSphere,      3),
    ZERA_MODULE_FN("genMeshCylinder",        rl_genMeshCylinder,        3),
    ZERA_MODULE_FN("genMeshCone",            rl_genMeshCone,            3),
    ZERA_MODULE_FN("genMeshTorus",           rl_genMeshTorus,           4),
    ZERA_MODULE_FN("genMeshKnot",            rl_genMeshKnot,            4),
    ZERA_MODULE_FN("genMeshHeightmap",       rl_genMeshHeightmap,       2),
    ZERA_MODULE_FN("genMeshCubicmap",        rl_genMeshCubicmap,        2),
    ZERA_MODULE_FN("uploadMesh",             rl_uploadMesh,             2),
    ZERA_MODULE_FN("unloadMesh",             rl_unloadMesh,             1),
    ZERA_MODULE_FN("getMeshBoundingBox",     rl_getMeshBoundingBox,     1),
    ZERA_MODULE_FN("genMeshTangents",        rl_genMeshTangents,        1),
    ZERA_MODULE_FN("exportMesh",             rl_exportMesh,             2),
    ZERA_MODULE_FN("meshVertexCount",        rl_meshVertexCount,        1),
    ZERA_MODULE_FN("meshTriangleCount",      rl_meshTriangleCount,      1),
    ZERA_MODULE_FN("drawMesh",               rl_drawMesh,               3),
    ZERA_MODULE_FN("loadModel",              rl_loadModel,              1),
    ZERA_MODULE_FN("loadModelFromMesh",      rl_loadModelFromMesh,      1),
    ZERA_MODULE_FN("isModelValid",           rl_isModelValid,           1),
    ZERA_MODULE_FN("unloadModel",            rl_unloadModel,            1),
    ZERA_MODULE_FN("getModelBoundingBox",    rl_getModelBoundingBox,    1),
    ZERA_MODULE_FN("drawModel",              rl_drawModel,              4),
    ZERA_MODULE_FN("drawModelEx",            rl_drawModelEx,            6),
    ZERA_MODULE_FN("drawModelWires",         rl_drawModelWires,         4),
    ZERA_MODULE_FN("drawModelWiresEx",       rl_drawModelWiresEx,       6),
    ZERA_MODULE_FN("drawModelPoints",        rl_drawModelPoints,        4),
    ZERA_MODULE_FN("drawModelPointsEx",      rl_drawModelPointsEx,      6),
    ZERA_MODULE_FN("drawBoundingBox",        rl_drawBoundingBox,        2),
    ZERA_MODULE_FN("drawBillboard",          rl_drawBillboard,          5),
    ZERA_MODULE_FN("loadMaterialDefault",    rl_loadMaterialDefault,    0),
    ZERA_MODULE_FN("isMaterialValid",        rl_isMaterialValid,        1),
    ZERA_MODULE_FN("unloadMaterial",         rl_unloadMaterial,         1),
    ZERA_MODULE_FN("setMaterialTexture",     rl_setMaterialTexture,     3),
    ZERA_MODULE_FN("loadModelAnimations",    rl_loadModelAnimations,    1),
    ZERA_MODULE_FN("animListCount",          rl_animListCount,          1),
    ZERA_MODULE_FN("updateModelAnimation",   rl_updateModelAnimation,   4),
    ZERA_MODULE_FN("unloadModelAnimations",  rl_unloadModelAnimations,  1),
    ZERA_MODULE_FN("hitSpheres",             rl_checkCollisionSpheres,  4),
    ZERA_MODULE_FN("hitBoxes",               rl_checkCollisionBoxes,    2),
    ZERA_MODULE_FN("hitBoxSphere",           rl_checkCollisionBoxSphere,3),
    ZERA_MODULE_FN("raySphere",              rl_getRayCollisionSphere,  3),
    ZERA_MODULE_FN("rayBox",                 rl_getRayCollisionBox,     2),
    ZERA_MODULE_FN("rayMesh",                rl_getRayCollisionMesh,    3),
    ZERA_MODULE_FN("rayTriangle",            rl_getRayCollisionTriangle,4),
    ZERA_MODULE_FN("rayQuad",                rl_getRayCollisionQuad,    5),
};

bool rl_registerModels(zeraVM* vm, zeraObjModule* mod) {
    return zera_moduleExportEntries(
        vm, mod, rl_modelsEntries, (int)(sizeof(rl_modelsEntries) / sizeof(rl_modelsEntries[0])));
}
