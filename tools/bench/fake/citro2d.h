// Stand-ins for citro2d: sheets come from gfx/<name>.t3s, drawing goes to bench.c
#pragma once
#include <stdio.h>
#include "3ds.h"
typedef struct { u16 width, height; float left, top, right, bottom; int idx; } Tex3DS_SubTexture;
typedef struct { u16 width, height; struct FakeSheet *sheet; } C3D_Tex;
typedef struct { C3D_Tex *tex; const Tex3DS_SubTexture *subtex; } C2D_Image;
typedef struct FakeSheet *C2D_SpriteSheet;
typedef struct { struct { float x, y, w, h; } pos; struct { float x, y; } center; float depth, angle; } C2D_DrawParams;
typedef struct { struct { u32 color; float blend; } corners[4]; u32 color; float blend; float alpha; } C2D_ImageTint;
C2D_SpriteSheet C2D_SpriteSheetLoad(const char *);
C2D_SpriteSheet C2D_SpriteSheetLoadFromMem(const void *, size_t);
void C2D_SpriteSheetFree(C2D_SpriteSheet);
C2D_Image C2D_SpriteSheetGetImage(C2D_SpriteSheet s, unsigned i);
size_t C2D_SpriteSheetCount(C2D_SpriteSheet s);
bool C2D_DrawImage(C2D_Image i, const C2D_DrawParams *p, const C2D_ImageTint *t);
bool C2D_DrawImageAt(C2D_Image i, float x, float y, float d, const C2D_ImageTint *t, float sx, float sy);
typedef union { struct { float w, z, y, x; }; float c[4]; } C3D_FVec;
typedef union { C3D_FVec r[4]; float m[16]; } C3D_Mtx;
void Mtx_Identity(C3D_Mtx *m);
void Mtx_Multiply(C3D_Mtx *o, const C3D_Mtx *a, const C3D_Mtx *b);
void C2D_ViewRestore(const C3D_Mtx *m);
void C2D_ViewReset(void);
void C2D_ViewSave(C3D_Mtx *m);
void C2D_ViewTranslate(float x, float y);
void C2D_ViewRotate(float r);
void C2D_ViewScale(float x, float y);
void C2D_ViewShear(float x, float y);
static inline void C2D_Flush(void) { }
typedef enum { C2D_TintSolid, C2D_TintMult, C2D_TintLuma } C2D_TintMode;
static inline void C2D_SetTintMode(C2D_TintMode m) { }
typedef void *C2D_TextBuf; typedef struct { char s[256]; float width; } C2D_Text; typedef void *C2D_Font;
enum { C2D_WithColor = 1, C2D_AlignCenter = 2, C2D_AlignRight = 4, C2D_WordWrap = 8, C2D_AtBaseline = 16, C2D_AlignJustified = 32 };
C2D_TextBuf C2D_TextBufNew(int); void C2D_TextBufDelete(C2D_TextBuf); void C2D_TextBufClear(C2D_TextBuf);
const char *C2D_TextParse(C2D_Text *, C2D_TextBuf, const char *); void C2D_TextOptimize(const C2D_Text *);
const char *C2D_TextFontParse(C2D_Text *, C2D_Font, C2D_TextBuf, const char *);
void C2D_DrawText(const C2D_Text *, u32, float, float, float, float, float, ...);
void C2D_TextGetDimensions(const C2D_Text *, float, float, float *, float *);
u32 C2D_Color32(u8, u8, u8, u8);
static inline u32 C2D_Color32f(float r, float g, float b, float a) { return C2D_Color32(r * 255, g * 255, b * 255, a * 255); }
bool C2D_DrawTriangle(float, float, u32, float, float, u32, float, float, u32, float);
bool C2D_DrawRectSolid(float, float, float, float, float, u32);
bool C2D_DrawRectangle(float, float, float, float, float, u32, u32, u32, u32);
bool C2D_DrawCircleSolid(float, float, float, float, u32);
bool C2D_DrawEllipseSolid(float, float, float, float, float, u32);
bool C2D_DrawEllipse(float, float, float, float, float, u32, u32, u32, u32);
bool C2D_DrawLine(float, float, u32, float, float, u32, float, float);
void C2D_AlphaImageTint(C2D_ImageTint *, float);
void C2D_PlainImageTint(C2D_ImageTint *, u32, float);
