// The mini courses' rooms (see minifx.h). Places are those of the ActionScript
// code (the room's origin at 0, 0), from each room's BackGFX and FrontGFX.
#include <math.h>
#include <string.h>
#include <citro2d.h>
#include "minifx.h"
#include "areatext.h"
#include "camera.h"
#include "object_sprites.h"
#include "objects.h"
#include "params.h"
#include "game.h"
#include "world.h"
#include "sfx.h"

#define MAX_SAND 4
#define MAX_FALLS 4

// "M1-2 Sand Clip": a 1493x78 strip of the "Sand" bitmap at 100% (from y 35),
// a gradient above it (y 5-35) and a black line between them; _x += 2 every
// frame, back 32 once it has moved 32. "Sand Clip 2": a 1968x117 strip of the
// bitmap at 150% (from y 15.5); _x -= speed (ty 2: -1.1, 3: 0.5, else 1), back
// 48 once it has moved 48. Neither stops when the game is paused.
typedef struct {
	bool big;
	float x, y, speed, count, alpha;
} Sand;

// Tall Tall Mountain's waterfalls ("6-1 Waterfall Animation 1", "6-1 Water Fall
// Animation 2", "6-1 Waterfall Animation Small"): a group of water sliding down
// inside a 70-wide mask (x -35 to 35; y -597 to 697, the small one -157 to 256),
// 32 in 14 frames (the second 32 in 19, the small one 64 in 14), over and over,
// even while the game is paused. While the game isn't held: Mario's body on it, or his point 15 above his feet in it,
// WaterAmount += 50. The water repeats every 32: one tile (export_waterfall.py)
typedef struct {
	float x, y, top, bottom, step, alpha;
	int frame, frames;
	bool front;
} Fall;

static Fall falls[MAX_FALLS];
static int fallCount;
static C2D_SpriteSheet fallSheet, fenceSheet;

static Sand sands[MAX_SAND];
static int sandCount;
static int originX, originY;
static bool m12;
static bool m25, m25touch, m25first; // 2-5's "The Secret of the Igloo" zone, touched

void miniFxInit(const Room *room)
{
	sandCount = 0;
	originX = room->origin_x;
	originY = room->origin_y;
	m12 = !strcmp(room->id, "M1-2");
	// 2-5 BackGFX frame 2, its Blank Movieclip: onClipEvent(load) CanSwitchFludd = true
	m25 = !strcmp(room->id, "2-5");
	m25touch = false;
	m25first = true;
	// StartChar sets CanSwitchFludd; 8-E2-2 BackGFX (Bowser's fight), frame 1,
	// takes it away (the port also takes away the nozzle he came with: world.c);
	// 7-6's BackGFX, frame 2, too (with Fluddpow = "": world.c), 8-12's and 8-13's (frame 1) and 8-16's (frame 2)
	// and 5-9's, 6-5's, 8-E5-4's and BC-1's
	static const char *const fixed[] = {"8-E2-2", "7-6", "8-12", "8-13", "8-16", "5-9", "6-5", "8-E5-4", "BC-1"};
	game.canSwitchFludd = true;
	for (int i = 0; i < (int)(sizeof(fixed) / sizeof(fixed[0])); i++)
		if (!strcmp(room->id, fixed[i]))
			game.canSwitchFludd = false;
	fallCount = 0;
	for (int i = 0; i < room->entity_count && fallCount < MAX_FALLS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_WATERFALL)
			continue;
		Fall *f = &falls[fallCount++];
		bool small = paramIs(e->text, "fall", "small", false), two = paramIs(e->text, "fall", "2", false);
		f->x = e->x - room->origin_x;
		f->y = e->y - room->origin_y;
		f->top = small ? -157 : -597;
		f->bottom = small ? 256 : 697;
		f->frames = two ? 19 : 14;
		f->step = (small ? 64.0f : 32.0f) / f->frames;
		f->frame = 0;
		f->alpha = paramNum(e->text, "alpha", 1);
		f->front = paramIs(e->text, "front", "true", false);
	}
	bool fence = !strcmp(room->id, "M2-2");
	if (fence && !fenceSheet)
		fenceSheet = C2D_SpriteSheetLoad("romfs:/gfx/m22fence.t3x");
	else if (!fence && fenceSheet) {
		C2D_SpriteSheetFree(fenceSheet);
		fenceSheet = NULL;
	}
	if (fallCount && !fallSheet)
		fallSheet = C2D_SpriteSheetLoad("romfs:/gfx/waterfall.t3x");
	else if (!fallCount && fallSheet) {
		C2D_SpriteSheetFree(fallSheet);
		fallSheet = NULL;
	}
	for (int i = 0; i < room->entity_count && sandCount < MAX_SAND; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_SAND && e->kind != ENT_SAND2)
			continue;
		Sand *s = &sands[sandCount++];
		s->big = e->kind == ENT_SAND2;
		s->x = e->x - room->origin_x;
		s->y = e->y - room->origin_y;
		s->count = 0;
		int ty = (int)paramNum(e->text, "ty", 0);
		s->speed = !s->big ? -2 : ty == 2 ? -1.1f : ty == 3 ? 0.5f : 1;
		// M1-2 FrontGFX: the three "Sand Clip 2" are see-through (alphaMultiplier
		// 0.199, 0.262 and 0.25): the sand's haze, over what's half in the sand
		s->alpha = !s->big ? 1 : ty == 2 ? 0.262f : ty == 3 ? 0.199f : 0.25f;
	}
}

static bool bodyIn(const Mario *m, float x0, float y0, float x1, float y1)
{
	float b[4];
	return marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]) && b[0] <= x1 && b[2] >= x0 && b[1] <= y1 && b[3] >= y0;
}

void miniFxUpdate(Mario *m)
{
	for (int i = 0; i < sandCount; i++) {
		Sand *s = &sands[i];
		float wrap = s->big ? 48 : 32;
		s->count -= s->speed;
		if (s->speed > 0 && s->count <= -wrap)
			s->count += wrap;
		else if (s->speed < 0 && s->count >= wrap)
			s->count -= wrap;
	}
	for (int i = 0; i < fallCount; i++) {
		Fall *f = &falls[i];
		f->frame = (f->frame + 1) % f->frames;
		if (game.paused || game.playpause)
			continue;
		float px = m->x, py = m->y - 15;
		bool point = px >= f->x - 35 && px <= f->x + 35 && py >= f->y + f->top && py <= f->y + f->bottom;
		if (point || bodyIn(m, f->x - 35, f->y + f->top, f->x + 35, f->y + f->bottom))
			m->water += 50; // kept within TOTAL_WATER by mario.c
	}
	// port: put further in than the zone (the debug list puts him at the room's
	// origin, under it): as if he had come through it
	bool spawnedIn = m25 && m25first && m->y > -364.25f;
	m25first = false;
	if (m25 && !m25touch && (spawnedIn || bodyIn(m, -73.75f, -445.75f, 72.65f, -364.25f))) {
		// once Mario is in the igloo: no nozzle, and none can be picked (CanSwitchFludd,
		// the pause menu, X on the star select and the debug list included)
		m25touch = true;
		areaTextCall("Snowman's Land:\nThe Secret of the Igloo");
		game.canSwitchFludd = false;
		m->fludd = FLUDD_NONE;
		sfxPlay(SFX_FLUDD_SWITCH);
	}
	if (!m12)
		return;
	// Blank Movieclips (53x16) of M1-2 BackGFX
	bool live = !game.paused && !game.playpause;
	if (live && bodyIn(m, -1539.2f, -441.4f, -1368.6f, -306.7f))
		m->action = ACT_DIVE; // attack = true, attackFrame = "Dive"
	if (live && bodyIn(m, -848.0f, 18.0f, 627.9f, 85.3f)) {
		m->yspeed *= 0.98f;
		if (m->yspeed > 0)
			m->yspeed *= 0.9f;
	}
	if (live && bodyIn(m, -848.0f, 38.0f, 627.9f, 105.3f)) {
		m->yspeed *= 0.95f;
		if (m->yspeed > 0)
			m->yspeed *= 0.7f;
	}
	// restart2 and restart3: zones.c
}

// a bitmap fill: tiles of size t from (phaseX, phaseY), cut to the rectangle
static void fill(int img, float t, float phaseX, float phaseY, float x0, float y0, float x1, float y1, float alpha)
{
	float vx0 = fmaxf(x0, -t), vy0 = fmaxf(y0, -t), vx1 = fminf(x1, viewW + t), vy1 = fminf(y1, viewH + t);
	if (vx0 >= vx1 || vy0 >= vy1)
		return;
	float sx = phaseX + floorf((vx0 - phaseX) / t) * t, sy = phaseY + floorf((vy0 - phaseY) / t) * t;
	for (float ty = sy; ty < vy1; ty += t)
		for (float tx = sx; tx < vx1; tx += t) {
			float u0 = fmaxf(x0 - tx, 0), v0 = fmaxf(y0 - ty, 0), u1 = fminf(x1 - tx, t), v1 = fminf(y1 - ty, t);
			if (u1 > u0 && v1 > v0)
				objectsDrawSpritePartAlpha(img, tx + u0, ty + v0, u0 / t, v0 / t, u1 / t, v1 / t, alpha);
		}
}

static void drawFalls(bool front, float camX, float camY)
{
	if (!fallSheet)
		return;
	C2D_Image img = C2D_SpriteSheetGetImage(fallSheet, 0);
	C2D_ImageTint tint;
	for (int i = 0; i < fallCount; i++) {
		const Fall *f = &falls[i];
		if (f->front != front)
			continue;
		float x = f->x + originX - camX - 35, y0 = f->y + f->top + originY - camY, y1 = f->y + f->bottom + originY - camY;
		if (x > viewW || x + 70 < 0 || y0 > viewH || y1 < 0)
			continue;
		C2D_AlphaImageTint(&tint, f->alpha);
		// the tiles from the clip's frame: the water moved step * frame down
		float phase = f->y + originY - camY + fmodf(f->step * f->frame, 32);
		float vy0 = fmaxf(y0, -32), vy1 = fminf(y1, viewH + 32);
		for (float ty = phase + floorf((vy0 - phase) / 32) * 32; ty < vy1; ty += 32) {
			float a = fmaxf(y0 - ty, 0), b = fminf(y1 - ty, 32);
			if (b <= a)
				continue;
			Tex3DS_SubTexture sub = *img.subtex;
			const Tex3DS_SubTexture *o = img.subtex;
			sub.top = o->top + (o->bottom - o->top) * a / 32;
			sub.bottom = o->top + (o->bottom - o->top) * b / 32;
			sub.height = (u16)fmaxf(1, roundf((b - a) * 2));
			C2D_Image part = {img.tex, &sub};
			C2D_DrawImageAt(part, x, ty + a, 0.5f, &tint, 0.5f, 0.5f);
		}
	}
}

// under Mario: the BackGFX's waterfalls
void miniFxDrawBack(float camX, float camY)
{
	drawFalls(false, camX, camY);
}

// M2-2's fence, which hides a Silver Star, a Rainbow Star and a Koopa in part: it
// comes after them in BackGFX (tools/export_fence.py)
void miniFxDrawFence(float camX, float camY)
{
	if (fenceSheet)
		C2D_DrawImageAt(C2D_SpriteSheetGetImage(fenceSheet, 0), originX - 664 - camX, originY + 323 - camY, 0.5f, NULL, 1, 1);
}

void miniFxDrawFront(float camX, float camY)
{
	drawFalls(true, camX, camY);
	for (int i = 0; i < sandCount; i++) {
		const Sand *s = &sands[i];
		float x = s->x + s->count + originX - camX, y = s->y + originY - camY;
		if (s->big) {
			fill(obj_anim_sand_big[0], 48, x + 260.7f, y + 74.85f, x - 1005.0f, y + 15.5f, x + 963.1f, y + 132.35f, s->alpha);
			continue;
		}
		fill(obj_anim_sand[0], 32, x + 121.45f, y + 74.55f, x - 903.7f, y + 35, x + 589.75f, y + 112.9f, 1);
		float x0 = fmaxf(x - 903.7f, 0), x1 = fminf(x + 589.75f, viewW);
		if (x0 >= x1)
			continue;
		// the gradient, from the top: #F7CE73 at 0% (y 5), #DEAD52 at 50% (y 19), #CEAD52 at 60% (y 35)
		u32 top = C2D_Color32(0xF7, 0xCE, 0x73, 0), mid = C2D_Color32(0xDE, 0xAD, 0x52, 128),
		    bot = C2D_Color32(0xCE, 0xAD, 0x52, 153);
		C2D_DrawRectangle(x0, y + 5, 0.5f, x1 - x0, 14, top, top, mid, mid);
		C2D_DrawRectangle(x0, y + 19, 0.5f, x1 - x0, 16, mid, mid, bot, bot);
		C2D_DrawRectSolid(x0, y + 34.5f, 0.5f, x1 - x0, 1, C2D_Color32(0, 0, 0, 255));
	}
}
