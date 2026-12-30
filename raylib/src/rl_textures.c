#include "rl_common.h"

/* ---- Image Loading & Generation ---- */

static bool rl_loadImage(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* path = NULL;
    if (!rl_expectStr(vm, args[0], "loadImage", &path)) return false;
    *out = rl_boxImage(vm, LoadImage(path));
    return !ZERA_IS_NULL(*out);
}

static bool rl_loadImageFromTexture(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "loadImageFromTexture");
    if (tex == NULL) return false;
    *out = rl_boxImage(vm, LoadImageFromTexture(*tex));
    return !ZERA_IS_NULL(*out);
}

static bool rl_loadImageFromScreen(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc; (void)args;
    if (!rl_requireWindowReady(vm, "loadImageFromScreen")) return false;
    *out = rl_boxImage(vm, LoadImageFromScreen());
    return !ZERA_IS_NULL(*out);
}

RL_DEFINE_VALID(rl_isImageValid, RL_TAG_IMAGE, Image, IsImageValid(*p))

static bool rl_unloadImage(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectImage(vm, args[0], "unloadImage") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

static bool rl_exportImage(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "exportImage");
    const char* path = NULL;
    if (img == NULL || !rl_expectStr(vm, args[1], "exportImage", &path)) return false;
    *out = zera_valBool(ExportImage(*img, path));
    return true;
}

static bool rl_exportImageAsCode(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "exportImageAsCode");
    const char* path = NULL;
    if (img == NULL || !rl_expectStr(vm, args[1], "exportImageAsCode", &path)) return false;
    *out = zera_valBool(ExportImageAsCode(*img, path));
    return true;
}

static bool rl_genImageColor(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0; Color c;
    if (!rl_expectInt(vm, args[0], "genImageColor", &w) ||
        !rl_expectInt(vm, args[1], "genImageColor", &h) ||
        !rl_expectColor(vm, args[2], "genImageColor", &c)) return false;
    *out = rl_boxImage(vm, GenImageColor(w, h, c));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genImageGradientLinear(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0, dir = 0; Color c1, c2;
    if (!rl_expectInt(vm, args[0], "genImageGradientLinear", &w) ||
        !rl_expectInt(vm, args[1], "genImageGradientLinear", &h) ||
        !rl_expectInt(vm, args[2], "genImageGradientLinear", &dir) ||
        !rl_expectColor(vm, args[3], "genImageGradientLinear", &c1) ||
        !rl_expectColor(vm, args[4], "genImageGradientLinear", &c2)) return false;
    *out = rl_boxImage(vm, GenImageGradientLinear(w, h, dir, c1, c2));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genImageGradientRadial(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0; float density = 0.0f; Color c1, c2;
    if (!rl_expectInt(vm, args[0], "genImageGradientRadial", &w) ||
        !rl_expectInt(vm, args[1], "genImageGradientRadial", &h) ||
        !rl_expectFloat(vm, args[2], "genImageGradientRadial", &density) ||
        !rl_expectColor(vm, args[3], "genImageGradientRadial", &c1) ||
        !rl_expectColor(vm, args[4], "genImageGradientRadial", &c2)) return false;
    *out = rl_boxImage(vm, GenImageGradientRadial(w, h, density, c1, c2));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genImageGradientSquare(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0; float density = 0.0f; Color c1, c2;
    if (!rl_expectInt(vm, args[0], "genImageGradientSquare", &w) ||
        !rl_expectInt(vm, args[1], "genImageGradientSquare", &h) ||
        !rl_expectFloat(vm, args[2], "genImageGradientSquare", &density) ||
        !rl_expectColor(vm, args[3], "genImageGradientSquare", &c1) ||
        !rl_expectColor(vm, args[4], "genImageGradientSquare", &c2)) return false;
    *out = rl_boxImage(vm, GenImageGradientSquare(w, h, density, c1, c2));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genImageChecked(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0, cx = 0, cy = 0; Color c1, c2;
    if (!rl_expectInt(vm, args[0], "genImageChecked", &w) ||
        !rl_expectInt(vm, args[1], "genImageChecked", &h) ||
        !rl_expectInt(vm, args[2], "genImageChecked", &cx) ||
        !rl_expectInt(vm, args[3], "genImageChecked", &cy) ||
        !rl_expectColor(vm, args[4], "genImageChecked", &c1) ||
        !rl_expectColor(vm, args[5], "genImageChecked", &c2)) return false;
    *out = rl_boxImage(vm, GenImageChecked(w, h, cx, cy, c1, c2));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genImageWhiteNoise(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0; float factor = 0.5f;
    if (!rl_expectInt(vm, args[0], "genImageWhiteNoise", &w) ||
        !rl_expectInt(vm, args[1], "genImageWhiteNoise", &h) ||
        !rl_expectFloat(vm, args[2], "genImageWhiteNoise", &factor)) return false;
    *out = rl_boxImage(vm, GenImageWhiteNoise(w, h, factor));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genImagePerlinNoise(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0, ox = 0, oy = 0; float scale = 1.0f;
    if (!rl_expectInt(vm, args[0], "genImagePerlinNoise", &w) ||
        !rl_expectInt(vm, args[1], "genImagePerlinNoise", &h) ||
        !rl_expectInt(vm, args[2], "genImagePerlinNoise", &ox) ||
        !rl_expectInt(vm, args[3], "genImagePerlinNoise", &oy) ||
        !rl_expectFloat(vm, args[4], "genImagePerlinNoise", &scale)) return false;
    *out = rl_boxImage(vm, GenImagePerlinNoise(w, h, ox, oy, scale));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genImageCellular(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0, tileSize = 16;
    if (!rl_expectInt(vm, args[0], "genImageCellular", &w) ||
        !rl_expectInt(vm, args[1], "genImageCellular", &h) ||
        !rl_expectInt(vm, args[2], "genImageCellular", &tileSize)) return false;
    *out = rl_boxImage(vm, GenImageCellular(w, h, tileSize));
    return !ZERA_IS_NULL(*out);
}

static bool rl_genImageText(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0; const char* txt = NULL;
    if (!rl_expectInt(vm, args[0], "genImageText", &w) ||
        !rl_expectInt(vm, args[1], "genImageText", &h) ||
        !rl_expectStr(vm, args[2], "genImageText", &txt)) return false;
    *out = rl_boxImage(vm, GenImageText(w, h, txt));
    return !ZERA_IS_NULL(*out);
}

/* ---- Image Info & Manipulation ---- */

static bool rl_imageWidth(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageWidth");
    if (img == NULL) return false;
    *out = zera_valInt(vm, img->width);
    return true;
}

static bool rl_imageHeight(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageHeight");
    if (img == NULL) return false;
    *out = zera_valInt(vm, img->height);
    return true;
}

static bool rl_imageFormatVal(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageGetFormat");
    if (img == NULL) return false;
    *out = zera_valInt(vm, img->format);
    return true;
}

static bool rl_imageCopy(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageCopy");
    if (img == NULL) return false;
    *out = rl_boxImage(vm, ImageCopy(*img));
    return !ZERA_IS_NULL(*out);
}

static bool rl_imageFromImage(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageFromImage");
    Rectangle rec;
    if (img == NULL || !rl_expectRect(vm, args[1], "imageFromImage", &rec)) return false;
    *out = rl_boxImage(vm, ImageFromImage(*img, rec));
    return !ZERA_IS_NULL(*out);
}

static bool rl_imageFromChannel(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageFromChannel");
    int ch = 0;
    if (img == NULL || !rl_expectInt(vm, args[1], "imageFromChannel", &ch)) return false;
    *out = rl_boxImage(vm, ImageFromChannel(*img, ch));
    return !ZERA_IS_NULL(*out);
}

static bool rl_imageText(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* txt = NULL; int size = 0; Color c;
    if (!rl_expectStr(vm, args[0], "imageText", &txt) ||
        !rl_expectInt(vm, args[1], "imageText", &size) ||
        !rl_expectColor(vm, args[2], "imageText", &c) ||
        !rl_requireWindowReady(vm, "imageText")) return false;
    *out = rl_boxImage(vm, ImageText(txt, size, c));
    return !ZERA_IS_NULL(*out);
}

static bool rl_imageTextEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    rlFontBox* fb = rl_expectFontBox(vm, args[0], "imageTextEx");
    const char* txt = NULL; float size = 0, spacing = 0; Color tint;
    if (fb == NULL ||
        !rl_expectStr(vm, args[1], "imageTextEx", &txt) ||
        !rl_expectFloat(vm, args[2], "imageTextEx", &size) ||
        !rl_expectFloat(vm, args[3], "imageTextEx", &spacing) ||
        !rl_expectColor(vm, args[4], "imageTextEx", &tint)) return false;
    *out = rl_boxImage(vm, ImageTextEx(fb->font, txt, size, spacing, tint));
    return !ZERA_IS_NULL(*out);
}

#define RL_DEFINE_IMG_VOID0(fnName, apiName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)argc; \
        Image* img = rl_expectImage(vm, args[0], apiName); \
        if (img == NULL) return false; \
        cCall(img); \
        *out = zera_valNull(); \
        return true; \
    }

#define RL_DEFINE_IMG_INT1(fnName, apiName, cCall) \
    static bool fnName(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) { \
        (void)argc; \
        Image* img = rl_expectImage(vm, args[0], apiName); \
        int v = 0; \
        if (img == NULL || !rl_expectInt(vm, args[1], apiName, &v)) return false; \
        cCall(img, v); \
        *out = zera_valNull(); \
        return true; \
    }

RL_DEFINE_IMG_VOID0(rl_imageAlphaPremultiply, "imageAlphaPremultiply", ImageAlphaPremultiply)
RL_DEFINE_IMG_VOID0(rl_imageMipmaps, "imageMipmaps", ImageMipmaps)
RL_DEFINE_IMG_VOID0(rl_imageFlipVertical, "imageFlipVertical", ImageFlipVertical)
RL_DEFINE_IMG_VOID0(rl_imageFlipHorizontal, "imageFlipHorizontal", ImageFlipHorizontal)
RL_DEFINE_IMG_VOID0(rl_imageRotateCW, "imageRotateCW", ImageRotateCW)
RL_DEFINE_IMG_VOID0(rl_imageRotateCCW, "imageRotateCCW", ImageRotateCCW)
RL_DEFINE_IMG_VOID0(rl_imageColorInvert, "imageColorInvert", ImageColorInvert)
RL_DEFINE_IMG_VOID0(rl_imageColorGrayscale, "imageColorGrayscale", ImageColorGrayscale)

RL_DEFINE_IMG_INT1(rl_imageFormat, "imageFormat", ImageFormat)
RL_DEFINE_IMG_INT1(rl_imageBlurGaussian, "imageBlurGaussian", ImageBlurGaussian)
RL_DEFINE_IMG_INT1(rl_imageRotate, "imageRotate", ImageRotate)
RL_DEFINE_IMG_INT1(rl_imageColorBrightness, "imageColorBrightness", ImageColorBrightness)

static bool rl_imageCrop(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageCrop");
    Rectangle rec;
    if (img == NULL || !rl_expectRect(vm, args[1], "imageCrop", &rec)) return false;
    ImageCrop(img, rec);
    *out = zera_valNull();
    return true;
}

static bool rl_imageResize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageResize");
    int w = 0, h = 0;
    if (img == NULL ||
        !rl_expectInt(vm, args[1], "imageResize", &w) ||
        !rl_expectInt(vm, args[2], "imageResize", &h)) return false;
    ImageResize(img, w, h);
    *out = zera_valNull();
    return true;
}

static bool rl_imageResizeNN(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageResizeNN");
    int w = 0, h = 0;
    if (img == NULL ||
        !rl_expectInt(vm, args[1], "imageResizeNN", &w) ||
        !rl_expectInt(vm, args[2], "imageResizeNN", &h)) return false;
    ImageResizeNN(img, w, h);
    *out = zera_valNull();
    return true;
}

static bool rl_imageColorTint(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageColorTint");
    Color c;
    if (img == NULL || !rl_expectColor(vm, args[1], "imageColorTint", &c)) return false;
    ImageColorTint(img, c);
    *out = zera_valNull();
    return true;
}

static bool rl_imageColorContrast(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageColorContrast");
    float contrast = 0.0f;
    if (img == NULL || !rl_expectFloat(vm, args[1], "imageColorContrast", &contrast)) return false;
    ImageColorContrast(img, contrast);
    *out = zera_valNull();
    return true;
}

static bool rl_imageColorReplace(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageColorReplace");
    Color c, rep;
    if (img == NULL ||
        !rl_expectColor(vm, args[1], "imageColorReplace", &c) ||
        !rl_expectColor(vm, args[2], "imageColorReplace", &rep)) return false;
    ImageColorReplace(img, c, rep);
    *out = zera_valNull();
    return true;
}

static bool rl_getImageColor(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "getImageColor");
    int x = 0, y = 0;
    if (img == NULL ||
        !rl_expectInt(vm, args[1], "getImageColor", &x) ||
        !rl_expectInt(vm, args[2], "getImageColor", &y)) return false;
    *out = rl_makeColor(vm, GetImageColor(*img, x, y));
    return true;
}

/* ---- Image Software Drawing ---- */

static bool rl_imageClearBackground(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageClearBackground");
    Color c;
    if (img == NULL || !rl_expectColor(vm, args[1], "imageClearBackground", &c)) return false;
    ImageClearBackground(img, c);
    *out = zera_valNull();
    return true;
}

static bool rl_imageDrawPixel(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageDrawPixel");
    int x = 0, y = 0; Color c;
    if (img == NULL ||
        !rl_expectInt(vm, args[1], "imageDrawPixel", &x) ||
        !rl_expectInt(vm, args[2], "imageDrawPixel", &y) ||
        !rl_expectColor(vm, args[3], "imageDrawPixel", &c)) return false;
    ImageDrawPixel(img, x, y, c);
    *out = zera_valNull();
    return true;
}

static bool rl_imageDrawLine(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageDrawLine");
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0; Color c;
    if (img == NULL ||
        !rl_expectInt(vm, args[1], "imageDrawLine", &x1) ||
        !rl_expectInt(vm, args[2], "imageDrawLine", &y1) ||
        !rl_expectInt(vm, args[3], "imageDrawLine", &x2) ||
        !rl_expectInt(vm, args[4], "imageDrawLine", &y2) ||
        !rl_expectColor(vm, args[5], "imageDrawLine", &c)) return false;
    ImageDrawLine(img, x1, y1, x2, y2, c);
    *out = zera_valNull();
    return true;
}

static bool rl_imageDrawCircle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageDrawCircle");
    int cx = 0, cy = 0, r = 0; Color c;
    if (img == NULL ||
        !rl_expectInt(vm, args[1], "imageDrawCircle", &cx) ||
        !rl_expectInt(vm, args[2], "imageDrawCircle", &cy) ||
        !rl_expectInt(vm, args[3], "imageDrawCircle", &r) ||
        !rl_expectColor(vm, args[4], "imageDrawCircle", &c)) return false;
    ImageDrawCircle(img, cx, cy, r, c);
    *out = zera_valNull();
    return true;
}

static bool rl_imageDrawRectangle(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "imageDrawRectangle");
    int x = 0, y = 0, w = 0, h = 0; Color c;
    if (img == NULL ||
        !rl_expectInt(vm, args[1], "imageDrawRectangle", &x) ||
        !rl_expectInt(vm, args[2], "imageDrawRectangle", &y) ||
        !rl_expectInt(vm, args[3], "imageDrawRectangle", &w) ||
        !rl_expectInt(vm, args[4], "imageDrawRectangle", &h) ||
        !rl_expectColor(vm, args[5], "imageDrawRectangle", &c)) return false;
    ImageDrawRectangle(img, x, y, w, h, c);
    *out = zera_valNull();
    return true;
}

static bool rl_imageDraw(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* dst = rl_expectImage(vm, args[0], "imageDraw");
    Image* src = rl_expectImage(vm, args[1], "imageDraw");
    Rectangle srcRec, dstRec; Color tint;
    if (dst == NULL || src == NULL ||
        !rl_expectRect(vm, args[2], "imageDraw", &srcRec) ||
        !rl_expectRect(vm, args[3], "imageDraw", &dstRec) ||
        !rl_expectColor(vm, args[4], "imageDraw", &tint)) return false;
    ImageDraw(dst, *src, srcRec, dstRec, tint);
    *out = zera_valNull();
    return true;
}

static bool rl_imageDrawText(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* dst = rl_expectImage(vm, args[0], "imageDrawText");
    const char* txt = NULL; int x = 0, y = 0, size = 0; Color c;
    if (dst == NULL ||
        !rl_expectStr(vm, args[1], "imageDrawText", &txt) ||
        !rl_expectInt(vm, args[2], "imageDrawText", &x) ||
        !rl_expectInt(vm, args[3], "imageDrawText", &y) ||
        !rl_expectInt(vm, args[4], "imageDrawText", &size) ||
        !rl_expectColor(vm, args[5], "imageDrawText", &c) ||
        !rl_requireWindowReady(vm, "imageDrawText")) return false;
    ImageDrawText(dst, txt, x, y, size, c);
    *out = zera_valNull();
    return true;
}

/* ---- Textures & RenderTextures ---- */

static bool rl_loadTexture(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    const char* path = NULL;
    if (!rl_expectStr(vm, args[0], "loadTexture", &path) ||
        !rl_requireWindowReady(vm, "loadTexture")) return false;
    *out = rl_boxTexture(vm, LoadTexture(path));
    return !ZERA_IS_NULL(*out);
}

static bool rl_loadTextureFromImage(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "loadTextureFromImage");
    if (img == NULL || !rl_requireWindowReady(vm, "loadTextureFromImage")) return false;
    *out = rl_boxTexture(vm, LoadTextureFromImage(*img));
    return !ZERA_IS_NULL(*out);
}

static bool rl_loadTextureCubemap(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Image* img = rl_expectImage(vm, args[0], "loadTextureCubemap");
    int layout = 0;
    if (img == NULL || !rl_expectInt(vm, args[1], "loadTextureCubemap", &layout) ||
        !rl_requireWindowReady(vm, "loadTextureCubemap")) return false;
    *out = rl_boxTexture(vm, LoadTextureCubemap(*img, layout));
    return !ZERA_IS_NULL(*out);
}

static bool rl_loadRenderTexture(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0;
    if (!rl_expectInt(vm, args[0], "loadRenderTexture", &w) ||
        !rl_expectInt(vm, args[1], "loadRenderTexture", &h) ||
        !rl_requireWindowReady(vm, "loadRenderTexture")) return false;
    *out = rl_boxRenderTexture(vm, LoadRenderTexture(w, h));
    return !ZERA_IS_NULL(*out);
}

RL_DEFINE_VALID(rl_isTextureValid, RL_TAG_TEXTURE, Texture2D, IsTextureValid(*p))

static bool rl_unloadTexture(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectTexture(vm, args[0], "unloadTexture") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

RL_DEFINE_VALID(rl_isRenderTextureValid, RL_TAG_RENDERTEX, RenderTexture2D, IsRenderTextureValid(*p))

static bool rl_unloadRenderTexture(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (rl_expectRenderTexture(vm, args[0], "unloadRenderTexture") == NULL) return false;
    zera_closeHandleValue(vm, args[0]);
    *out = zera_valNull();
    return true;
}

static bool rl_renderTextureTexture(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    RenderTexture2D* rt = rl_expectRenderTexture(vm, args[0], "renderTextureTexture");
    if (rt == NULL) return false;
    /* Non-owning view? Wrapping copy with id=0? Actually RenderTexture owns its attachment;
     * expose drawing via drawRenderTexture or return width/height + draw support safely! */
    *out = zera_valInt(vm, (int64_t)rt->texture.id);
    return true;
}

static bool rl_textureWidth(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "textureWidth");
    if (tex == NULL) return false;
    *out = zera_valInt(vm, tex->width);
    return true;
}

static bool rl_textureHeight(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "textureHeight");
    if (tex == NULL) return false;
    *out = zera_valInt(vm, tex->height);
    return true;
}

static bool rl_genTextureMipmaps(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "genTextureMipmaps");
    if (tex == NULL) return false;
    GenTextureMipmaps(tex);
    *out = zera_valNull();
    return true;
}

static bool rl_setTextureFilter(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "setTextureFilter");
    int filter = 0;
    if (tex == NULL || !rl_expectInt(vm, args[1], "setTextureFilter", &filter)) return false;
    SetTextureFilter(*tex, filter);
    *out = zera_valNull();
    return true;
}

static bool rl_setTextureWrap(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "setTextureWrap");
    int wrap = 0;
    if (tex == NULL || !rl_expectInt(vm, args[1], "setTextureWrap", &wrap)) return false;
    SetTextureWrap(*tex, wrap);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTexture(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "drawTexture");
    int x = 0, y = 0; Color tint;
    if (tex == NULL ||
        !rl_expectInt(vm, args[1], "drawTexture", &x) ||
        !rl_expectInt(vm, args[2], "drawTexture", &y) ||
        !rl_expectColor(vm, args[3], "drawTexture", &tint)) return false;
    DrawTexture(*tex, x, y, tint);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTextureV(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "drawTextureV");
    Vector2 pos; Color tint;
    if (tex == NULL ||
        !rl_expectVec2(vm, args[1], "drawTextureV", &pos) ||
        !rl_expectColor(vm, args[2], "drawTextureV", &tint)) return false;
    DrawTextureV(*tex, pos, tint);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTextureEx(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "drawTextureEx");
    Vector2 pos; float rot = 0.0f, scale = 1.0f; Color tint;
    if (tex == NULL ||
        !rl_expectVec2(vm, args[1], "drawTextureEx", &pos) ||
        !rl_expectFloat(vm, args[2], "drawTextureEx", &rot) ||
        !rl_expectFloat(vm, args[3], "drawTextureEx", &scale) ||
        !rl_expectColor(vm, args[4], "drawTextureEx", &tint)) return false;
    DrawTextureEx(*tex, pos, rot, scale, tint);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTextureRec(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "drawTextureRec");
    Rectangle src; Vector2 pos; Color tint;
    if (tex == NULL ||
        !rl_expectRect(vm, args[1], "drawTextureRec", &src) ||
        !rl_expectVec2(vm, args[2], "drawTextureRec", &pos) ||
        !rl_expectColor(vm, args[3], "drawTextureRec", &tint)) return false;
    DrawTextureRec(*tex, src, pos, tint);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTexturePro(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "drawTexturePro");
    Rectangle src, dst; Vector2 org; float rot = 0.0f; Color tint;
    if (tex == NULL ||
        !rl_expectRect(vm, args[1], "drawTexturePro", &src) ||
        !rl_expectRect(vm, args[2], "drawTexturePro", &dst) ||
        !rl_expectVec2(vm, args[3], "drawTexturePro", &org) ||
        !rl_expectFloat(vm, args[4], "drawTexturePro", &rot) ||
        !rl_expectColor(vm, args[5], "drawTexturePro", &tint)) return false;
    DrawTexturePro(*tex, src, dst, org, rot, tint);
    *out = zera_valNull();
    return true;
}

static bool rl_drawTextureNPatch(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Texture2D* tex = rl_expectTexture(vm, args[0], "drawTextureNPatch");
    NPatchInfo np; Rectangle dst; Vector2 org; float rot = 0.0f; Color tint;
    if (tex == NULL ||
        !rl_expectNPatch(vm, args[1], "drawTextureNPatch", &np) ||
        !rl_expectRect(vm, args[2], "drawTextureNPatch", &dst) ||
        !rl_expectVec2(vm, args[3], "drawTextureNPatch", &org) ||
        !rl_expectFloat(vm, args[4], "drawTextureNPatch", &rot) ||
        !rl_expectColor(vm, args[5], "drawTextureNPatch", &tint)) return false;
    DrawTextureNPatch(*tex, np, dst, org, rot, tint);
    *out = zera_valNull();
    return true;
}

static bool rl_drawRenderTextureRec(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    RenderTexture2D* rt = rl_expectRenderTexture(vm, args[0], "drawRenderTextureRec");
    Rectangle src; Vector2 pos; Color tint;
    if (rt == NULL ||
        !rl_expectRect(vm, args[1], "drawRenderTextureRec", &src) ||
        !rl_expectVec2(vm, args[2], "drawRenderTextureRec", &pos) ||
        !rl_expectColor(vm, args[3], "drawRenderTextureRec", &tint)) return false;
    DrawTextureRec(rt->texture, src, pos, tint);
    *out = zera_valNull();
    return true;
}

/* ---- Color Functions ---- */

static bool rl_colorIsEqual(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Color c1, c2;
    if (!rl_expectColor(vm, args[0], "colorIsEqual", &c1) ||
        !rl_expectColor(vm, args[1], "colorIsEqual", &c2)) return false;
    *out = zera_valBool(ColorIsEqual(c1, c2));
    return true;
}

static bool rl_fade(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Color c; float a = 1.0f;
    if (!rl_expectColor(vm, args[0], "fade", &c) ||
        !rl_expectFloat(vm, args[1], "fade", &a)) return false;
    *out = rl_makeColor(vm, Fade(c, a));
    return true;
}

static bool rl_colorToInt(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Color c;
    if (!rl_expectColor(vm, args[0], "colorToInt", &c)) return false;
    *out = zera_valInt(vm, (int64_t)(unsigned int)ColorToInt(c));
    return true;
}

static bool rl_colorNormalize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Color c;
    if (!rl_expectColor(vm, args[0], "colorNormalize", &c)) return false;
    *out = rl_makeVec4(vm, ColorNormalize(c));
    return true;
}

static bool rl_colorFromNormalized(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Vector4 v;
    if (!rl_expectVec4(vm, args[0], "colorFromNormalized", &v)) return false;
    *out = rl_makeColor(vm, ColorFromNormalized(v));
    return true;
}

static bool rl_colorToHSV(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Color c;
    if (!rl_expectColor(vm, args[0], "colorToHSV", &c)) return false;
    *out = rl_makeVec3(vm, ColorToHSV(c));
    return true;
}

static bool rl_colorFromHSV(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    float h = 0, s = 0, v = 0;
    if (!rl_expectFloat(vm, args[0], "colorFromHSV", &h) ||
        !rl_expectFloat(vm, args[1], "colorFromHSV", &s) ||
        !rl_expectFloat(vm, args[2], "colorFromHSV", &v)) return false;
    *out = rl_makeColor(vm, ColorFromHSV(h, s, v));
    return true;
}

static bool rl_colorTint(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Color c, t;
    if (!rl_expectColor(vm, args[0], "colorTint", &c) ||
        !rl_expectColor(vm, args[1], "colorTint", &t)) return false;
    *out = rl_makeColor(vm, ColorTint(c, t));
    return true;
}

static bool rl_colorBrightness(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Color c; float f = 0.0f;
    if (!rl_expectColor(vm, args[0], "colorBrightness", &c) ||
        !rl_expectFloat(vm, args[1], "colorBrightness", &f)) return false;
    *out = rl_makeColor(vm, ColorBrightness(c, f));
    return true;
}

static bool rl_colorContrast(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Color c; float f = 0.0f;
    if (!rl_expectColor(vm, args[0], "colorContrast", &c) ||
        !rl_expectFloat(vm, args[1], "colorContrast", &f)) return false;
    *out = rl_makeColor(vm, ColorContrast(c, f));
    return true;
}

static bool rl_colorAlpha(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Color c; float a = 1.0f;
    if (!rl_expectColor(vm, args[0], "colorAlpha", &c) ||
        !rl_expectFloat(vm, args[1], "colorAlpha", &a)) return false;
    *out = rl_makeColor(vm, ColorAlpha(c, a));
    return true;
}

static bool rl_colorAlphaBlend(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Color dst, src, tint;
    if (!rl_expectColor(vm, args[0], "colorAlphaBlend", &dst) ||
        !rl_expectColor(vm, args[1], "colorAlphaBlend", &src) ||
        !rl_expectColor(vm, args[2], "colorAlphaBlend", &tint)) return false;
    *out = rl_makeColor(vm, ColorAlphaBlend(dst, src, tint));
    return true;
}

static bool rl_colorLerp(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    Color c1, c2; float t = 0.0f;
    if (!rl_expectColor(vm, args[0], "colorLerp", &c1) ||
        !rl_expectColor(vm, args[1], "colorLerp", &c2) ||
        !rl_expectFloat(vm, args[2], "colorLerp", &t)) return false;
    *out = rl_makeColor(vm, ColorLerp(c1, c2, t));
    return true;
}

static bool rl_getColor(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    double d = 0.0;
    if (!rl_expectNum(vm, args[0], "getColor", &d)) return false;
    *out = rl_makeColor(vm, GetColor((unsigned int)d));
    return true;
}

static bool rl_getPixelDataSize(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    int w = 0, h = 0, fmt = 0;
    if (!rl_expectInt(vm, args[0], "getPixelDataSize", &w) ||
        !rl_expectInt(vm, args[1], "getPixelDataSize", &h) ||
        !rl_expectInt(vm, args[2], "getPixelDataSize", &fmt)) return false;
    *out = zera_valInt(vm, GetPixelDataSize(w, h, fmt));
    return true;
}

static const zeraModuleEntry rl_texturesEntries[] = {
    ZERA_MODULE_FN("loadImage",              rl_loadImage,              1),
    ZERA_MODULE_FN("loadImageFromTexture",   rl_loadImageFromTexture,   1),
    ZERA_MODULE_FN("loadImageFromScreen",    rl_loadImageFromScreen,    0),
    ZERA_MODULE_FN("isImageValid",           rl_isImageValid,           1),
    ZERA_MODULE_FN("unloadImage",            rl_unloadImage,            1),
    ZERA_MODULE_FN("exportImage",            rl_exportImage,            2),
    ZERA_MODULE_FN("exportImageAsCode",      rl_exportImageAsCode,      2),
    ZERA_MODULE_FN("genImageColor",          rl_genImageColor,          3),
    ZERA_MODULE_FN("genImageGradientLinear", rl_genImageGradientLinear, 5),
    ZERA_MODULE_FN("genImageGradientRadial", rl_genImageGradientRadial, 5),
    ZERA_MODULE_FN("genImageGradientSquare", rl_genImageGradientSquare, 5),
    ZERA_MODULE_FN("genImageChecked",        rl_genImageChecked,        6),
    ZERA_MODULE_FN("genImageWhiteNoise",     rl_genImageWhiteNoise,     3),
    ZERA_MODULE_FN("genImagePerlinNoise",    rl_genImagePerlinNoise,    5),
    ZERA_MODULE_FN("genImageCellular",       rl_genImageCellular,       3),
    ZERA_MODULE_FN("genImageText",           rl_genImageText,           3),
    ZERA_MODULE_FN("imageWidth",             rl_imageWidth,             1),
    ZERA_MODULE_FN("imageHeight",            rl_imageHeight,            1),
    ZERA_MODULE_FN("imageGetFormat",         rl_imageFormatVal,         1),
    ZERA_MODULE_FN("imageCopy",              rl_imageCopy,              1),
    ZERA_MODULE_FN("imageFromImage",         rl_imageFromImage,         2),
    ZERA_MODULE_FN("imageFromChannel",       rl_imageFromChannel,       2),
    ZERA_MODULE_FN("imageText",              rl_imageText,              3),
    ZERA_MODULE_FN("imageTextEx",            rl_imageTextEx,            5),
    ZERA_MODULE_FN("imageFormat",            rl_imageFormat,            2),
    ZERA_MODULE_FN("imageCrop",              rl_imageCrop,              2),
    ZERA_MODULE_FN("imageAlphaPremultiply",  rl_imageAlphaPremultiply,  1),
    ZERA_MODULE_FN("imageBlurGaussian",      rl_imageBlurGaussian,      2),
    ZERA_MODULE_FN("imageResize",            rl_imageResize,            3),
    ZERA_MODULE_FN("imageResizeNN",          rl_imageResizeNN,          3),
    ZERA_MODULE_FN("imageMipmaps",           rl_imageMipmaps,           1),
    ZERA_MODULE_FN("imageFlipVertical",      rl_imageFlipVertical,      1),
    ZERA_MODULE_FN("imageFlipHorizontal",    rl_imageFlipHorizontal,    1),
    ZERA_MODULE_FN("imageRotate",            rl_imageRotate,            2),
    ZERA_MODULE_FN("imageRotateCW",          rl_imageRotateCW,          1),
    ZERA_MODULE_FN("imageRotateCCW",         rl_imageRotateCCW,         1),
    ZERA_MODULE_FN("imageColorTint",         rl_imageColorTint,         2),
    ZERA_MODULE_FN("imageColorInvert",       rl_imageColorInvert,       1),
    ZERA_MODULE_FN("imageColorGrayscale",    rl_imageColorGrayscale,    1),
    ZERA_MODULE_FN("imageColorContrast",     rl_imageColorContrast,     2),
    ZERA_MODULE_FN("imageColorBrightness",   rl_imageColorBrightness,   2),
    ZERA_MODULE_FN("imageColorReplace",      rl_imageColorReplace,      3),
    ZERA_MODULE_FN("getImageColor",          rl_getImageColor,          3),
    ZERA_MODULE_FN("imageClearBackground",   rl_imageClearBackground,   2),
    ZERA_MODULE_FN("imageDrawPixel",         rl_imageDrawPixel,         4),
    ZERA_MODULE_FN("imageDrawLine",          rl_imageDrawLine,          6),
    ZERA_MODULE_FN("imageDrawCircle",        rl_imageDrawCircle,        5),
    ZERA_MODULE_FN("imageDrawRectangle",     rl_imageDrawRectangle,     6),
    ZERA_MODULE_FN("imageDraw",              rl_imageDraw,              5),
    ZERA_MODULE_FN("imageDrawText",          rl_imageDrawText,          6),
    ZERA_MODULE_FN("loadTexture",            rl_loadTexture,            1),
    ZERA_MODULE_FN("loadTextureFromImage",   rl_loadTextureFromImage,   1),
    ZERA_MODULE_FN("loadTextureCubemap",     rl_loadTextureCubemap,     2),
    ZERA_MODULE_FN("loadRenderTexture",      rl_loadRenderTexture,      2),
    ZERA_MODULE_FN("isTextureValid",         rl_isTextureValid,         1),
    ZERA_MODULE_FN("unloadTexture",          rl_unloadTexture,          1),
    ZERA_MODULE_FN("isRenderTextureValid",   rl_isRenderTextureValid,   1),
    ZERA_MODULE_FN("unloadRenderTexture",    rl_unloadRenderTexture,    1),
    ZERA_MODULE_FN("renderTextureTextureId", rl_renderTextureTexture,   1),
    ZERA_MODULE_FN("textureWidth",           rl_textureWidth,           1),
    ZERA_MODULE_FN("textureHeight",          rl_textureHeight,          1),
    ZERA_MODULE_FN("genTextureMipmaps",      rl_genTextureMipmaps,      1),
    ZERA_MODULE_FN("setTextureFilter",       rl_setTextureFilter,       2),
    ZERA_MODULE_FN("setTextureWrap",         rl_setTextureWrap,         2),
    ZERA_MODULE_FN("drawTexture",            rl_drawTexture,            4),
    ZERA_MODULE_FN("drawTextureV",           rl_drawTextureV,           3),
    ZERA_MODULE_FN("drawTextureEx",          rl_drawTextureEx,          5),
    ZERA_MODULE_FN("drawTextureRec",         rl_drawTextureRec,         4),
    ZERA_MODULE_FN("drawTexturePro",         rl_drawTexturePro,         6),
    ZERA_MODULE_FN("drawTextureNPatch",      rl_drawTextureNPatch,      6),
    ZERA_MODULE_FN("drawRenderTextureRec",   rl_drawRenderTextureRec,   4),
    ZERA_MODULE_FN("colorIsEqual",           rl_colorIsEqual,           2),
    ZERA_MODULE_FN("fade",                   rl_fade,                   2),
    ZERA_MODULE_FN("colorToInt",             rl_colorToInt,             1),
    ZERA_MODULE_FN("colorNormalize",         rl_colorNormalize,         1),
    ZERA_MODULE_FN("colorFromNormalized",    rl_colorFromNormalized,    1),
    ZERA_MODULE_FN("colorToHSV",             rl_colorToHSV,             1),
    ZERA_MODULE_FN("colorFromHSV",           rl_colorFromHSV,           3),
    ZERA_MODULE_FN("colorTint",              rl_colorTint,              2),
    ZERA_MODULE_FN("colorBrightness",        rl_colorBrightness,        2),
    ZERA_MODULE_FN("colorContrast",          rl_colorContrast,          2),
    ZERA_MODULE_FN("colorAlpha",             rl_colorAlpha,             2),
    ZERA_MODULE_FN("colorAlphaBlend",        rl_colorAlphaBlend,        3),
    ZERA_MODULE_FN("colorLerp",              rl_colorLerp,              3),
    ZERA_MODULE_FN("getColor",               rl_getColor,               1),
    ZERA_MODULE_FN("getPixelDataSize",       rl_getPixelDataSize,       3),
};

bool rl_registerTextures(zeraVM* vm, zeraObjModule* mod) {
    return zera_moduleExportEntries(
        vm, mod, rl_texturesEntries, (int)(sizeof(rl_texturesEntries) / sizeof(rl_texturesEntries[0])));
}
