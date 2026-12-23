#ifndef PORT_CITRO2D_H
#define PORT_CITRO2D_H

#include <3ds.h>
#include <math.h>

typedef enum { GPU_NEAREST, GPU_LINEAR } GPU_TEXTURE_FILTER_PARAM;
typedef enum { GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_BORDER, GPU_REPEAT } GPU_TEXTURE_WRAP_PARAM;
typedef enum { GPU_ALWAYS, GPU_GEQUAL } GPU_TESTFUNC;
typedef enum {
	GPU_WRITE_RED = 1, GPU_WRITE_GREEN = 2, GPU_WRITE_BLUE = 4, GPU_WRITE_ALPHA = 8,
	GPU_WRITE_DEPTH = 16, GPU_WRITE_COLOR = 15, GPU_WRITE_ALL = 31,
} GPU_WRITEMASK;
typedef enum { GPU_BLEND_ADD } GPU_BLENDEQUATION;
typedef enum {
	GPU_ZERO, GPU_ONE, GPU_SRC_COLOR, GPU_ONE_MINUS_SRC_COLOR, GPU_DST_COLOR, GPU_ONE_MINUS_DST_COLOR,
	GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_DST_ALPHA, GPU_ONE_MINUS_DST_ALPHA,
} GPU_BLENDFACTOR;

typedef struct {
	u32 id;
	u16 width, height;
} C3D_Tex;

typedef union {
	struct { float w, z, y, x; };
	float c[4];
} C3D_FVec;
typedef union {
	C3D_FVec r[4];
	float m[16];
} C3D_Mtx;
void Mtx_Identity(C3D_Mtx *out);
void Mtx_Multiply(C3D_Mtx *out, const C3D_Mtx *a, const C3D_Mtx *b);

typedef struct C3D_RenderTarget C3D_RenderTarget;
enum { C3D_FRAME_SYNCDRAW = 1 };
#define C3D_DEFAULT_CMDBUF_SIZE 0x40000
bool C3D_Init(size_t size);
void C3D_Fini(void);
bool C3D_FrameBegin(u8 flags);
void C3D_FrameEnd(u8 flags);
float C3D_GetDrawingTime(void);
float C3D_GetProcessingTime(void);
void C3D_DepthTest(bool enable, GPU_TESTFUNC function, int mask);
void C3D_AlphaBlend(GPU_BLENDEQUATION colorEq, GPU_BLENDEQUATION alphaEq, GPU_BLENDFACTOR srcClr, GPU_BLENDFACTOR dstClr, GPU_BLENDFACTOR srcAlpha, GPU_BLENDFACTOR dstAlpha);
void C3D_TexSetFilter(C3D_Tex *tex, GPU_TEXTURE_FILTER_PARAM mag, GPU_TEXTURE_FILTER_PARAM min);
void C3D_TexSetWrap(C3D_Tex *tex, GPU_TEXTURE_WRAP_PARAM s, GPU_TEXTURE_WRAP_PARAM t);

typedef struct {
	u16 width, height;
	float left, top, right, bottom;
} Tex3DS_SubTexture;

typedef struct {
	C3D_Tex *tex;
	const Tex3DS_SubTexture *subtex;
} C2D_Image;
typedef struct {
	struct { float x, y, w, h; } pos;
	struct { float x, y; } center;
	float depth, angle;
} C2D_DrawParams;
typedef struct {
	u32 color;
	float blend;
} C2D_Tint;
typedef enum { C2D_TopLeft, C2D_TopRight, C2D_BotLeft, C2D_BotRight } C2D_Corner;
typedef struct { C2D_Tint corners[4]; } C2D_ImageTint;
typedef enum { C2D_TintSolid, C2D_TintMult, C2D_TintLuma } C2D_TintMode;

typedef struct C2D_SpriteSheet_s *C2D_SpriteSheet;
typedef struct C2D_TextBuf_s *C2D_TextBuf;
typedef struct C2D_Font_s *C2D_Font;
typedef struct {
	C2D_TextBuf buf;
	size_t begin, end;
	float width;
	u32 lines, words;
	C2D_Font font;
} C2D_Text;
enum {
	C2D_AtBaseline = BIT(0), C2D_WithColor = BIT(1),
	C2D_AlignLeft = 0 << 2, C2D_AlignRight = 1 << 2, C2D_AlignCenter = 2 << 2, C2D_AlignJustified = 3 << 2,
	C2D_AlignMask = 3 << 2, C2D_WordWrap = BIT(4),
};

#define C2D_DEFAULT_MAX_OBJECTS 4096

static inline u32 C2D_Color32(u8 r, u8 g, u8 b, u8 a)
{
	return r | (g << 8) | (b << 16) | ((u32)a << 24);
}

static inline u8 C2D_FloatToU8(float x)
{
	return (u8)(255.0f * (x < 0 ? 0 : x > 1 ? 1 : x) + 0.5f);
}

static inline u32 C2D_Color32f(float r, float g, float b, float a)
{
	return C2D_Color32(C2D_FloatToU8(r), C2D_FloatToU8(g), C2D_FloatToU8(b), C2D_FloatToU8(a));
}

static inline void C2D_PlainImageTint(C2D_ImageTint *tint, u32 color, float blend)
{
	for (int i = 0; i < 4; i++) {
		tint->corners[i].color = color;
		tint->corners[i].blend = blend;
	}
}

static inline void C2D_AlphaImageTint(C2D_ImageTint *tint, float alpha)
{
	C2D_PlainImageTint(tint, C2D_Color32f(0, 0, 0, alpha), 0);
}

bool C2D_Init(size_t maxObjects);
void C2D_Fini(void);
void C2D_Prepare(void);
void C2D_Flush(void);
C3D_RenderTarget *C2D_CreateScreenTarget(gfxScreen_t screen, gfx3dSide_t side);
void C2D_TargetClear(C3D_RenderTarget *target, u32 color);
void C2D_SceneBegin(C3D_RenderTarget *target);
void C2D_ViewReset(void);
void C2D_ViewSave(C3D_Mtx *matrix);
void C2D_ViewRestore(const C3D_Mtx *matrix);
void C2D_ViewTranslate(float x, float y);
void C2D_ViewRotate(float radians);
void C2D_ViewScale(float x, float y);
bool C2D_SetTintMode(C2D_TintMode mode);

bool C2D_DrawImage(C2D_Image img, const C2D_DrawParams *params, const C2D_ImageTint *tint);
bool C2D_DrawTriangle(float x0, float y0, u32 clr0, float x1, float y1, u32 clr1, float x2, float y2, u32 clr2, float depth);
bool C2D_DrawLine(float x0, float y0, u32 clr0, float x1, float y1, u32 clr1, float thickness, float depth);
bool C2D_DrawRectangle(float x, float y, float z, float w, float h, u32 clr0, u32 clr1, u32 clr2, u32 clr3);
bool C2D_DrawEllipse(float x, float y, float z, float w, float h, u32 clr0, u32 clr1, u32 clr2, u32 clr3);

static inline bool C2D_DrawImageAt(C2D_Image img, float x, float y, float depth, const C2D_ImageTint *tint, float scaleX, float scaleY)
{
	C2D_DrawParams params = { { x, y, scaleX * img.subtex->width, scaleY * img.subtex->height }, { 0, 0 }, depth, 0 };
	return C2D_DrawImage(img, &params, tint);
}

static inline bool C2D_DrawRectSolid(float x, float y, float z, float w, float h, u32 clr)
{
	return C2D_DrawRectangle(x, y, z, w, h, clr, clr, clr, clr);
}

static inline bool C2D_DrawEllipseSolid(float x, float y, float z, float w, float h, u32 clr)
{
	return C2D_DrawEllipse(x, y, z, w, h, clr, clr, clr, clr);
}

static inline bool C2D_DrawCircleSolid(float x, float y, float z, float radius, u32 clr)
{
	return C2D_DrawEllipse(x - radius, y - radius, z, radius * 2, radius * 2, clr, clr, clr, clr);
}

C2D_SpriteSheet C2D_SpriteSheetLoad(const char *filename);
C2D_SpriteSheet C2D_SpriteSheetLoadFromMem(const void *data, size_t size);
void C2D_SpriteSheetFree(C2D_SpriteSheet sheet);
size_t C2D_SpriteSheetCount(C2D_SpriteSheet sheet);
C2D_Image C2D_SpriteSheetGetImage(C2D_SpriteSheet sheet, size_t index);

C2D_TextBuf C2D_TextBufNew(size_t maxGlyphs);
void C2D_TextBufDelete(C2D_TextBuf buf);
void C2D_TextBufClear(C2D_TextBuf buf);
const char *C2D_TextParse(C2D_Text *text, C2D_TextBuf buf, const char *str);
void C2D_TextOptimize(const C2D_Text *text);
void C2D_TextGetDimensions(const C2D_Text *text, float scaleX, float scaleY, float *outWidth, float *outHeight);
float portTextScale(const char *str, float scale, float wrap, float height);
void C2D_DrawText(const C2D_Text *text, u32 flags, float x, float y, float z, float scaleX, float scaleY, ...);

#endif
