// Scenery that moves by itself (see decor.h)
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "decor.h"
#include "decor_sprites.h"
#include "decor816_sprites.h"
#include "game.h"
#include "objects.h"
#include "object_sprites.h"

#define MAX_FLAGS 12
#define MAX_BUBBLES 24

static C2D_SpriteSheet sheet;
static int originX, originY;
static bool castle, wave, bubbles;

static struct {
	const DecorFlag *f;
	int frame;
} flags[MAX_FLAGS];
static int flagCount;

// "Peaches Picture Front" at (3, -123.6) in Castle Back GFX (in "Princess Peaches
// Castle Code", "Princess Peaches Castle (Vectors)"); its "s", a "Shine Light
// Effect" turned 135°, at (-1.35, 12.95)
#define LIGHT_X 1.65f
#define LIGHT_Y -110.65f
static float lightRot;
static int lightFrame;

// "9-02 Water Clip" (0, 0.05; _yscale 100.28) > "9-02 Wave" (_yscale 99.97) >
// "9-02 Wave Clip", tweened over 300 frames from (3181.15, 153.65) at 100% to
// (-446, 155.65) at 64.76%. The clip plays while PauseGame and playpause are false
#define WAVE_FRAMES 300
#define WAVE_YSCALE 1.0025f
static int waveFrame;

// "Lava Bubble Clip" at (-954.5, 186.5) in 5-1's FrontGFX: size 4568, rate 7,
// Yheight 100, speed 1 (its onClipEvent(load))
#define BUBBLES_X -954.5f
#define BUBBLES_Y 186.5f
#define BUBBLE_SIZE 4568
#define BUBBLE_RATE 7
#define BUBBLE_HEIGHT 100
typedef struct {
	bool on, rising;
	float X, x, y, Y, speed, wave, alpha, aspeed, height, scale;
} Bubble;
static Bubble bubble[MAX_BUBBLES];
static int bubbleFrame, bubbleTick, th; // count; th: 0 undefined, 1 true, 2 false

// "8-16BG"'s tower top (decor816.t3x): three Green Goops (their own 32 frames, and
// _rotation -= / += 2.5 a frame), the Orb, the End Rays (30 frames, -45 deg), the
// Laser (34 frames) and a Shine Light Effect (_rotation += 5), each drawn as placed
// in the clip (export_decor.py), over its tiles. No PauseGame test: decorTick
static C2D_SpriteSheet sheet816;
static bool bg816;
static int frame816;
static const struct { float x, y, turn; } goops[3] = { {-6.9f, 94.85f, -2.5f}, {30.1f, 132.1f, 2.5f}, {-41.9f, 132.1f, 2.5f} };

static int rnd(int n)
{
	return rand() % n;
}

static float frnd(void)
{
	return rand() / (RAND_MAX + 1.0f);
}

void decorInit(const Room *room)
{
	originX = room ? room->origin_x : 0;
	originY = room ? room->origin_y : 0;
	const char *id = room ? room->id : "";
	castle = !strcmp(id, "Castle");
	wave = !strcmp(id, "9-02");
	bubbles = !strcmp(id, "5-1");
	flagCount = 0;
	for (int i = 0; i < decor_flag_count && flagCount < MAX_FLAGS; i++)
		if (!strcmp(decor_flags[i].room, id)) {
			flags[flagCount].f = &decor_flags[i];
			flags[flagCount].frame = decor_flags[i].random ? rnd(8) : 0; // gotoAndPlay(random(8) + 1)
			flagCount++;
		}
	lightRot = 135;
	lightFrame = 0;
	waveFrame = 0;
	memset(bubble, 0, sizeof(bubble));
	bubbleFrame = bubbleTick = th = 0;
	bg816 = !strcmp(id, "8-16");
	frame816 = 0;
	if (bg816 && !sheet816)
		sheet816 = C2D_SpriteSheetLoad("romfs:/gfx/decor816.t3x");
	else if (!bg816 && sheet816) {
		C2D_SpriteSheetFree(sheet816);
		sheet816 = NULL;
	}
	bool need = flagCount || wave || bubbles;
	if (need && !sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/decor.t3x");
	else if (!need && sheet) {
		C2D_SpriteSheetFree(sheet);
		sheet = NULL;
	}
}

// "9-02 Wave Clip" where the tween has it: its origin and scale
static void wavePlace(float *x, float *y, float *s)
{
	float t = waveFrame / (float)WAVE_FRAMES;
	*x = 3181.15f + (-446 - 3181.15f) * t;
	*y = 153.65f + 2 * t;
	*s = 1 + (0.647552f - 1) * t;
}

static void spawnBubble(void)
{
	// if (th == false) { th = true; X = random(size/2) + 1 } else
	// { X = random(size/2) + size/2 - 1; th = false } (th starts undefined)
	float X;
	if (th == 2) {
		th = 1;
		X = rnd(BUBBLE_SIZE / 2) + 1;
	} else {
		X = rnd(BUBBLE_SIZE / 2) + BUBBLE_SIZE / 2 - 1;
		th = 2;
	}
	for (int i = 0; i < MAX_BUBBLES; i++) {
		Bubble *b = &bubble[i];
		if (b->on)
			continue;
		// "Lava Bubble": attached at (X, 0), 20%, speed Math.random()*speed + 1
		*b = (Bubble){ .on = true, .rising = true, .X = X, .x = X, .scale = 0.2f, .alpha = 100 };
		b->speed = frnd() * 1 + 1;
		b->wave = rnd(90);
		b->aspeed = 50 / (BUBBLE_HEIGHT / b->speed + 5);
		b->height = BUBBLE_HEIGHT * (frnd() * 0.3f + 0.85f);
		return;
	}
}

static void bubblesTick(void)
{
	// the clip stops on its frame 3, where it starts making bubbles
	if (bubbleFrame < 2)
		bubbleFrame++;
	else if (++bubbleTick > BUBBLE_RATE) {
		bubbleTick = 0;
		spawnBubble();
	}
	for (int i = 0; i < MAX_BUBBLES; i++) {
		Bubble *b = &bubble[i];
		if (!b->on)
			continue;
		if (b->rising) {
			b->y -= b->speed;
			b->Y += b->speed;
			b->wave += 0.1f;
			b->alpha -= b->aspeed;
			b->x = b->X + sinf(b->wave) * 10;
			if (b->Y > b->height)
				b->rising = false;
		} else {
			b->alpha -= 6;
			b->scale *= 1.1f;
			if (b->alpha < 10)
				b->on = false;
		}
	}
}

// what moves without looking at PauseGame: the flags (no code), the light and the
// bubbles (onEnterFrame without a pause test). Also called while the pause menu is open
void decorTick(void)
{
	for (int i = 0; i < flagCount; i++)
		flags[i].frame = (flags[i].frame + 1) % 12;
	if (castle) {
		// from its frame 2 (gotoAndStop(2) with BGquality "MEDIUM"): s._rotation += 2
		if (lightFrame < 2)
			lightFrame++;
		else
			lightRot += 2;
	}
	if (bubbles)
		bubblesTick();
	if (bg816)
		frame816++;
}

void decorUpdate(Mario *m)
{
	decorTick();
	if (wave && !game.paused && !game.playpause) {
		if (++waveFrame > WAVE_FRAMES)
			waveFrame = 0;
		// its onEnterFrame: hitTest(Char.charClip.body), the clip's box
		float wx, wy, s, b[4];
		wavePlace(&wx, &wy, &s);
		const float *in = decor_sprite_info[DS_WAVE];
		float x0 = wx + in[0] * s, x1 = wx - in[0] * s;
		float y0 = 0.05f + WAVE_YSCALE * (wy + in[1] * s), y1 = 0.05f + WAVE_YSCALE * wy;
		if (!game.invincible && !game.invisible && marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]) &&
		    b[0] <= x1 && b[2] >= x0 && b[1] <= y1 && b[3] >= y0) {
			m->xspeed -= 2;
			m->xspeed *= 0.8f;
		}
	}
}

// a picture of decor.t3x, its origin at (x, y) on the screen
static void piece(int id, float x, float y, float sx, float sy, float alpha)
{
	if (!sheet || alpha <= 0)
		return;
	const float *in = decor_sprite_info[id];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, id);
	float k = 1 / in[2];
	C2D_DrawParams dp = {
		{ x, y, img.subtex->width * sx * k, img.subtex->height * sy * k },
		{ -in[0] * sx, -in[1] * sy }, 0.5f, 0
	};
	if (alpha >= 0.999f) {
		C2D_DrawImage(img, &dp, NULL);
	} else {
		C2D_ImageTint t;
		C2D_AlphaImageTint(&t, alpha);
		C2D_DrawImage(img, &dp, &t);
	}
}

void decorDrawBack(float camX, float camY)
{
	// "Castle Flag - 1", "- 2", "- 1" upside down, "- 2"
	static const int pictures[4] = { DS_FLAG_1, DS_FLAG_2, DS_FLAG_3, DS_FLAG_2 };
	for (int i = 0; i < flagCount; i++) {
		const DecorFlag *f = flags[i].f;
		piece(pictures[flags[i].frame / 3], floorf(f->x + originX - camX + 0.5f), floorf(f->y + originY - camY + 0.5f), f->xscale, 1, 1);
	}
	if (castle && lightFrame >= 2) {
		// s._xscale = s._yscale = (TotalStars*100/64)/2 + 25;
		// s._alpha = ((TotalStars*100/64 + 25)/1.5) + 40
		float stars = game.shines * 100 / 64.0f;
		float scale = (stars / 2 + 25) / 100, alpha = fminf((stars + 25) / 1.5f + 40, 100);
		C2D_ImageTint t;
		C2D_AlphaImageTint(&t, alpha / 100);
		objectsDrawSpriteEx(obj_anim_light[0], LIGHT_X + originX - camX, LIGHT_Y + originY - camY, scale, scale, lightRot,
		                    alpha < 100 ? &t : NULL);
	}
}

void decorDrawWater(float camX, float camY)
{
	if (!wave)
		return;
	float wx, wy, s;
	wavePlace(&wx, &wy, &s);
	piece(DS_WAVE, wx + originX - camX, 0.05f + WAVE_YSCALE * wy + originY - camY, s, s * WAVE_YSCALE, 1);
}

void decorDrawFront(float camX, float camY)
{
	if (!bubbles)
		return;
	for (int i = 0; i < MAX_BUBBLES; i++) {
		const Bubble *b = &bubble[i];
		if (b->on)
			piece(DS_BUBBLE, BUBBLES_X + b->x + originX - camX, BUBBLES_Y + b->y + originY - camY, b->scale, b->scale,
			      fminf(b->alpha, 100) / 100);
	}
}

// a picture of decor816.t3x, its origin at (x, y) on the screen, scaled and turned (degrees)
static void piece816(int id, float x, float y, float sc, float angle)
{
	const float *in = decor816_sprite_info[id];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet816, id);
	float k = sc / in[2];
	C2D_DrawParams dp = {
		{ x, y, img.subtex->width * k, img.subtex->height * k },
		{ -in[0] * sc, -in[1] * sc }, 0.5f, angle * (float)M_PI / 180
	};
	C2D_DrawImage(img, &dp, NULL);
}

void decorDrawBg816(float ox, float oy)
{
	if (!bg816 || !sheet816)
		return;
	int f = frame816;
	for (int i = 0; i < 3; i++)
		piece816(D8_GOOP + f % D8_GOOP_FRAMES, ox + goops[i].x, oy + goops[i].y, 1, fmodf(goops[i].turn * f, 360));
	piece816(D8_ORB, ox - 7.15f, oy + 136.7f, 1, 0);
	piece816(D8_RAYS + f % D8_RAYS_FRAMES, ox - 6.9f, oy + 94.75f, 1, 0);
	piece816(D8_LASER + f % D8_LASER_FRAMES, ox - 6.9f, oy + 94.75f, 1, 0);
	piece816(D8_LIGHT, ox - 7, oy + 136.85f, 1, fmodf(5.0f * f, 360));
}
