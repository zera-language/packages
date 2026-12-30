#ifndef ZERA_RL_COMMON_H
#define ZERA_RL_COMMON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <raylib.h>

#include "zera.h"

/* Typed OBJ_HANDLE tags for GC-managed raylib resources. */
#define RL_TAG_IMAGE       "raylib.Image"
#define RL_TAG_TEXTURE     "raylib.Texture"
#define RL_TAG_RENDERTEX   "raylib.RenderTexture"
#define RL_TAG_SHADER      "raylib.Shader"
#define RL_TAG_FONT        "raylib.Font"
#define RL_TAG_MESH        "raylib.Mesh"
#define RL_TAG_MODEL       "raylib.Model"
#define RL_TAG_MATERIAL    "raylib.Material"
#define RL_TAG_MODEL_ANIMS "raylib.ModelAnimations"
#define RL_TAG_WAVE        "raylib.Wave"
#define RL_TAG_SOUND       "raylib.Sound"
#define RL_TAG_MUSIC       "raylib.Music"
#define RL_TAG_AUDIO_STREAM "raylib.AudioStream"
#define RL_TAG_AUTO_EVENTS "raylib.AutomationEventList"

typedef struct {
    Font font;
    bool owned;
} rlFontBox;

typedef struct {
    Sound sound;
    bool isAlias;
} rlSoundBox;

typedef struct {
    ModelAnimation* anims;
    int count;
} rlAnimListBox;

/* Primitive argument validators. */
bool rl_requireWindowReady(zeraVM* vm, const char* fn);
bool rl_checkArity(zeraVM* vm, int argc, int minA, int maxA, const char* fn);
unsigned char rl_clampByte(double v);
bool rl_expectNum(zeraVM* vm, zeraValue v, const char* fn, double* out);
bool rl_expectFloat(zeraVM* vm, zeraValue v, const char* fn, float* out);
bool rl_expectInt(zeraVM* vm, zeraValue v, const char* fn, int* out);
bool rl_expectBool(zeraVM* vm, zeraValue v, const char* fn, bool* out);
bool rl_expectStr(zeraVM* vm, zeraValue v, const char* fn, const char** out);

/* Composite struct extractors (accept Arrays or Maps). */
bool rl_expectVec2(zeraVM* vm, zeraValue v, const char* fn, Vector2* out);
bool rl_expectVec3(zeraVM* vm, zeraValue v, const char* fn, Vector3* out);
bool rl_expectVec4(zeraVM* vm, zeraValue v, const char* fn, Vector4* out);
bool rl_expectRect(zeraVM* vm, zeraValue v, const char* fn, Rectangle* out);
bool rl_expectColor(zeraVM* vm, zeraValue v, const char* fn, Color* out);
bool rl_expectMatrix(zeraVM* vm, zeraValue v, const char* fn, Matrix* out);
bool rl_expectRay(zeraVM* vm, zeraValue v, const char* fn, Ray* out);
bool rl_expectBBox(zeraVM* vm, zeraValue v, const char* fn, BoundingBox* out);
bool rl_expectCam2D(zeraVM* vm, zeraValue v, const char* fn, Camera2D* out);
bool rl_expectCam3D(zeraVM* vm, zeraValue v, const char* fn, Camera3D* out);
bool rl_expectNPatch(zeraVM* vm, zeraValue v, const char* fn, NPatchInfo* out);
Vector2* rl_expectVec2Array(zeraVM* vm, zeraValue v, const char* fn, int minCount, int* outCount);
Vector3* rl_expectVec3Array(zeraVM* vm, zeraValue v, const char* fn, int minCount, int* outCount);

/* GC-safe Zera value constructors. */
void rl_setStrField(zeraVM* vm, zeraValue mapVal, const char* key, const char* str);
zeraValue rl_makeVec2(zeraVM* vm, Vector2 v);
zeraValue rl_makeVec3(zeraVM* vm, Vector3 v);
zeraValue rl_makeVec4(zeraVM* vm, Vector4 v);
zeraValue rl_makeRect(zeraVM* vm, Rectangle r);
zeraValue rl_makeColor(zeraVM* vm, Color c);
zeraValue rl_makeMatrix(zeraVM* vm, Matrix m);
zeraValue rl_makeRay(zeraVM* vm, Ray r);
zeraValue rl_makeBBox(zeraVM* vm, BoundingBox b);
zeraValue rl_makeRayCollision(zeraVM* vm, RayCollision rc);

/* Handle boxing/unboxing & finalizers. */
void* rl_allocHandleBox(zeraVM* vm, size_t size, const void* initData,
                        const char* tag, zeraFinalizerFn finalizer, zeraValue* outVal);
void* rl_expectHandlePtr(zeraVM* vm, zeraValue v, const char* tag, const char* fn);

Image* rl_expectImage(zeraVM* vm, zeraValue v, const char* fn);
Texture2D* rl_expectTexture(zeraVM* vm, zeraValue v, const char* fn);
RenderTexture2D* rl_expectRenderTexture(zeraVM* vm, zeraValue v, const char* fn);
Shader* rl_expectShader(zeraVM* vm, zeraValue v, const char* fn);
rlFontBox* rl_expectFontBox(zeraVM* vm, zeraValue v, const char* fn);
Mesh* rl_expectMesh(zeraVM* vm, zeraValue v, const char* fn);
Model* rl_expectModel(zeraVM* vm, zeraValue v, const char* fn);
Material* rl_expectMaterial(zeraVM* vm, zeraValue v, const char* fn);
rlAnimListBox* rl_expectAnimList(zeraVM* vm, zeraValue v, const char* fn);
Wave* rl_expectWave(zeraVM* vm, zeraValue v, const char* fn);
rlSoundBox* rl_expectSoundBox(zeraVM* vm, zeraValue v, const char* fn);
Music* rl_expectMusic(zeraVM* vm, zeraValue v, const char* fn);
AudioStream* rl_expectAudioStream(zeraVM* vm, zeraValue v, const char* fn);
AutomationEventList* rl_expectAutoEvents(zeraVM* vm, zeraValue v, const char* fn);

zeraValue rl_boxImage(zeraVM* vm, Image img);
zeraValue rl_boxTexture(zeraVM* vm, Texture2D tex);
zeraValue rl_boxRenderTexture(zeraVM* vm, RenderTexture2D rt);
zeraValue rl_boxShader(zeraVM* vm, Shader sh);
zeraValue rl_boxFont(zeraVM* vm, Font font, bool owned);
zeraValue rl_boxMesh(zeraVM* vm, Mesh mesh);
zeraValue rl_boxModel(zeraVM* vm, Model model);
zeraValue rl_boxMaterial(zeraVM* vm, Material mat);
zeraValue rl_boxAnimList(zeraVM* vm, ModelAnimation* anims, int count);
zeraValue rl_boxWave(zeraVM* vm, Wave wave);
zeraValue rl_boxSound(zeraVM* vm, Sound sound, bool isAlias);
zeraValue rl_boxMusic(zeraVM* vm, Music music);
zeraValue rl_boxAudioStream(zeraVM* vm, AudioStream stream);
zeraValue rl_boxAutoEvents(zeraVM* vm, AutomationEventList list);

/* Concise uniform wrappers for repetitive 0/1-argument raylib functions. */
#define RL_DEFINE_VOID0(fnName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)vm; (void)argc; (void)args; \
        cCall(); \
        *out = zera_valNull(); \
        return true; \
    }

#define RL_DEFINE_BOOL0(fnName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)vm; (void)argc; (void)args; \
        *out = zera_valBool(cCall()); \
        return true; \
    }

#define RL_DEFINE_INT0(fnName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)vm; (void)argc; (void)args; \
        *out = zera_valInt(vm, (int64_t)cCall()); \
        return true; \
    }

#define RL_DEFINE_FLT0(fnName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)vm; (void)argc; (void)args; \
        *out = zera_valFloat((double)cCall()); \
        return true; \
    }

#define RL_DEFINE_INT1_BOOL(fnName, apiName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)argc; \
        int v = 0; \
        if (!rl_expectInt(vm, args[0], apiName, &v)) return false; \
        *out = zera_valBool(cCall(v)); \
        return true; \
    }

#define RL_DEFINE_INT1_VOID(fnName, apiName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)argc; \
        int v = 0; \
        if (!rl_expectInt(vm, args[0], apiName, &v)) return false; \
        cCall(v); \
        *out = zera_valNull(); \
        return true; \
    }

#define RL_DEFINE_VALID(fnName, tagName, ptrType, checkExpr) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)vm; (void)argc; \
        if (!zera_isHandle(args[0], tagName)) { \
            *out = zera_valBool(false); \
            return true; \
        } \
        ptrType* p = (ptrType*)zera_asHandleData(args[0]); \
        *out = zera_valBool(p != NULL && (checkExpr)); \
        return true; \
    }

/* Submodule registration entry points. */
bool rl_registerCore(zeraVM* vm, zeraObjModule* mod);
bool rl_registerInput(zeraVM* vm, zeraObjModule* mod);
bool rl_registerShapes(zeraVM* vm, zeraObjModule* mod);
bool rl_registerTextures(zeraVM* vm, zeraObjModule* mod);
bool rl_registerText(zeraVM* vm, zeraObjModule* mod);
bool rl_registerModels(zeraVM* vm, zeraObjModule* mod);
bool rl_registerAudio(zeraVM* vm, zeraObjModule* mod);

#endif
