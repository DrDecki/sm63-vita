// Bowser's castle (course 8): see castle8.h.
//
// "8-Bowsers Keys", frame 1: stop(); gotoAndStop(key) shows the key ("lvl8keyA"
// to "lvl8keyD", the same red key); its onEnterFrame, once count > 3 and Mario
// is on the ground, takes it when his body (or the point 15 over his feet) is
// in its box (a Blank Movieclip 0.283 x 1.904 at its origin): attackFrame =
// "Item" with a heldItemMessage that depends on the keys he had, _root[key] =
// true, gotoAndStop(6) (empty). Two "Shine Light Effect"s turn behind it
// (_rotation += 2 and -= 1.5, the second at 45 degrees, 1.739 times as big).
#include <citro2d.h>
#include <math.h>
#include <string.h>
#include "castle8.h"
#include "edges.h"
#include "camera.h"
#include "cannon.h"
#include "castle.h"
#include "castle8_sprites.h"
#include "collision.h"
#include "game.h"
#include "params.h"
#include "sling.h"
#include "bc3_anim.h"
#include "bcplat.h"

#define MAX_KEYS 4
#define MAX_DIPS 8

// "Triangle Dipping PL" (8-4, 8-9), frame 1: cosine = -0.5, tall = 0.3, speed =
// 0.04 by default; Yoffstart frames played ahead; it attaches a
// "TriangleDippingPLGround" to Platforms. onEnterFrame, unless paused or held:
// cosine += speed, currentspeedY = cos(cosine) * tall, _y += currentspeedY,
// _y -= (_y - saveY) / 50; then its ground (still where it was) carries Mario
// down or up by currentspeedY while it has his point 3 below his feet in its
// box (hitTest without the shape flag) and yspeed > -3 (once he leaves it,
// yspeed += currentspeedY), and moves to the clip.
typedef struct {
	float x, y, saveY, cosine, tall, speed, cur;
	bool landed;
	int shape;
} Dip;

static Dip dips[MAX_DIPS];
static int dipCount;

typedef struct {
	float x, y;
	int bit;         // lvl8keyA = 1, B = 2, C = 4, D = 8
	bool there;
	int count;
} Key;

static Key keys[MAX_KEYS];
static int keyCount;
static float lockX, lockY;  // "8-2LockedCannonGFX"
static bool lock;
static int originX, originY;
static int ticks;           // the 8-2 cannon's onEnterFrame count
static bool cannon82;       // in 8-2, with its cannon
static float lightAngle;    // the first light; the second turns at -3/4 of its speed
static C2D_SpriteSheet sheet;

// BC-3's scenery (tools/export_bc3.py), all in BackGFX, whose origin is the room's:
// - "BC-3BackGFXTint" (its "Tint" layer, under everything else, 40 % darker):
//   "BC-3BAckGFXTint Tower Falling" at (-60.45, -17.75) plays from the start to
//   its frame 184 (stop()); "BC-3BackGFXTint Towerhgsdgnhnhn" at (-953.05,
//   18.15) waits on frame 0 until Char._x - BackGFX._x < -750, then plays to 196
//   (a meteor hits it). Both stop while the game is paused.
// - "BC-3SlingStar" (sst1, at (-2999.5, 24.65)): frame 0 hidden; the Sling Star's
//   fling plays it, frames 1 to 80 show "BC-3EndTower" falling while its path
//   carries Mario (sling.c), then it goes back to frame 0.
static bool bc3;
static int fallFrame, hitFrame, endFrame;
static C2D_SpriteSheet bc3Sheet;
#define CLIP(n) bc3_##n##_parts, bc3_##n##_frames, (int)(sizeof bc3_##n##_frames / sizeof bc3_##n##_frames[0] - 1)
static const struct { const AnimPart *parts; const unsigned short *frames; int count; float x, y; } bc3Clips[] = {
	{CLIP(fall), -60.45f, -17.75f},
	{CLIP(hit), -953.05f, 18.15f},
	{CLIP(end), -2999.5f, 24.65f},
};

int castle8Keys(void)
{
	int n = 0;
	for (int i = 0; i < 4; i++)
		n += (game.lvl8Keys >> i) & 1;
	return n;
}

// "BC-Side Lava" (BC-1 to BC-3, in CamEdge and in Edge): a wall of lava 277 wide
// from x -96 of its place, coming from the right at 1.5 pixels a frame
// (_x -= 1.5 unless PauseGame or playpause). Its left side, room code x, when
// the room starts: the view can't go past the CamEdge one, Mario falls out of
// the course past the Edge one
static const struct { const char *room; float cam, edge; } sideLava[] = {
	{"BC-1", 331.05f - 96, 459.05f - 96},
	{"BC-2", 251.95f - 96, 366.15f - 96},
	{"BC-3", 251.95f - 96, 366.15f - 96},
};
static int sideLavaRoom = -1;
static float sideLavaMoved;

bool castle8ViewRight(float *x)
{
	if (sideLavaRoom < 0)
		return false;
	*x = sideLava[sideLavaRoom].cam - sideLavaMoved;
	return true;
}

bool castle8SideLavaHit(float x, float y)
{
	(void)y; // the shape is 1730 high, the whole room
	return sideLavaRoom >= 0 && x >= sideLava[sideLavaRoom].edge - sideLavaMoved;
}

bool castle8Init(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	sideLavaRoom = -1;
	sideLavaMoved = 0;
	for (int i = 0; i < (int)(sizeof(sideLava) / sizeof(sideLava[0])); i++)
		if (!strcmp(room->id, sideLava[i].room))
			sideLavaRoom = i;
	keyCount = dipCount = 0;
	lock = cannon82 = false;
	ticks = 0;
	lightAngle = 0;
	bc3 = !strcmp(room->id, "BC-3");
	fallFrame = hitFrame = endFrame = 0;
	if (bc3 && !bc3Sheet)
		bc3Sheet = C2D_SpriteSheetLoad("romfs:/gfx/bc3anim.t3x");
	else if (!bc3 && bc3Sheet) {
		C2D_SpriteSheetFree(bc3Sheet);
		bc3Sheet = NULL;
	}
	if (bc3 && !bc3Sheet)
		return false;
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		float x = e->x - originX, y = e->y - originY;
		if (e->kind == ENT_KEY8 && keyCount < MAX_KEYS) {
			int bit = 0;
			for (int b = 0; b < 4; b++)
				if (paramIs(e->text, "key", (const char *[]){"lvl8keyA", "lvl8keyB", "lvl8keyC", "lvl8keyD"}[b], false))
					bit = 1 << b;
			if (!bit)
				continue;
			keys[keyCount++] = (Key){ x, y, bit, !(game.lvl8Keys & bit), 0 };
		} else if (e->kind == ENT_CANNON_LOCK) {
			lock = true;
			lockX = x;
			lockY = y;
		} else if (e->kind == ENT_CANNON && paramFind(e->text, "keycount")) {
			cannon82 = true;
		} else if (e->kind == ENT_DIP_PL && dipCount < MAX_DIPS) {
			Dip *d = &dips[dipCount++];
			const char *p = e->text;
			*d = (Dip){ x, y, y, paramNum(p, "cosine", -0.5f), paramNum(p, "tall", 0.3f), paramNum(p, "speed", 0.04f), 0, false, -1 };
			int ahead = (int)paramNum(p, "Yoffstart", 0);
			for (int k = 0; k < ahead; k++) {
				d->cosine += d->speed;
				d->y += cosf(d->cosine) * d->tall;
				d->y -= (d->y - d->saveY) / 50;
			}
			d->shape = colAddShape(&mask_dip_pl, false);
			colPlaceShape(d->shape, d->x, d->y, 0, 1, 1);
		}
	}
	// "8-2 Ground", frame 1: if (keycount >= 2) nextFrame(); its frame 2 takes out
	// the block over the cannon (the room's mask is frame 2)
	if (cannon82 && castle8Keys() < 2)
		colAddRect(-17, -674, 16, -654);
	if (!bcplatInit(room))
		return false;
	bool need = keyCount || lock || dipCount;
	if (need && !sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/castle8.t3x");
	else if (!need && sheet) {
		C2D_SpriteSheetFree(sheet);
		sheet = NULL;
	}
	return !need || sheet;
}

void castle8Exit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	if (bc3Sheet)
		C2D_SpriteSheetFree(bc3Sheet);
	bc3Sheet = NULL;
	bc3 = false;
	keyCount = dipCount = 0;
	lock = cannon82 = false;
	bcplatExit();
}

static bool boxes(const float *a, const float *b)
{
	return a[0] <= b[2] && a[2] >= b[0] && a[1] <= b[3] && a[3] >= b[1];
}

static void keyUpdate(Key *k, Mario *m)
{
	if (!k->there)
		return;
	if (k->count <= 3 || m->air) {
		k->count++;
		return;
	}
	float box[4] = {k->x - 26.5f * 0.283f, k->y - 8 * 1.904f, k->x + 26.5f * 0.283f, k->y + 8 * 1.904f}, mb[4];
	bool hit = marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(box, mb);
	if (!hit && !(m->x >= box[0] && m->x <= box[2] && m->y - 15 >= box[1] && m->y - 15 <= box[3]))
		return;
	if (!(game.lvl8Keys & k->bit)) {
		// attackFrame = "Item" with heldItemMessage (the port: the message, Mario still)
		static const char *const text[] = {
			"You have 1 of Bowser's Keys!  There should be 3 more inside the Main Hall!",
			"You have 2 Bowser Keys!  The Cannon is now unlocked!  Use it to reach the upper story!",
			"You have 3 Bowser Keys!  One more!",
			"You have all 4 Bowser Keys!",
		};
		castleDoorMessage(text[castle8Keys()], m->x, m);
	}
	game.lvl8Keys |= k->bit;
	k->there = false;
}

static void dipUpdate(Dip *d, Mario *m)
{
	d->cosine += d->speed;
	d->cur = cosf(d->cosine) * d->tall;
	d->y += d->cur;
	d->y -= (d->y - d->saveY) / 50;
	if (colShapeBoxHit(d->shape, m->x, m->y + d->cur + 3) && m->yspeed > -3) {
		m->y += d->cur;
		d->landed = true;
	} else {
		if (d->landed)
			m->yspeed += d->cur;
		d->landed = false;
	}
	colPlaceShape(d->shape, d->x, d->y, 0, 1, 1);
}

void castle8Update(Mario *m)
{
	if (game.paused)
		return;
	if (sideLavaRoom >= 0 && !game.playpause)
		sideLavaMoved += 1.5f;
	if (bc3) {
		if (fallFrame < 184)
			fallFrame++;
		if (hitFrame || m->x < -750)
			if (hitFrame < 196)
				hitFrame++;
	}
	if (!game.playpause)
		for (int i = 0; i < dipCount; i++)
			dipUpdate(&dips[i], m);
	bcplatUpdate(m);
	lightAngle += 2;
	for (int i = 0; i < keyCount; i++)
		keyUpdate(&keys[i], m);
	// "8-2 CamEdge": onEnterFrame, gotoAndStop(2) while Char's attackFrame is "none"
	// (in the cannon), else 1; its frame 2 has a block over the cannon
	if (cannon82)
		edgesSetFrame(m->action == ACT_WARP ? 2 : 1);
	// the cannon's onEnterFrame: if (keycount >= 2 && count > 12) cannonsetup = true
	// (its keycount is counted once, when the room starts)
	if (cannon82 && !game.cannon82Open && ++ticks > 12 && castle8Keys() >= 2) {
		game.cannon82Open = true;
		cannonsSetup();
	}
}

static void drawSprite(int idx, float x, float y, float s, float angle)
{
	const SpriteFrame *f = &castle8_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->image);
	C2D_DrawParams p = {{x, y, img.subtex->width * s, img.subtex->height * s}, {-f->x * s, -f->y * s}, 0.5f, angle};
	C2D_DrawImage(img, &p, NULL);
}

// a clip of bc3_anim.h on frame f, its origin at (x, y) in the room
static void drawBc3(int c, int f, float camX, float camY)
{
	if (!bc3Sheet || f < 0 || f >= bc3Clips[c].count)
		return;
	float ox = bc3Clips[c].x + originX - camX, oy = bc3Clips[c].y + originY - camY;
	for (int i = bc3Clips[c].frames[f]; i < bc3Clips[c].frames[f + 1]; i++) {
		const AnimPart *p = &bc3Clips[c].parts[i];
		C2D_Image img = C2D_SpriteSheetGetImage(bc3Sheet, p->piece);
		float sx = hypotf(p->a, p->b), det = p->a * p->d - p->b * p->c;
		float sy = sx > 0 ? det / sx : 0;
		float w = img.subtex->width * sx, h = img.subtex->height * sy;
		float px = ox + p->tx, py = oy + p->ty, rr = fabsf(w) + fabsf(h);
		if (viewOutside(px, py, rr, rr, rr, rr))
			continue;
		C2D_DrawParams dp = {{px, py, w, h}, {animFlipCenter(w), animFlipCenter(h)}, 0.5f, atan2f(p->b, p->a)};
		if (p->alpha >= 0.999f) {
			C2D_DrawImage(img, &dp, NULL);
		} else {
			C2D_ImageTint t;
			C2D_AlphaImageTint(&t, p->alpha);
			C2D_DrawImage(img, &dp, &t);
		}
	}
}

void castle8DrawBack(float camX, float camY)
{
	if (bc3) {
		drawBc3(0, fallFrame, camX, camY);
		drawBc3(1, hitFrame, camX, camY);
	}
	bcplatDraw(camX, camY, false);
}

void castle8DrawFrontGFX(float camX, float camY)
{
	bcplatDraw(camX, camY, true);
}

void castle8Draw(float camX, float camY)
{
	if (bc3) {
		// the paths frame is sst1's (it stops with the game as well)
		endFrame = slingPathFrame();
		if (endFrame > 0)
			drawBc3(2, endFrame, camX, camY);
	}
	if (!sheet)
		return;
	for (int i = 0; i < dipCount; i++) {
		float x = floorf(dips[i].x + originX - camX), y = floorf(dips[i].y + originY - camY);
		if (!viewOutside(x, y, 80, 30, 80, 30))
			drawSprite(castle8_anim_dip[0], x, y, 1, 0);
	}
	for (int i = 0; i < keyCount; i++) {
		const Key *k = &keys[i];
		float x = floorf(k->x + originX - camX), y = floorf(k->y + originY - camY);
		if (!k->there || viewOutside(x, y, 120, 120, 120, 120))
			continue;
		int n = k->bit == 1 ? 0 : k->bit == 2 ? 1 : k->bit == 4 ? 2 : 3;
		drawSprite(castle8_anim_key[n], x, y, 1, 0);
		// Layer 2 (over the key): the lights
		const float rad = (float)M_PI / 180;
		drawSprite(castle8_anim_light[0], x, y, 1, lightAngle * rad);
		drawSprite(castle8_anim_light[0], x, y, 1.739f, (45 - lightAngle * 0.75f) * rad);
	}
}

void castle8DrawFront(float camX, float camY)
{
	if (!sheet || !lock)
		return;
	float x = floorf(lockX + originX - camX), y = floorf(lockY + originY - camY);
	int keys8 = castle8Keys();
	if (!viewOutside(x, y, 40, 40, 40, 40))
		drawSprite(castle8_anim_lock[keys8 > 4 ? 4 : keys8], x, y, 1, 0);
}
