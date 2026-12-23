#ifndef ANIM_H
#define ANIM_H

// Movies played back from tools/export_anim.py and the menu pieces of
// tools/export_menu.py. Menus are made for the 450x300 Flash stage: it is
// drawn 400 wide, centred on the top screen (a little is cut at the top and bottom).

#include <citro2d.h>
#include <math.h>

#define MENU_K (400.0f / 450.0f)
#define MENU_X(x) (200 + (x) * MENU_K)
#define MENU_Y(y) (120 + (y) * MENU_K)

// the whole 450x300 stage on the screen (400x240 would cut 13 pixels at the
// top and bottom): 360x240 in the middle, everything else is drawn as is
static inline void animFitStage(float dy)
{
	C2D_ViewTranslate(200, 120 + dy);
	C2D_ViewScale(0.9f, 0.9f);
	C2D_ViewTranslate(-200, -120);
}

typedef struct {
	unsigned short piece;
	// piece pixel (u, v) -> movie point (a u + c v + tx, b u + d v + ty)
	float a, b, c, d, tx, ty;
	float alpha;
} AnimPart;

// a tile of a piece in a tiled movie (export_anim.py): the square of the
// piece from (x, y), size units wide, drawn in 126 texels
typedef struct {
	float x, y, size;
} AnimTile;

// what a movie's scripts and sounds do (export_anim.py), in frame order:
// EV_MSG: the message box shows text (box: CinemaMessageFrame 1-4; a: the film
// stops until Z, b: shorter than 40 letters, so it starts on the second line),
// EV_STOP: the film stops until Z, EV_SOUND: sound effect a, EV_QUAKE: the
// camera jumps by (a, b), EV_END: the film is over (_parent._parent.play()),
// EV_RUMBLE: _root.RumbleNum = a (the camera shakes while it's above 0)
enum { EV_MSG, EV_STOP, EV_SOUND, EV_QUAKE, EV_END, EV_RUMBLE };
typedef struct {
	unsigned short frame;
	unsigned char type, box;
	short a, b;
	const char *text;
} AnimEvent;

// citro2d draws an image with a negative width or height in the same box,
// only mirroring the texture: the box has to start on the other side of its
// anchor, so the anchor (the centre of rotation) goes to its far edge
static inline float animFlipCenter(float size)
{
	return size < 0 ? -size : 0;
}

// draws the parts of one frame; the movie's origin goes to the screen's middle
static inline void animDraw(C2D_SpriteSheet sheet, const AnimPart *parts, int n, float alpha)
{
	for (int i = 0; i < n; i++) {
		const AnimPart *p = &parts[i];
		C2D_Image img = C2D_SpriteSheetGetImage(sheet, p->piece);
		float sx = hypotf(p->a, p->b), det = p->a * p->d - p->b * p->c;
		float sy = sx > 0 ? det / sx : 0;
		float w = img.subtex->width * sx * MENU_K, h = img.subtex->height * sy * MENU_K;
		C2D_DrawParams dp = {
			{ MENU_X(p->tx), MENU_Y(p->ty), w, h },
			{ animFlipCenter(w), animFlipCenter(h) }, 0.5f, atan2f(p->b, p->a)
		};
		float al = p->alpha * alpha;
		if (al >= 0.999f) {
			C2D_DrawImage(img, &dp, NULL);
		} else {
			C2D_ImageTint t;
			C2D_AlphaImageTint(&t, al);
			C2D_DrawImage(img, &dp, &t);
		}
	}
}

// one picture of a symbol, placed like an instance: its origin at (x, y) in the
// movie, scaled and turned (degrees) around it. info: export_menu.py's table row
static inline void animDrawPiece(C2D_SpriteSheet sheet, int id, const float info[3], float x, float y,
                                 float sx, float sy, float rot, float alpha)
{
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, id);
	float k = MENU_K / info[2];
	C2D_DrawParams dp = {
		{ MENU_X(x), MENU_Y(y), img.subtex->width * sx * k, img.subtex->height * sy * k },
		{ -info[0] * sx * MENU_K, -info[1] * sy * MENU_K }, 0.5f, rot * (float)M_PI / 180
	};
	if (alpha >= 0.999f) {
		C2D_DrawImage(img, &dp, NULL);
	} else {
		C2D_ImageTint t;
		C2D_AlphaImageTint(&t, alpha < 0 ? 0 : alpha);
		C2D_DrawImage(img, &dp, &t);
	}
}

static inline void animDrawSides(C2D_SpriteSheet sheet, int id, float x, float y, float k)
{
	enum { EDGE = 3, STRIP = 20 };
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, id);
	Tex3DS_SubTexture sub = *img.subtex;
	float w = sub.width, u = (sub.right - sub.left) / w, from[2] = { EDGE, w - EDGE - STRIP };
	img.subtex = &sub;
	for (int i = 0; i < 2; i++) {
		float left = sub.left;
		Tex3DS_SubTexture cut = sub;
		cut.left = left + u * from[i];
		cut.right = left + u * (from[i] + STRIP);
		cut.width = STRIP;
		img.subtex = &cut;
		C2D_DrawParams dp = {
			{ x + (i ? w - EDGE : EDGE - STRIP) * k, y, -STRIP * k, sub.height * k }, { 0, 0 }, 0.5f, 0
		};
		C2D_DrawImage(img, &dp, NULL);
	}
}

#endif
