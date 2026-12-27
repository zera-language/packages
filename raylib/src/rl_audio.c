#include "rl_common.h"

/* ---- Audio Device ---- */

RL_DEFINE_VOID0(rl_initAudioDevice, InitAudioDevice)
RL_DEFINE_VOID0(rl_closeAudioDevice, CloseAudioDevice)
RL_DEFINE_BOOL0(rl_isAudioDeviceReady, IsAudioDeviceReady)
RL_DEFINE_FLT0(rl_getMasterVolume, GetMasterVolume)

static bool rl_setMasterVolume(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    float vol = 1.0f;
    if (!rl_expectFloat(vm, args[0], "setMasterVolume", &vol)) return false;
    SetMasterVolume(vol);
    *out = zera_valNull();
    return true;
}

/* ---- Wave ---- */

static bool rl_loadWave(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* path = NULL;
    if (!rl_expectStr(vm, args[0], "loadWave", &path)) return false;
    *out = rl_boxWave(vm, LoadWave(path));
    return !ZERA_IS_NULL(*out);
}

RL_DEFINE_VALID(rl_isWaveValid, RL_TAG_WAVE, Wave, IsWaveValid(*p))

static bool rl_unloadWave(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectWave(vm, args[0], "unloadWave") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

static bool rl_exportWave(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Wave* w = rl_expectWave(vm, args[0], "exportWave");
    const char* path = NULL;
    if (w == NULL || !rl_expectStr(vm, args[1], "exportWave", &path)) return false;
    *out = zera_valBool(ExportWave(*w, path));
    return true;
}

static bool rl_waveCopy(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Wave* w = rl_expectWave(vm, args[0], "waveCopy");
    if (w == NULL) return false;
    *out = rl_boxWave(vm, WaveCopy(*w));
    return !ZERA_IS_NULL(*out);
}

static bool rl_waveCrop(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Wave* w = rl_expectWave(vm, args[0], "waveCrop");
    int initF = 0, endF = 0;
    if (w == NULL ||
        !rl_expectInt(vm, args[1], "waveCrop", &initF) ||
        !rl_expectInt(vm, args[2], "waveCrop", &endF)) return false;
    WaveCrop(w, initF, endF);
    *out = zera_valNull();
    return true;
}

static bool rl_waveFormat(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Wave* w = rl_expectWave(vm, args[0], "waveFormat");
    int sr = 44100, ss = 16, ch = 1;
    if (w == NULL ||
        !rl_expectInt(vm, args[1], "waveFormat", &sr) ||
        !rl_expectInt(vm, args[2], "waveFormat", &ss) ||
        !rl_expectInt(vm, args[3], "waveFormat", &ch)) return false;
    WaveFormat(w, sr, ss, ch);
    *out = zera_valNull();
    return true;
}

static bool rl_waveInfo(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Wave* w = rl_expectWave(vm, args[0], "waveInfo");
    if (w == NULL) return false;
    zeraValue m = zera_valMap(vm);
    zera_push(vm, m);
    zera_mapSetStr(vm, m, "frameCount", zera_valInt(vm, (int64_t)w->frameCount));
    zera_mapSetStr(vm, m, "sampleRate", zera_valInt(vm, (int64_t)w->sampleRate));
    zera_mapSetStr(vm, m, "sampleSize", zera_valInt(vm, (int64_t)w->sampleSize));
    zera_mapSetStr(vm, m, "channels", zera_valInt(vm, (int64_t)w->channels));
    zera_pop(vm);
    *out = m;
    return true;
}

/* ---- Sound ---- */

static bool rl_loadSound(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* path = NULL;
    if (!rl_expectStr(vm, args[0], "loadSound", &path)) return false;
    *out = rl_boxSound(vm, LoadSound(path), false);
    return !ZERA_IS_NULL(*out);
}

static bool rl_loadSoundFromWave(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Wave* w = rl_expectWave(vm, args[0], "loadSoundFromWave");
    if (w == NULL) return false;
    *out = rl_boxSound(vm, LoadSoundFromWave(*w), false);
    return !ZERA_IS_NULL(*out);
}

static bool rl_loadSoundAlias(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlSoundBox* sb = rl_expectSoundBox(vm, args[0], "loadSoundAlias");
    if (sb == NULL) return false;
    *out = rl_boxSound(vm, LoadSoundAlias(sb->sound), true);
    return !ZERA_IS_NULL(*out);
}

RL_DEFINE_VALID(rl_isSoundValid, RL_TAG_SOUND, rlSoundBox, IsSoundValid(p->sound))

static bool rl_unloadSound(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectSoundBox(vm, args[0], "unloadSound") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

#define RL_DEFINE_SOUND_VOID(fnName, apiName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)argc; \
        rlSoundBox* sb = rl_expectSoundBox(vm, args[0], apiName); \
        if (sb == NULL) return false; \
        cCall(sb->sound); \
        *out = zera_valNull(); \
        return true; \
    }

#define RL_DEFINE_SOUND_FLT(fnName, apiName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)argc; \
        rlSoundBox* sb = rl_expectSoundBox(vm, args[0], apiName); \
        float v = 0.0f; \
        if (sb == NULL || !rl_expectFloat(vm, args[1], apiName, &v)) return false; \
        cCall(sb->sound, v); \
        *out = zera_valNull(); \
        return true; \
    }

RL_DEFINE_SOUND_VOID(rl_playSound, "playSound", PlaySound)
RL_DEFINE_SOUND_VOID(rl_stopSound, "stopSound", StopSound)
RL_DEFINE_SOUND_VOID(rl_pauseSound, "pauseSound", PauseSound)
RL_DEFINE_SOUND_VOID(rl_resumeSound, "resumeSound", ResumeSound)
RL_DEFINE_SOUND_FLT(rl_setSoundVolume, "setSoundVolume", SetSoundVolume)
RL_DEFINE_SOUND_FLT(rl_setSoundPitch, "setSoundPitch", SetSoundPitch)
RL_DEFINE_SOUND_FLT(rl_setSoundPan, "setSoundPan", SetSoundPan)

static bool rl_isSoundPlaying(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlSoundBox* sb = rl_expectSoundBox(vm, args[0], "isSoundPlaying");
    if (sb == NULL) return false;
    *out = zera_valBool(IsSoundPlaying(sb->sound));
    return true;
}

/* ---- Music ---- */

static bool rl_loadMusicStream(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* path = NULL;
    if (!rl_expectStr(vm, args[0], "loadMusicStream", &path)) return false;
    *out = rl_boxMusic(vm, LoadMusicStream(path));
    return !ZERA_IS_NULL(*out);
}

RL_DEFINE_VALID(rl_isMusicValid, RL_TAG_MUSIC, Music, IsMusicValid(*p))

static bool rl_unloadMusicStream(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectMusic(vm, args[0], "unloadMusicStream") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

#define RL_DEFINE_MUSIC_VOID(fnName, apiName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)argc; \
        Music* m = rl_expectMusic(vm, args[0], apiName); \
        if (m == NULL) return false; \
        cCall(*m); \
        *out = zera_valNull(); \
        return true; \
    }

#define RL_DEFINE_MUSIC_FLT(fnName, apiName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)argc; \
        Music* m = rl_expectMusic(vm, args[0], apiName); \
        float v = 0.0f; \
        if (m == NULL || !rl_expectFloat(vm, args[1], apiName, &v)) return false; \
        cCall(*m, v); \
        *out = zera_valNull(); \
        return true; \
    }

RL_DEFINE_MUSIC_VOID(rl_playMusicStream, "playMusicStream", PlayMusicStream)
RL_DEFINE_MUSIC_VOID(rl_updateMusicStream, "updateMusicStream", UpdateMusicStream)
RL_DEFINE_MUSIC_VOID(rl_stopMusicStream, "stopMusicStream", StopMusicStream)
RL_DEFINE_MUSIC_VOID(rl_pauseMusicStream, "pauseMusicStream", PauseMusicStream)
RL_DEFINE_MUSIC_VOID(rl_resumeMusicStream, "resumeMusicStream", ResumeMusicStream)
RL_DEFINE_MUSIC_FLT(rl_seekMusicStream, "seekMusicStream", SeekMusicStream)
RL_DEFINE_MUSIC_FLT(rl_setMusicVolume, "setMusicVolume", SetMusicVolume)
RL_DEFINE_MUSIC_FLT(rl_setMusicPitch, "setMusicPitch", SetMusicPitch)
RL_DEFINE_MUSIC_FLT(rl_setMusicPan, "setMusicPan", SetMusicPan)

static bool rl_isMusicStreamPlaying(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Music* m = rl_expectMusic(vm, args[0], "isMusicStreamPlaying");
    if (m == NULL) return false;
    *out = zera_valBool(IsMusicStreamPlaying(*m));
    return true;
}

static bool rl_getMusicTimeLength(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Music* m = rl_expectMusic(vm, args[0], "getMusicTimeLength");
    if (m == NULL) return false;
    *out = zera_valFloat((double)GetMusicTimeLength(*m));
    return true;
}

static bool rl_getMusicTimePlayed(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Music* m = rl_expectMusic(vm, args[0], "getMusicTimePlayed");
    if (m == NULL) return false;
    *out = zera_valFloat((double)GetMusicTimePlayed(*m));
    return true;
}

static bool rl_setMusicLooping(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Music* m = rl_expectMusic(vm, args[0], "setMusicLooping");
    bool loop = true;
    if (m == NULL || !rl_expectBool(vm, args[1], "setMusicLooping", &loop)) return false;
    m->looping = loop;
    *out = zera_valNull();
    return true;
}

/* ---- AudioStream ---- */

static bool rl_loadAudioStream(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int sr = 44100, ss = 16, ch = 1;
    if (!rl_expectInt(vm, args[0], "loadAudioStream", &sr) ||
        !rl_expectInt(vm, args[1], "loadAudioStream", &ss) ||
        !rl_expectInt(vm, args[2], "loadAudioStream", &ch)) return false;
    *out = rl_boxAudioStream(vm, LoadAudioStream((unsigned int)sr, (unsigned int)ss, (unsigned int)ch));
    return !ZERA_IS_NULL(*out);
}

RL_DEFINE_VALID(rl_isAudioStreamValid, RL_TAG_AUDIO_STREAM, AudioStream, IsAudioStreamValid(*p))

static bool rl_updateAudioStream(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    AudioStream* s = rl_expectAudioStream(vm, args[0], "updateAudioStream");
    if (s == NULL) return false;
    if (!zera_isArray(args[1])) {
        return zera_raiseError(vm, ZERA_ERR_TYPE, "updateAudioStream() expects an array of samples.");
    }
    int count = zera_arrayLength(args[1]);
    int ch = s->channels > 0 ? (int)s->channels : 1;
    int frameCount = count / ch;
    if (frameCount <= 0) {
        *out = zera_valNull();
        return true;
    }
    if (s->sampleSize == 32) {
        float* pcm = (float*)malloc(sizeof(float) * (size_t)count);
        if (pcm == NULL) return zera_raiseError(vm, ZERA_ERR_RUNTIME, "Out of memory.");
        for (int i = 0; i < count; i++) {
            zeraValue sv = zera_arrayGet(args[1], i);
            pcm[i] = zera_isNumber(sv) ? (float)zera_asNumber(sv) : 0.0f;
        }
        UpdateAudioStream(*s, pcm, frameCount);
        free(pcm);
    } else {
        short* pcm = (short*)malloc(sizeof(short) * (size_t)count);
        if (pcm == NULL) return zera_raiseError(vm, ZERA_ERR_RUNTIME, "Out of memory.");
        for (int i = 0; i < count; i++) {
            zeraValue sv = zera_arrayGet(args[1], i);
            double v = zera_isNumber(sv) ? zera_asNumber(sv) : 0.0;
            if (v >= -1.0 && v <= 1.0 && ZERA_IS_FLOAT(sv)) v *= 32767.0;
            if (v < -32768.0) v = -32768.0;
            if (v > 32767.0) v = 32767.0;
            pcm[i] = (short)v;
        }
        UpdateAudioStream(*s, pcm, frameCount);
        free(pcm);
    }
    *out = zera_valNull();
    return true;
}

static bool rl_unloadAudioStream(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectAudioStream(vm, args[0], "unloadAudioStream") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

#define RL_DEFINE_STREAM_VOID(fnName, apiName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)argc; \
        AudioStream* s = rl_expectAudioStream(vm, args[0], apiName); \
        if (s == NULL) return false; \
        cCall(*s); \
        *out = zera_valNull(); \
        return true; \
    }

#define RL_DEFINE_STREAM_FLT(fnName, apiName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)argc; \
        AudioStream* s = rl_expectAudioStream(vm, args[0], apiName); \
        float v = 0.0f; \
        if (s == NULL || !rl_expectFloat(vm, args[1], apiName, &v)) return false; \
        cCall(*s, v); \
        *out = zera_valNull(); \
        return true; \
    }

RL_DEFINE_STREAM_VOID(rl_playAudioStream, "playAudioStream", PlayAudioStream)
RL_DEFINE_STREAM_VOID(rl_pauseAudioStream, "pauseAudioStream", PauseAudioStream)
RL_DEFINE_STREAM_VOID(rl_resumeAudioStream, "resumeAudioStream", ResumeAudioStream)
RL_DEFINE_STREAM_VOID(rl_stopAudioStream, "stopAudioStream", StopAudioStream)
RL_DEFINE_STREAM_FLT(rl_setAudioStreamVolume, "setAudioStreamVolume", SetAudioStreamVolume)
RL_DEFINE_STREAM_FLT(rl_setAudioStreamPitch, "setAudioStreamPitch", SetAudioStreamPitch)
RL_DEFINE_STREAM_FLT(rl_setAudioStreamPan, "setAudioStreamPan", SetAudioStreamPan)

static bool rl_isAudioStreamProcessed(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    AudioStream* s = rl_expectAudioStream(vm, args[0], "isAudioStreamProcessed");
    if (s == NULL) return false;
    *out = zera_valBool(IsAudioStreamProcessed(*s));
    return true;
}

static bool rl_isAudioStreamPlaying(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    AudioStream* s = rl_expectAudioStream(vm, args[0], "isAudioStreamPlaying");
    if (s == NULL) return false;
    *out = zera_valBool(IsAudioStreamPlaying(*s));
    return true;
}

RL_DEFINE_INT1_VOID(rl_setAudioStreamBufferSizeDefault, "setAudioStreamBufferSizeDefault", SetAudioStreamBufferSizeDefault)

static const zeraModuleEntry rl_audioEntries[] = {
    ZERA_MODULE_FN("initAudioDevice",                  rl_initAudioDevice,                  0),
    ZERA_MODULE_FN("closeAudioDevice",                 rl_closeAudioDevice,                 0),
    ZERA_MODULE_FN("isAudioDeviceReady",               rl_isAudioDeviceReady,               0),
    ZERA_MODULE_FN("setMasterVolume",                  rl_setMasterVolume,                  1),
    ZERA_MODULE_FN("getMasterVolume",                  rl_getMasterVolume,                  0),
    ZERA_MODULE_FN("loadWave",                         rl_loadWave,                         1),
    ZERA_MODULE_FN("isWaveValid",                      rl_isWaveValid,                      1),
    ZERA_MODULE_FN("unloadWave",                       rl_unloadWave,                       1),
    ZERA_MODULE_FN("exportWave",                       rl_exportWave,                       2),
    ZERA_MODULE_FN("waveCopy",                         rl_waveCopy,                         1),
    ZERA_MODULE_FN("waveCrop",                         rl_waveCrop,                         3),
    ZERA_MODULE_FN("waveFormat",                       rl_waveFormat,                       4),
    ZERA_MODULE_FN("waveInfo",                         rl_waveInfo,                         1),
    ZERA_MODULE_FN("loadSound",                        rl_loadSound,                        1),
    ZERA_MODULE_FN("loadSoundFromWave",                rl_loadSoundFromWave,                1),
    ZERA_MODULE_FN("loadSoundAlias",                   rl_loadSoundAlias,                   1),
    ZERA_MODULE_FN("isSoundValid",                     rl_isSoundValid,                     1),
    ZERA_MODULE_FN("unloadSound",                      rl_unloadSound,                      1),
    ZERA_MODULE_FN("playSound",                        rl_playSound,                        1),
    ZERA_MODULE_FN("stopSound",                        rl_stopSound,                        1),
    ZERA_MODULE_FN("pauseSound",                       rl_pauseSound,                       1),
    ZERA_MODULE_FN("resumeSound",                      rl_resumeSound,                      1),
    ZERA_MODULE_FN("isSoundPlaying",                   rl_isSoundPlaying,                   1),
    ZERA_MODULE_FN("setSoundVolume",                   rl_setSoundVolume,                   2),
    ZERA_MODULE_FN("setSoundPitch",                    rl_setSoundPitch,                    2),
    ZERA_MODULE_FN("setSoundPan",                      rl_setSoundPan,                      2),
    ZERA_MODULE_FN("loadMusicStream",                  rl_loadMusicStream,                  1),
    ZERA_MODULE_FN("isMusicValid",                     rl_isMusicValid,                     1),
    ZERA_MODULE_FN("unloadMusicStream",                rl_unloadMusicStream,                1),
    ZERA_MODULE_FN("playMusicStream",                  rl_playMusicStream,                  1),
    ZERA_MODULE_FN("updateMusicStream",                rl_updateMusicStream,                1),
    ZERA_MODULE_FN("stopMusicStream",                  rl_stopMusicStream,                  1),
    ZERA_MODULE_FN("pauseMusicStream",                 rl_pauseMusicStream,                 1),
    ZERA_MODULE_FN("resumeMusicStream",                rl_resumeMusicStream,                1),
    ZERA_MODULE_FN("seekMusicStream",                  rl_seekMusicStream,                  2),
    ZERA_MODULE_FN("isMusicStreamPlaying",             rl_isMusicStreamPlaying,             1),
    ZERA_MODULE_FN("setMusicVolume",                   rl_setMusicVolume,                   2),
    ZERA_MODULE_FN("setMusicPitch",                    rl_setMusicPitch,                    2),
    ZERA_MODULE_FN("setMusicPan",                      rl_setMusicPan,                      2),
    ZERA_MODULE_FN("getMusicTimeLength",               rl_getMusicTimeLength,               1),
    ZERA_MODULE_FN("getMusicTimePlayed",               rl_getMusicTimePlayed,               1),
    ZERA_MODULE_FN("setMusicLooping",                  rl_setMusicLooping,                  2),
    ZERA_MODULE_FN("loadAudioStream",                  rl_loadAudioStream,                  3),
    ZERA_MODULE_FN("isAudioStreamValid",               rl_isAudioStreamValid,               1),
    ZERA_MODULE_FN("updateAudioStream",                rl_updateAudioStream,                2),
    ZERA_MODULE_FN("unloadAudioStream",                rl_unloadAudioStream,                1),
    ZERA_MODULE_FN("playAudioStream",                  rl_playAudioStream,                  1),
    ZERA_MODULE_FN("pauseAudioStream",                 rl_pauseAudioStream,                 1),
    ZERA_MODULE_FN("resumeAudioStream",                rl_resumeAudioStream,                1),
    ZERA_MODULE_FN("stopAudioStream",                  rl_stopAudioStream,                  1),
    ZERA_MODULE_FN("isAudioStreamProcessed",           rl_isAudioStreamProcessed,           1),
    ZERA_MODULE_FN("isAudioStreamPlaying",             rl_isAudioStreamPlaying,             1),
    ZERA_MODULE_FN("setAudioStreamVolume",             rl_setAudioStreamVolume,             2),
    ZERA_MODULE_FN("setAudioStreamPitch",              rl_setAudioStreamPitch,              2),
    ZERA_MODULE_FN("setAudioStreamPan",                rl_setAudioStreamPan,                2),
    ZERA_MODULE_FN("setAudioStreamBufferSizeDefault",  rl_setAudioStreamBufferSizeDefault,  1),
};

bool rl_registerAudio(zeraVM* vm, zeraObjModule* mod) {
    return zera_moduleExportEntries(
        vm, mod, rl_audioEntries, (int)(sizeof(rl_audioEntries) / sizeof(rl_audioEntries[0])));
}
