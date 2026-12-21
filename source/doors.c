// The castle's doors: see doors.h.
//
// "Main Door Clip", once Up is pressed in front of it: gotoAndPlay("play")
// (frame 4); the doors open on frames 9 to 15, the sound "DoorClose" plays on
// frame 13, they close on 33 to 39 and it stops on 45. Its scripts pull Mario
// to its middle from frame 4 to 17 (world.c does that).
//
// "8-Front Door Animation" (Bowser's castle): Up in front of it, its frame 2
// does play(); its two leaves ("Bowser Door Super Large") turn on their hinges from
// frame 2 to 49, stays open, and shuts from 62 to 78. "Door - Creak" on frame 3,
// "BowserStep" on 78. Its "box" pulls Mario to its middle from frame 3 to 18
// (world.c).
//
// "Star Door" (the castle's doors with a star): the closed door is in the
// room's tiles; from "play" (frame 4) its two halves slide apart up to frame
// 17, stay open, and close again from 23 to 37, then the clip goes back to its
// first frame (gotoAndStop(4), closed). No sound.

#include <math.h>
#include <string.h>
#include "doors.h"
#include "camera.h"
#include "castle.h"
#include "door_sprites.h"
#include "game.h"
#include "params.h"
#include "sfx.h"

#define MAX_DOORS 64
#define DOOR_SOUND_AT 13

typedef struct {
	int x, y;
	float sx, sy;     // the placement's scale, negative when mirrored
	const short *anim;
	int lock;         // the lock's picture (keytype), -1 for none
	float alpha;
	bool front;
	bool star;        // a "Star Door": drawn only while it opens (no sound in the original)
	bool metal;       // doortype 4: "door-metal" instead of "DoorClose"
	bool big;         // "8-Front Door Animation": frame is its own (2 when closed)
	int frame;        // of the animation tables, -1 while it stands closed
} Door;

static Door doors[MAX_DOORS];
static int doorCount;
static void loadLuigi(void);
static C2D_SpriteSheet sheet, starSheet, luigiSheet; // luigiSheet: gfx/ldoors, when Luigi plays

static const short *doorAnim(int type)
{
	static const short *const anims[] = { door_anim_door1, door_anim_door2, door_anim_door3,
	                                      door_anim_door4, door_anim_door5, door_anim_door6 };
	if (type < 1 || type > 6)
		type = 1;
	return anims[type - 1];
}

void doorsInit(const Room *r)
{
	doorCount = 0;
	for (int i = 0; r && i < r->entity_count && doorCount < MAX_DOORS; i++) {
		const RoomEntity *e = &r->entities[i];
		if (e->kind != ENT_DOOR && e->kind != ENT_STAR_DOOR && e->kind != ENT_BIG_DOOR)
			continue;
		const char *p = e->text ? e->text : "";
		Door *d = &doors[doorCount++];
		bool placed = e->m[0] || e->m[1] || e->m[2] || e->m[3];
		d->x = e->x;
		d->y = e->y;
		d->sx = placed ? e->m[0] : 1;
		d->sy = placed ? e->m[3] : 1;
		d->anim = doorAnim((int)paramNum(p, "doortype", 1));
		d->metal = (int)paramNum(p, "doortype", 1) == 4;
		// Door Lock: gotoAndStop(_parent.keytype), "none" by default
		float key = paramNum(p, "keytype", NAN);
		d->lock = key >= 1 && key <= DOOR_LOCK_FRAMES ? (int)key - 1 : -1;
		// the lock stays on an unlocked door too (Main Door Clip frames 1 to 3 and while
		// it opens): keytype 3 is a star, 1 and 2 a keyhole
		d->alpha = paramNum(p, "_alpha", 100) / 100;
		d->front = paramIs(p, "walk", "front", false);
		// Boo's Mansion: the keytype is set for the first star only
		int ml = castleMansionLock(r, e);
		if (ml >= 0)
			d->lock = ml;
		d->star = e->kind == ENT_STAR_DOOR;
		if (d->star) {
			d->anim = door_anim_star;
			d->lock = -1;
		}
		d->big = e->kind == ENT_BIG_DOOR;
		if (d->big) {
			d->lock = -1;
			d->metal = false;
		}
		d->frame = -1;
	}
	// an "Invisible Door" (warp pipes, M1-1's pyramid) draws nothing, but Mario's
	// "Door" and "WarpPipe" frames are here
	bool pipe = false;
	for (int i = 0; r && i < r->warp_count; i++)
		pipe |= r->warps[i].kind == WARP_DOOR;
	bool stars = false;
	for (int i = 0; i < doorCount; i++)
		stars |= doors[i].star;
	if (stars && !starSheet)
		starSheet = C2D_SpriteSheetLoad("romfs:/gfx/stardoor.t3x");
	else if (!stars && starSheet) {
		C2D_SpriteSheetFree(starSheet);
		starSheet = NULL;
	}
	if ((doorCount || pipe) && !sheet)
		doorsNeedSheet();
	else if (!doorCount && !pipe)
		doorsExit();
	else
		loadLuigi();
}

static void loadLuigi(void)
{
	if (game.luigi && !luigiSheet)
		luigiSheet = C2D_SpriteSheetLoad("romfs:/gfx/ldoors.t3x");
	else if (!game.luigi && luigiSheet) {
		C2D_SpriteSheetFree(luigiSheet);
		luigiSheet = NULL;
	}
}

void doorsNeedSheet(void)
{
	if (!sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/doors.t3x");
	loadLuigi();
}

void doorsExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	if (starSheet)
		C2D_SpriteSheetFree(starSheet);
	if (luigiSheet)
		C2D_SpriteSheetFree(luigiSheet);
	sheet = starSheet = luigiSheet = NULL;
	doorCount = 0;
}

void doorsOpen(int x, int y)
{
	// the warp's point and the door's placement may differ by a few pixels
	int best = -1, bestD = 64 * 64;
	for (int i = 0; i < doorCount; i++) {
		int dx = doors[i].x - x, dy = doors[i].y - y, d = dx * dx + dy * dy;
		if (d <= bestD) {
			best = i;
			bestD = d;
		}
	}
	if (best >= 0)
		doors[best].frame = 0;
}

void doorsUpdate(void)
{
	for (int i = 0; i < doorCount; i++) {
		Door *d = &doors[i];
		if (d->frame < 0)
			continue;
		if (d->star) {
			if (++d->frame >= DOOR_STAR_FRAMES)
				d->frame = -1;
			continue;
		}
		if (d->big) {
			if (d->frame < 2)
				d->frame = 2;
			if (d->frame < DOOR_BIG_FRAMES - 1)
				d->frame++;
			if (d->frame == 3)
				sfxPlay(SFX_DOOR_CREAK);
			else if (d->frame == 78)
				sfxPlay(SFX_BOWSER_STEP);
			continue;
		}
		if (d->frame < DOOR_DOOR1_FRAMES - 1)
			d->frame++;
		if (d->frame == DOOR_SOUND_AT - DOOR_ANIM_FIRST)
			sfxPlay(d->metal ? SFX_DOOR_METAL : SFX_DOOR_CLOSE);
	}
}

// a frame of an atlas at (x, y) on the screen, scaled (negative: mirrored)
static void drawFrameOf(C2D_SpriteSheet sheet, const SpriteFrame *frames, int idx, float x, float y, float sx, float sy, float alpha)
{
	if (idx < 0 || !sheet)
		return;
	const SpriteFrame *f = &frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->image);
	float w = img.subtex->width * fabsf(sx), h = img.subtex->height * sy;
	// citro2d mirrors the texture for a negative width but keeps the quad in place
	C2D_DrawParams p = {
		{ floorf(x), floorf(y), sx < 0 ? -w : w, h },
		{ sx < 0 ? f->x * -sx + w : -f->x * sx, -f->y * sy },
		0.5f, 0
	};
	C2D_ImageTint tint;
	if (alpha < 0.999f)
		C2D_AlphaImageTint(&tint, alpha);
	C2D_DrawImage(img, &p, alpha < 0.999f ? &tint : NULL);
}

static void drawFrame(int idx, float x, float y, float sx, float sy, float alpha)
{
	drawFrameOf(sheet, door_frames, idx, x, y, sx, sy, alpha);
}

// "8-Front Door Animation", Layer 3 (under the leaves, on every frame): a dark
// arch (#1A1A1A), what's seen through the open door. Its outline, the curves
// as quadratic Beziers (start, control, end), then the straight sides
static void drawBigArch(float x, float y, float sx, float sy, float alpha)
{
	static const float q[4][6] = {
		{52.425f, -34.375f, 44.467f, -59.725f, 1.45f, -62},
		{-1.35f, -62.05f, -44.327f, -59.773f, -52.275f, -34.425f},
		{-52.275f, -34.425f, -60.227f, -9.079f, -60.3f, -7.05f},
		{60.3f, -7.925f, 59.353f, -12.302f, 52.425f, -34.375f},
	};
	float px[40], py[40];
	int n = 0;
	for (int c = 0; c < 4; c++) {
		if (c == 3) { // the sides and the bottom, after the left curve
			px[n] = -60.3f; py[n++] = 62.95f;
			px[n] = 60.3f; py[n++] = 62.95f;
		}
		for (int k = 0; k <= 6; k++) {
			float t = k / 6.0f, u = 1 - t;
			px[n] = u * u * q[c][0] + 2 * u * t * q[c][2] + t * t * q[c][4];
			py[n++] = u * u * q[c][1] + 2 * u * t * q[c][3] + t * t * q[c][5];
		}
	}
	u32 col = C2D_Color32(0x1a, 0x1a, 0x1a, (u8)(255 * alpha));
	float cx = x, cy = y + 20 * sy;
	for (int i = 0; i < n; i++) {
		int j = (i + 1) % n;
		C2D_DrawTriangle(cx, cy, col, x + px[i] * sx, y + py[i] * sy, col, x + px[j] * sx, y + py[j] * sy, col, 0.5f);
	}
}

void doorsDraw(int camX, int camY, bool front)
{
	for (int i = 0; i < doorCount; i++) {
		const Door *d = &doors[i];
		if (d->front != front || (d->star && d->frame < 0))
			continue;
		float x = d->x - camX, y = d->y - camY;
		if (viewOutside(x, y, 64 * fabsf(d->sx) + 64, 96 * d->sy + 32, 64 * fabsf(d->sx) + 64, 96 * d->sy + 32))
			continue;
		if (d->big) {
			// its two leaves, each turning on its own hinge (the right one mirrored)
			int f = d->frame < 0 ? 2 : d->frame;
			drawBigArch(x, y, fabsf(d->sx), d->sy, d->alpha);
			if (fabsf(door_big_a1[f]) > 0.005f)
				drawFrame(door_anim_bigpic[0], x + door_big_tx1[f] * d->sx, y, door_big_a1[f] * d->sx, d->sy, d->alpha);
			if (fabsf(door_big_a2[f]) > 0.005f)
				drawFrame(door_anim_bigpic[0], x + door_big_tx2[f] * d->sx, y, door_big_a2[f] * d->sx, d->sy, d->alpha);
			continue;
		}
		if (d->star) {
			// the pictures are at DOOR_STAR_SCALE
			drawFrameOf(starSheet, stardoor_frames, d->anim[d->frame], x, y, d->sx / DOOR_STAR_SCALE,
			            d->sy / DOOR_STAR_SCALE, d->alpha);
			continue;
		}
		drawFrame(d->anim[d->frame < 0 ? 0 : d->frame], x, y, d->sx, d->sy, d->alpha);
		// the lock turns with the door: motion tweens from frame 9 to 15 (a 1.005 ->
		// 0.272, x + 6.1: edge-on), gone while it's open (16 to 32), and back from 33 to 39
		int f = d->frame < 0 ? 0 : d->frame + DOOR_ANIM_FIRST;
		if (d->lock >= 0 && (f < 16 || f > 32)) {
			float u = f >= 9 && f <= 15 ? (f - 9) / 6.0f : f >= 33 && f <= 39 ? (39 - f) / 6.0f : 0;
			float a = 1 + (0.272f / 1.005f - 1) * u;
			drawFrame(door_anim_lock[d->lock], x + 6.1f * u * d->sx, y, d->sx * a, d->sy, d->alpha);
		}
	}
}

int doorsMarioFrames(MarioAnim a)
{
	// "Mario Unlock Door": done = true on frame 31, or 83 after "Item" (32)
	if (a == MARIO_ANIM_BIGDOOR)
		return DOOR_BIGDOOR_NONE_FRAMES;
	return a == MARIO_ANIM_DOOR ? DOOR_DOOR_NONE_FRAMES : a == MARIO_ANIM_PIPE ? DOOR_PIPE_NONE_FRAMES :
	       a == MARIO_ANIM_EXIT ? DOOR_EXIT_NONE_FRAMES : a == MARIO_ANIM_UNLOCK ? DOOR_UNLOCK_NONE_FRAMES
	                                                                            : DOOR_PAINTING_NONE_FRAMES;
}

static int unlockItem = -1;

void doorsUnlockItem(int item)
{
	unlockItem = item;
}

// "Mario Item Clip": the item, and for the keys two "Shine Light Effect" (tinted) that
// turn over it: _rotation += 2 (scale 1), and -= 1.5 (scale 1.738, from 45 degrees)
static void drawItem(int frame, float x, float y, float flip)
{
	const float *p = door_item_place[frame];
	if (unlockItem < 0 || unlockItem >= (int)(sizeof(door_anim_item) / sizeof(door_anim_item[0])) || p[0] <= 0)
		return;
	float s = p[0], ix = x + flip * p[1], iy = y + p[2];
	drawFrame(door_anim_item[unlockItem], ix, iy, flip * s, s, 1);
	if (unlockItem > 7 || !sheet)
		return;
	static const u32 tints[3][2] = { { 0xFF9900, 0xFFFF00 }, { 0x9900FF, 0x000000 }, { 0xFF0000, 0x000000 } };
	const u32 *tint = tints[unlockItem < 2 ? 0 : unlockItem < 4 ? 1 : 2];
	const SpriteFrame *f = &door_frames[door_anim_itemlight[0]];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->image);
	int k = frame - 32;
	for (int i = 0; i < 2; i++) {
		float sc = s * (i ? 1.738f : 1), deg = i ? 45 - 1.5f * k : 2.0f * k;
		C2D_DrawParams dp = {
			{ ix, iy, img.subtex->width * sc, img.subtex->height * sc },
			{ -f->x * sc, -f->y * sc },
			0.5f, flip * deg * (float)M_PI / 180
		};
		C2D_ImageTint t;
		u32 c = tint[i];
		C2D_PlainImageTint(&t, C2D_Color32(c >> 16, c >> 8 & 0xFF, c & 0xFF, 255), 1);
		C2D_DrawImage(img, &dp, &t);
	}
}

int doorsMarioNext(MarioAnim a, int f, bool fludd)
{
	f++;
	// "Mario (none) door" and "Mario WarpPipe Clip" frame 2, "Mario (none) Painting"
	// frame 3 (counting from 1): gotoAndPlay(_currentframe + 3) with FLUDD on
	if (fludd && f == (a == MARIO_ANIM_PAINTING ? 2 : 1))
		f = 4;
	return f < doorsMarioFrames(a) ? f : doorsMarioFrames(a) - 1;
}

void doorsDrawMario(const Mario *m, MarioAnim a, int frame, float camX, float camY)
{
	bool hover = m->fludd != FLUDD_NONE;
	// Luigi's own clips ("Luigi Door", "Luigi Painting"...); the original shows
	// "Mario Unlock Door" for him too
	const short *anim = game.luigi && a != MARIO_ANIM_UNLOCK
	                  ? (a == MARIO_ANIM_BIGDOOR ? (hover ? door_anim_lbigdoor_hover : door_anim_lbigdoor_none)
	                  : a == MARIO_ANIM_DOOR ? (hover ? door_anim_ldoor_hover : door_anim_ldoor_none)
	                  : a == MARIO_ANIM_PIPE ? (hover ? door_anim_lpipe_hover : door_anim_lpipe_none)
	                  : a == MARIO_ANIM_EXIT ? door_anim_lexit_none
	                                         : (hover ? door_anim_lpainting_hover : door_anim_lpainting_none))
	                  : a == MARIO_ANIM_BIGDOOR ? (hover ? door_anim_bigdoor_hover : door_anim_bigdoor_none)
	                  : a == MARIO_ANIM_DOOR ? (hover ? door_anim_door_hover : door_anim_door_none)
	                  : a == MARIO_ANIM_PIPE ? (hover ? door_anim_pipe_hover : door_anim_pipe_none)
	                  : a == MARIO_ANIM_EXIT ? door_anim_exit_none
	                  : a == MARIO_ANIM_UNLOCK ? (hover ? door_anim_unlock_hover : door_anim_unlock_none)
	                                         : (hover ? door_anim_painting_hover : door_anim_painting_none);
	if (frame < 0 || frame >= doorsMarioFrames(a) || anim[frame] < 0)
		return;
	// the art faces left; mario.facing is 1 when he faces left
	if (game.luigi && a != MARIO_ANIM_UNLOCK) {
		loadLuigi();
		drawFrameOf(luigiSheet, ldoor_frames, anim[frame], m->x - camX, m->y - camY, m->facing > 0 ? 1 : -1, 1, 1);
	} else
		drawFrame(anim[frame], m->x - camX, m->y - camY, m->facing > 0 ? 1 : -1, 1, 1);
	if (a == MARIO_ANIM_UNLOCK)
		drawItem(frame, m->x - camX, m->y - camY, m->facing > 0 ? 1 : -1);
}
