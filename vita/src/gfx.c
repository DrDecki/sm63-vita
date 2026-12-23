#include <port.h>
#include <stdarg.h>
#include <stdlib.h>

#define ZSTD_STATIC_LINKING_ONLY
#include "zstd/zstd.h"

#ifndef GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3
#endif

typedef struct {
	float x, y, u, v, blend;
	u32 color;
} Vertex;

enum { PROG_IMAGE, PROG_LUMA, PROG_SOLID, PROG_CIRCLE, PROG_COUNT };

struct C3D_RenderTarget {
	int width;
};

struct C2D_SpriteSheet_s {
	C3D_Tex tex;
	int count;
	Tex3DS_SubTexture subs[];
};

#define MAX_VERTS 24576
#define WIDE_EXTRA 24
#define EDITOR_W 424

static struct C3D_RenderTarget topTarget = { 400 }, bottomTarget = { EDITOR_W };
static GLuint programs[PROG_COUNT];
static Vertex *verts;
static u16 *quadIndices;
static int vertCount, curProg = -1, boundProg = -1;
static GLuint curTex, boundTex;
static C3D_Mtx view;
static int layout, drawn;
static bool luma, skip;
static float scaleX, scaleY, offX, offY;
static u64 frameStart;
static float processing;

static const char *const vertexSource =
	"attribute vec2 aPos;\n"
	"attribute vec3 aTex;\n"
	"attribute vec4 aColor;\n"
	"varying vec3 vTex;\n"
	"varying vec4 vColor;\n"
	"void main() {\n"
	"	vTex = aTex;\n"
	"	vColor = aColor;\n"
	"	gl_Position = vec4(aPos, 0.0, 1.0);\n"
	"}\n";

#define FRAGMENT_HEAD \
	"precision highp float;\n" \
	"varying vec3 vTex;\n" \
	"varying vec4 vColor;\n"

static const char *const fragmentSources[PROG_COUNT] = {
	FRAGMENT_HEAD
	"uniform sampler2D uTex;\n"
	"void main() {\n"
	"	vec4 t = texture2D(uTex, vTex.xy);\n"
	"	gl_FragColor = vec4(mix(t.rgb, vColor.rgb, vTex.z), t.a * vColor.a);\n"
	"}\n",
	FRAGMENT_HEAD
	"uniform sampler2D uTex;\n"
	"void main() {\n"
	"	vec4 t = texture2D(uTex, vTex.xy);\n"
	"	float g = dot(t.rgb, vec3(0.299, 0.587, 0.114));\n"
	"	gl_FragColor = vec4(mix(t.rgb, vColor.rgb * g, vTex.z), t.a * vColor.a);\n"
	"}\n",
	FRAGMENT_HEAD
	"void main() {\n"
	"	gl_FragColor = vColor;\n"
	"}\n",
	FRAGMENT_HEAD
	"void main() {\n"
	"	float d = dot(vTex.xy, vTex.xy);\n"
	"	gl_FragColor = vec4(vColor.rgb, vColor.a * clamp((1.0 - d) * 12.0, 0.0, 1.0));\n"
	"}\n",
};

void Mtx_Identity(C3D_Mtx *out)
{
	memset(out, 0, sizeof(*out));
	out->r[0].x = out->r[1].y = out->r[2].z = out->r[3].w = 1;
}

void Mtx_Multiply(C3D_Mtx *out, const C3D_Mtx *a, const C3D_Mtx *b)
{
	C3D_Mtx m;
	for (int j = 0; j < 4; j++)
		for (int i = 0; i < 4; i++)
			m.r[j].c[i] = a->r[j].x * b->r[0].c[i] + a->r[j].y * b->r[1].c[i] + a->r[j].z * b->r[2].c[i] + a->r[j].w * b->r[3].c[i];
	*out = m;
}

static GLuint compile(GLenum type, const char *source)
{
	GLuint s = glCreateShader(type);
	glShaderSource(s, 1, &source, NULL);
	glCompileShader(s);
	GLint ok = 0;
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[1024] = "";
		glGetShaderInfoLog(s, sizeof(log), NULL, log);
		portLog("shader: %s", log);
	}
	return s;
}

bool C3D_Init(size_t size)
{
	(void)size;
	return true;
}

void C3D_Fini(void)
{
}

bool C2D_Init(size_t maxObjects)
{
	(void)maxObjects;
	verts = malloc(MAX_VERTS * sizeof(Vertex));
	quadIndices = malloc(MAX_VERTS / 4 * 6 * sizeof(u16));
	if (!verts || !quadIndices)
		return false;
	for (int i = 0; i < MAX_VERTS / 4; i++) {
		static const u8 order[6] = { 0, 2, 1, 1, 2, 3 };
		for (int k = 0; k < 6; k++)
			quadIndices[i * 6 + k] = i * 4 + order[k];
	}
	for (int i = 0; i < PROG_COUNT; i++) {
		GLuint p = glCreateProgram();
		glAttachShader(p, compile(GL_VERTEX_SHADER, vertexSource));
		glAttachShader(p, compile(GL_FRAGMENT_SHADER, fragmentSources[i]));
		glBindAttribLocation(p, 0, "aPos");
		glBindAttribLocation(p, 1, "aTex");
		glBindAttribLocation(p, 2, "aColor");
		glLinkProgram(p);
		GLint ok = 0;
		glGetProgramiv(p, GL_LINK_STATUS, &ok);
		if (!ok)
			portLog("program %d failed to link", i);
		glUseProgram(p);
		GLint loc = glGetUniformLocation(p, "uTex");
		if (loc != -1)
			glUniform1i(loc, 0);
		programs[i] = p;
	}
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	glEnableVertexAttribArray(2);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);
	glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	Mtx_Identity(&view);
	return true;
}

void C2D_Fini(void)
{
}

void C2D_Prepare(void)
{
}

void C2D_Flush(void)
{
	if (!vertCount)
		return;
	if (!skip) {
		if (boundProg != curProg) {
			glUseProgram(programs[curProg]);
			boundProg = curProg;
		}
		if (curProg <= PROG_LUMA && boundTex != curTex) {
			glBindTexture(GL_TEXTURE_2D, curTex);
			boundTex = curTex;
		}
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), &verts->x);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), &verts->u);
		glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), &verts->color);
		glDrawElements(GL_TRIANGLES, vertCount / 4 * 6, GL_UNSIGNED_SHORT, quadIndices);
	}
	vertCount = 0;
}

void portTextureChanged(void)
{
	C2D_Flush();
	boundTex = 0;
	curTex = 0;
}

static Vertex *quad(int prog, GLuint tex)
{
	if (prog != curProg || (prog <= PROG_LUMA && tex != curTex) || vertCount + 4 > MAX_VERTS) {
		C2D_Flush();
		curProg = prog;
		if (prog <= PROG_LUMA)
			curTex = tex;
	}
	Vertex *v = &verts[vertCount];
	vertCount += 4;
	return v;
}

static inline void put(Vertex *v, float x, float y, float u, float t, float blend, u32 color)
{
	v->x = (view.r[0].x * x + view.r[0].y * y + view.r[0].w) * scaleX + offX;
	v->y = (view.r[1].x * x + view.r[1].y * y + view.r[1].w) * scaleY + offY;
	v->u = u;
	v->v = t;
	v->blend = blend;
	v->color = color;
}

void portLayout(int to)
{
	layout = to;
}

bool portTouchToBottom(int px, int py, int *outX, int *outY)
{
	if (drawn != PORT_EDITOR)
		return false;
	*outX = px * EDITOR_W / PORT_W;
	*outY = py * 240 / PORT_H;
	return true;
}

C3D_RenderTarget *C2D_CreateScreenTarget(gfxScreen_t screen, gfx3dSide_t side)
{
	(void)side;
	return screen == GFX_TOP ? &topTarget : &bottomTarget;
}

static void useTarget(C3D_RenderTarget *target)
{
	bool bottom = target == &bottomTarget;
	C2D_Flush();
	skip = bottom != (drawn == PORT_EDITOR);
	if (skip)
		return;
	scaleX = 2.0f / (target->width + (bottom ? 0 : WIDE_EXTRA));
	offX = bottom ? -1 : scaleX * WIDE_EXTRA / 2 - 1;
	scaleY = -2 / 240.0f;
	offY = 1;
}

void C2D_TargetClear(C3D_RenderTarget *target, u32 color)
{
	useTarget(target);
	if (skip)
		return;
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glClearColor((color & 255) / 255.0f, (color >> 8 & 255) / 255.0f, (color >> 16 & 255) / 255.0f, (color >> 24) / 255.0f);
	glClear(GL_COLOR_BUFFER_BIT);
}

void C2D_SceneBegin(C3D_RenderTarget *target)
{
	useTarget(target);
	C2D_ViewReset();
}

void C2D_ViewReset(void)
{
	Mtx_Identity(&view);
}

void C2D_ViewSave(C3D_Mtx *matrix)
{
	*matrix = view;
}

void C2D_ViewRestore(const C3D_Mtx *matrix)
{
	view = *matrix;
}

void C2D_ViewTranslate(float x, float y)
{
	C3D_Mtx m;
	Mtx_Identity(&m);
	m.r[0].w = x;
	m.r[1].w = y;
	Mtx_Multiply(&view, &view, &m);
}

void C2D_ViewRotate(float radians)
{
	C3D_Mtx m;
	Mtx_Identity(&m);
	m.r[0].x = m.r[1].y = cosf(radians);
	m.r[1].x = sinf(radians);
	m.r[0].y = -m.r[1].x;
	Mtx_Multiply(&view, &view, &m);
}

void C2D_ViewScale(float x, float y)
{
	C3D_Mtx m;
	Mtx_Identity(&m);
	m.r[0].x = x;
	m.r[1].y = y;
	Mtx_Multiply(&view, &view, &m);
}

bool C2D_SetTintMode(C2D_TintMode mode)
{
	luma = mode == C2D_TintLuma;
	return true;
}

bool C2D_DrawImage(C2D_Image img, const C2D_DrawParams *p, const C2D_ImageTint *tint)
{
	if (!img.tex || !img.subtex)
		return false;
	float w = fabsf(p->pos.w), h = fabsf(p->pos.h);
	float x0 = -p->center.x, y0 = -p->center.y, x1 = x0 + w, y1 = y0 + h;
	float c = 1, s = 0;
	if (p->angle != 0) {
		c = cosf(p->angle);
		s = sinf(p->angle);
	}
	float l = img.subtex->left, r = img.subtex->right, t = 1 - img.subtex->top, b = 1 - img.subtex->bottom;
	if (p->pos.w < 0) {
		float k = l;
		l = r;
		r = k;
	}
	if (p->pos.h < 0) {
		float k = t;
		t = b;
		b = k;
	}
	static const C2D_Tint plain = { 0xFF000000, 0 };
	const C2D_Tint *c0 = tint ? &tint->corners[C2D_TopLeft] : &plain;
	const C2D_Tint *c1 = tint ? &tint->corners[C2D_TopRight] : &plain;
	const C2D_Tint *c2 = tint ? &tint->corners[C2D_BotLeft] : &plain;
	const C2D_Tint *c3 = tint ? &tint->corners[C2D_BotRight] : &plain;
	bool useLuma = luma && (c0->blend != 0 || c1->blend != 0 || c2->blend != 0 || c3->blend != 0);
	Vertex *v = quad(useLuma ? PROG_LUMA : PROG_IMAGE, img.tex->id);
	float px = p->pos.x, py = p->pos.y;
	put(v, px + x0 * c - y0 * s, py + y0 * c + x0 * s, l, t, c0->blend, c0->color);
	put(v + 1, px + x1 * c - y0 * s, py + y0 * c + x1 * s, r, t, c1->blend, c1->color);
	put(v + 2, px + x0 * c - y1 * s, py + y1 * c + x0 * s, l, b, c2->blend, c2->color);
	put(v + 3, px + x1 * c - y1 * s, py + y1 * c + x1 * s, r, b, c3->blend, c3->color);
	return true;
}

bool C2D_DrawTriangle(float x0, float y0, u32 clr0, float x1, float y1, u32 clr1, float x2, float y2, u32 clr2, float depth)
{
	(void)depth;
	Vertex *v = quad(PROG_SOLID, 0);
	put(v, x0, y0, 0, 0, 0, clr0);
	put(v + 1, x1, y1, 0, 0, 0, clr1);
	put(v + 2, x2, y2, 0, 0, 0, clr2);
	v[3] = v[2];
	return true;
}

bool C2D_DrawLine(float x0, float y0, u32 clr0, float x1, float y1, u32 clr1, float thickness, float depth)
{
	(void)depth;
	float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
	if (len <= 0)
		return false;
	float ux = -dy / len * thickness / 2, uy = dx / len * thickness / 2;
	Vertex *v = quad(PROG_SOLID, 0);
	put(v, x0 - ux, y0 - uy, 0, 0, 0, clr0);
	put(v + 1, x1 - ux, y1 - uy, 0, 0, 0, clr1);
	put(v + 2, x0 + ux, y0 + uy, 0, 0, 0, clr0);
	put(v + 3, x1 + ux, y1 + uy, 0, 0, 0, clr1);
	return true;
}

static bool box(int prog, float x, float y, float w, float h, u32 clr0, u32 clr1, u32 clr2, u32 clr3)
{
	Vertex *v = quad(prog, 0);
	put(v, x, y, -1, -1, 0, clr0);
	put(v + 1, x + w, y, 1, -1, 0, clr1);
	put(v + 2, x, y + h, -1, 1, 0, clr2);
	put(v + 3, x + w, y + h, 1, 1, 0, clr3);
	return true;
}

bool C2D_DrawRectangle(float x, float y, float z, float w, float h, u32 clr0, u32 clr1, u32 clr2, u32 clr3)
{
	(void)z;
	if (drawn == PORT_GAME && view.r[0].x == 1 && view.r[0].y == 0 && view.r[0].w == 0) {
		if (x + w >= 400)
			w = 400 + WIDE_EXTRA / 2 - x;
		if (x <= 0) {
			w += x + WIDE_EXTRA / 2;
			x = -WIDE_EXTRA / 2;
		}
	}
	return box(PROG_SOLID, x, y, w, h, clr0, clr1, clr2, clr3);
}

bool C2D_DrawEllipse(float x, float y, float z, float w, float h, u32 clr0, u32 clr1, u32 clr2, u32 clr3)
{
	(void)z;
	return box(PROG_CIRCLE, x, y, w, h, clr0, clr1, clr2, clr3);
}

void C3D_DepthTest(bool enable, GPU_TESTFUNC function, int mask)
{
	(void)enable;
	(void)function;
	C2D_Flush();
	glColorMask(!!(mask & GPU_WRITE_RED), !!(mask & GPU_WRITE_GREEN), !!(mask & GPU_WRITE_BLUE), !!(mask & GPU_WRITE_ALPHA));
}

void C3D_AlphaBlend(GPU_BLENDEQUATION colorEq, GPU_BLENDEQUATION alphaEq, GPU_BLENDFACTOR srcClr, GPU_BLENDFACTOR dstClr, GPU_BLENDFACTOR srcAlpha, GPU_BLENDFACTOR dstAlpha)
{
	static const GLenum f[] = {
		GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR,
		GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA,
	};
	(void)colorEq;
	(void)alphaEq;
	C2D_Flush();
	glBlendFuncSeparate(f[srcClr], f[dstClr], f[srcAlpha], f[dstAlpha]);
}

bool C3D_FrameBegin(u8 flags)
{
	(void)flags;
	frameStart = platMicros();
	drawn = layout;
	glViewport(0, 0, PORT_W, PORT_H);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT);
	skip = false;
	return true;
}

void C3D_FrameEnd(u8 flags)
{
	(void)flags;
	C2D_Flush();
	processing = (platMicros() - frameStart) / 1000.0f;
	platSwap();
	boundProg = -1;
	boundTex = 0;
}

float C3D_GetDrawingTime(void)
{
	return 0;
}

float C3D_GetProcessingTime(void)
{
	return processing;
}

void C3D_TexSetFilter(C3D_Tex *tex, GPU_TEXTURE_FILTER_PARAM mag, GPU_TEXTURE_FILTER_PARAM min)
{
	(void)tex;
	(void)mag;
	(void)min;
}

void C3D_TexSetWrap(C3D_Tex *tex, GPU_TEXTURE_WRAP_PARAM s, GPU_TEXTURE_WRAP_PARAM t)
{
	(void)tex;
	(void)s;
	(void)t;
}

static inline u16 rd16(const u8 *p)
{
	return p[0] | p[1] << 8;
}

C2D_SpriteSheet C2D_SpriteSheetLoadFromMem(const void *data, size_t size)
{
	const u8 *p = data;
	if (size < 12 || memcmp(p, "VSHT", 4))
		return NULL;
	int w = rd16(p + 4), h = rd16(p + 6), n = rd16(p + 8), big = p[10];
	bool packed = big && !p[11];
	size_t bytes = packed ? (size_t)w * h : (size_t)w * h * 4;
	if (size < 12 + (size_t)n * 8 + bytes)
		return NULL;
	C2D_SpriteSheet s = malloc(sizeof(*s) + n * sizeof(s->subs[0]));
	if (!s)
		return NULL;
	s->count = n;
	s->tex.width = w;
	s->tex.height = h;
	for (int i = 0; i < n; i++) {
		const u8 *e = p + 12 + i * 8;
		Tex3DS_SubTexture *t = &s->subs[i];
		t->width = rd16(e);
		t->height = rd16(e + 2);
		t->left = (float)rd16(e + 4) / w;
		t->top = 1 - (float)rd16(e + 6) / h;
		t->right = (float)(rd16(e + 4) + t->width * (big ? big : 1)) / w;
		t->bottom = 1 - (float)(rd16(e + 6) + t->height * (big ? big : 1)) / h;
	}
	GLuint id = 0;
	glGenTextures(1, &id);
	glBindTexture(GL_TEXTURE_2D, id);
	if (packed) {
		platAlignUpload();
		glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, w, h, 0, bytes, p + 12 + n * 8);
	} else {
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p + 12 + n * 8);
	}
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	boundTex = 0;
	s->tex.id = id;
	return s;
}

C2D_SpriteSheet __wrap_C2D_SpriteSheetLoad(const char *path);
void __wrap_C2D_SpriteSheetFree(C2D_SpriteSheet sheet);

C2D_SpriteSheet __real_C2D_SpriteSheetLoad(const char *path)
{
	portLog("missing picture %s", path);
	return NULL;
}

void __real_C2D_SpriteSheetFree(C2D_SpriteSheet sheet)
{
	if (!sheet)
		return;
	if (curTex == sheet->tex.id)
		C2D_Flush();
	if (curTex == sheet->tex.id)
		curTex = 0;
	boundTex = 0;
	glDeleteTextures(1, &sheet->tex.id);
	free(sheet);
}

C2D_SpriteSheet C2D_SpriteSheetLoad(const char *path)
{
	return __wrap_C2D_SpriteSheetLoad(path);
}

void C2D_SpriteSheetFree(C2D_SpriteSheet sheet)
{
	__wrap_C2D_SpriteSheetFree(sheet);
}

size_t C2D_SpriteSheetCount(C2D_SpriteSheet sheet)
{
	return sheet->count;
}

C2D_Image C2D_SpriteSheetGetImage(C2D_SpriteSheet sheet, size_t index)
{
	C2D_Image img = { &sheet->tex, index < (size_t)sheet->count ? &sheet->subs[index] : NULL };
	return img;
}

#define LINE_HEIGHT 30.0f
#define BASELINE 23.5f
#define EM 24.0f
#define SYMBOL_FIRST 0x10000

typedef struct {
	u32 code;
	s16 x, y;
	float advance;
} FontGlyph;

typedef struct {
	int glyph;
	u32 line, word;
	float x, width;
} TextGlyph;

struct C2D_TextBuf_s {
	size_t count, size;
	TextGlyph glyphs[];
};

static C2D_SpriteSheet fontSheet;
static FontGlyph *fontGlyphs;
static int fontCount;
static float fontScale, fontSpace;

static void fontLoad(void)
{
	static bool tried;
	void *packed, *raw = NULL;
	size_t size;
	if (tried)
		return;
	tried = true;
	if (!pakRead("font.bin", &packed, &size)) {
		portLog("missing font");
		return;
	}
	unsigned long long n = ZSTD_getFrameContentSize(packed, size);
	if (n < (1 << 26) && (raw = malloc(n)) && ZSTD_decompress(raw, n, packed, size) == n) {
		const u8 *p = raw;
		fontScale = EM / rd16(p + 4);
		fontCount = rd16(p + 6);
		memcpy(&fontSpace, p + 8, 4);
		fontGlyphs = malloc(fontCount * sizeof(FontGlyph));
		if (fontGlyphs) {
			memcpy(fontGlyphs, p + 12, fontCount * sizeof(FontGlyph));
			fontSheet = C2D_SpriteSheetLoadFromMem(p + 12 + fontCount * sizeof(FontGlyph), n - 12 - fontCount * sizeof(FontGlyph));
		}
	}
	free(raw);
	free(packed);
}

static int fontFind(u32 code)
{
	int lo = 0, hi = fontCount - 1;
	while (lo <= hi) {
		int mid = (lo + hi) / 2;
		if (fontGlyphs[mid].code == code)
			return mid;
		if (fontGlyphs[mid].code < code)
			lo = mid + 1;
		else
			hi = mid - 1;
	}
	return -1;
}

static const char *utf8(const char *s, u32 *code)
{
	const u8 *p = (const u8 *)s;
	int n = p[0] < 0x80 ? 0 : (p[0] & 0xE0) == 0xC0 ? 1 : (p[0] & 0xF0) == 0xE0 ? 2 : (p[0] & 0xF8) == 0xF0 ? 3 : -1;
	if (n < 0) {
		*code = '?';
		return s + 1;
	}
	u32 c = n == 0 ? p[0] : p[0] & (0x3F >> n);
	for (int i = 1; i <= n; i++) {
		if ((p[i] & 0xC0) != 0x80) {
			*code = '?';
			return s + i;
		}
		c = c << 6 | (p[i] & 0x3F);
	}
	*code = c;
	return s + n + 1;
}

static bool sticks(const char *p)
{
	return *p && (strchr("?!;:", *p) || !strncmp(p, "»", 2));
}

static int buttonSymbol(const char *start, const char *p)
{
	static const char *const names = "ABXY";
	static const char *const before[] = { "press ", "sur ", "pulsa ", "pulsar ", "premi ", "drücke " };
	const char *at = strchr(names, *p);
	if (!at || !*p)
		return -1;
	int k = at - names;
	if (p > start && p[-1] == '(' && p[1] == ')')
		return k;
	if (p > start && p[-1] != ' ' && p[-1] != '\n')
		return -1;
	if (*p == 'X' && strchr(" ,.!?", p[1]))
		return k;
	if (p[1] == ':' || (p[1] == ' ' && p[2] == ':'))
		return k;
	if (p[1] != ' ' && p[1] != ',')
		return -1;
	for (size_t i = 0; i < sizeof(before) / sizeof(before[0]); i++) {
		size_t n = strlen(before[i]);
		if ((size_t)(p - start) >= n && !strncmp(p - n, before[i], n))
			return k;
	}
	return -1;
}

C2D_TextBuf C2D_TextBufNew(size_t maxGlyphs)
{
	fontLoad();
	C2D_TextBuf b = malloc(sizeof(*b) + maxGlyphs * sizeof(TextGlyph));
	if (b) {
		b->count = 0;
		b->size = maxGlyphs;
	}
	return b;
}

void C2D_TextBufDelete(C2D_TextBuf buf)
{
	free(buf);
}

void C2D_TextBufClear(C2D_TextBuf buf)
{
	if (buf)
		buf->count = 0;
}

const char *C2D_TextParse(C2D_Text *text, C2D_TextBuf buf, const char *str)
{
	const char *start = str;
	float x = 0;
	u32 word = 0;
	bool blank = true;
	memset(text, 0, sizeof(*text));
	text->buf = buf;
	text->begin = buf->count;
	text->lines = 1;
	while (buf->count < buf->size && *str) {
		u32 code;
		int symbol = buttonSymbol(start, str);
		if (*str >= '\1' && *str <= '\4') {
			symbol = *str - 1;
		}
		str = utf8(str, &code);
		if (code == '\n') {
			if (!blank)
				word++;
			text->words += word;
			word = 0;
			blank = true;
			if (x > text->width)
				text->width = x;
			x = 0;
			text->lines++;
			continue;
		}
		if (code == ' ' || code == 0xA0 || code == '\t') {
			if (!blank && sticks(str)) {
				x += fontSpace * fontScale;
				continue;
			}
			if (!blank)
				word++;
			blank = true;
			x += fontSpace * fontScale;
			continue;
		}
		TextGlyph *g = &buf->glyphs[buf->count];
		if (symbol >= 0) {
			*g = (TextGlyph){ SYMBOL_FIRST + symbol, text->lines - 1, word, x + 1, 16 };
			buf->count++;
			blank = false;
			x += 18;
			continue;
		}
		int k = fontFind(code);
		if (k < 0)
			k = fontFind('?');
		if (k < 0)
			break;
		const FontGlyph *f = &fontGlyphs[k];
		*g = (TextGlyph){ k, text->lines - 1, word, x + f->x * fontScale, fontSheet->subs[k].width * fontScale };
		buf->count++;
		blank = false;
		x += f->advance * fontScale;
	}
	if (!blank)
		word++;
	text->words += word;
	if (x > text->width)
		text->width = x;
	text->end = buf->count;
	return str;
}

void C2D_TextOptimize(const C2D_Text *text)
{
	(void)text;
}

void C2D_TextGetDimensions(const C2D_Text *text, float sx, float sy, float *outWidth, float *outHeight)
{
	if (outWidth)
		*outWidth = sx * text->width;
	if (outHeight)
		*outHeight = ceilf(sy * LINE_HEIGHT) * text->lines;
}

float portTextScale(const char *str, float scale, float wrap, float height)
{
	fontLoad();
	for (float s = scale; s > scale * 0.6f; s *= 0.97f) {
		float x = 0, line = 0, start = 0, end = 0, widest = 0;
		int lines = 1;
		bool blank = true;
		for (const char *p = str; ; ) {
			u32 code = 0;
			if (*p)
				p = utf8(p, &code);
			bool space = code == ' ' || code == 0xA0 || code == '\t';
			if (!code || code == '\n' || space) {
				if (!blank && space && sticks(p)) {
					x += fontSpace * fontScale;
					continue;
				}
				if (!blank && height > 0 && line < start && s * (end - line) > wrap) {
					lines++;
					line = start;
				}
				widest = fmaxf(widest, s * (end - line));
				blank = true;
				if (!code)
					break;
				if (code == '\n') {
					lines++;
					x = line = start = end = 0;
					continue;
				}
				x += fontSpace * fontScale;
				continue;
			}
			if (blank)
				start = x;
			blank = false;
			int k = fontFind(code);
			x += k < 0 ? 0 : fontGlyphs[k].advance * fontScale;
			end = x;
		}
		if (height > 0 ? lines * ceilf(s * LINE_HEIGHT) <= height : widest <= wrap)
			return s;
	}
	return scale * 0.6f;
}

static void drawSymbol(int k, float x, float y, float w, float h, u32 color)
{
	float cx = x + w / 2, cy = y + h / 2, rx = w / 2 * 0.9f, ry = h / 2 * 0.9f, th = (w + h) / 2 * 0.15f;
	switch (k) {
	case 0:
		C2D_DrawLine(cx - rx, cy - ry, color, cx + rx, cy + ry, color, th, 0);
		C2D_DrawLine(cx - rx, cy + ry, color, cx + rx, cy - ry, color, th, 0);
		break;
	case 1:
		for (int i = 0; i < 20; i++) {
			float a = i * (float)M_PI / 10, b = (i + 1) * (float)M_PI / 10;
			C2D_DrawLine(cx + cosf(a) * rx, cy + sinf(a) * ry, color, cx + cosf(b) * rx, cy + sinf(b) * ry, color, th, 0);
		}
		break;
	case 2:
		C2D_DrawLine(cx - rx - th / 2, cy - ry, color, cx + rx + th / 2, cy - ry, color, th, 0);
		C2D_DrawLine(cx - rx - th / 2, cy + ry, color, cx + rx + th / 2, cy + ry, color, th, 0);
		C2D_DrawLine(cx - rx, cy - ry + th / 2, color, cx - rx, cy + ry - th / 2, color, th, 0);
		C2D_DrawLine(cx + rx, cy - ry + th / 2, color, cx + rx, cy + ry - th / 2, color, th, 0);
		break;
	default:
		C2D_DrawLine(cx, cy - ry, color, cx + rx * 1.1f, cy + ry * 0.8f, color, th, 0);
		C2D_DrawLine(cx, cy - ry, color, cx - rx * 1.1f, cy + ry * 0.8f, color, th, 0);
		C2D_DrawLine(cx - rx * 1.2f, cy + ry * 0.8f, color, cx + rx * 1.2f, cy + ry * 0.8f, color, th, 0);
		break;
	}
}

typedef struct {
	float start, end, shift;
	u32 from, line;
} Word;

void C2D_DrawText(const C2D_Text *text, u32 flags, float x, float y, float z, float sx, float sy, ...)
{
	(void)z;
	if (!text->words || !fontSheet || text->end <= text->begin)
		return;
	u32 color = 0xFF000000;
	float maxWidth = 0;
	va_list va;
	va_start(va, sy);
	if (flags & C2D_WithColor)
		color = va_arg(va, u32);
	if (flags & C2D_WordWrap)
		maxWidth = va_arg(va, double);
	va_end(va);
	if (flags & C2D_AtBaseline)
		y -= sy * BASELINE;

	const TextGlyph *glyphs = text->buf->glyphs;
	Word words[text->words + 1];
	int n = -1;
	u32 lastLine = 0, lastWord = 0;
	for (size_t i = text->begin; i < text->end; i++) {
		const TextGlyph *g = &glyphs[i];
		if (n < 0 || g->line != lastLine || g->word != lastWord) {
			if (n + 1 >= (int)text->words)
				break;
			words[++n] = (Word){ g->x, g->x + g->width, 0, g->line, g->line };
			lastLine = g->line;
			lastWord = g->word;
		} else if (g->x + g->width > words[n].end) {
			words[n].end = g->x + g->width;
		}
	}
	n++;
	u32 lines = text->lines;
	for (int i = 1; i < n; i++) {
		Word *w = &words[i], *p = &words[i - 1];
		if (w->from != p->from) {
			w->line = w->from + (p->line - p->from);
		} else if ((flags & C2D_WordWrap) && sx * (p->shift + w->end) > maxWidth) {
			w->shift = -w->start;
			w->line = p->line + 1;
		} else {
			w->shift = p->shift;
			w->line = p->line;
		}
		if (w->line + 1 > lines)
			lines = w->line + 1;
	}
	float widths[lines];
	memset(widths, 0, sizeof(widths));
	for (int i = 0; i < n; i++)
		if (words[i].end + words[i].shift > widths[words[i].line])
			widths[words[i].line] = words[i].end + words[i].shift;
	u32 align = flags & C2D_AlignMask;
	float pull = align == C2D_AlignRight ? 1 : align == C2D_AlignCenter ? 0.5f : 0;
	float step = ceilf(sy * LINE_HEIGHT);
	C2D_ImageTint tint;
	C2D_PlainImageTint(&tint, color, 1);
	bool wasLuma = luma;
	luma = false;
	int k = -1;
	for (size_t i = text->begin; i < text->end; i++) {
		const TextGlyph *g = &glyphs[i];
		if (k < 0 || g->line != lastLine || g->word != lastWord) {
			if (++k >= n)
				break;
			lastLine = g->line;
			lastWord = g->word;
		}
		const Word *w = &words[k];
		float gx = x + sx * (g->x + w->shift - widths[w->line] * pull);
		float gy = y + step * w->line;
		if (g->glyph >= SYMBOL_FIRST) {
			drawSymbol(g->glyph - SYMBOL_FIRST, gx, gy + sy * (BASELINE - 16.5f), sx * 16, sy * 16, color);
			continue;
		}
		const FontGlyph *f = &fontGlyphs[g->glyph];
		C2D_DrawImageAt(C2D_SpriteSheetGetImage(fontSheet, g->glyph), gx, gy + sy * (BASELINE + f->y * fontScale), 0.5f, &tint, sx * fontScale, sy * fontScale);
	}
	luma = wasLuma;
}
