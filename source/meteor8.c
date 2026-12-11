// "8-Randomized Metoer" (8-13 to 8-16, BC-1 to BC-3, in BackGFX): see meteor8.h.
//
// Frame 2: stop(); _rotation = random(360); rotspeed = (random(10) - 5) / 2;
// speed = 3 + Math.random() * 2;
// _y = -BackGFX._y - 500 - random(500); _x = -BackGFX._x + Math.random() * 1000 - 500;
// the angle to where Mario is then (dx moved by Math.random() * 1000 - 500):
// yspeed = -sin(rot) * speed, xspeed = -cos(rot) * speed; bcount = 100 + random(1000).
// onEnterFrame, unless PauseGame: _rotation += rotspeed, it moves; if its "body"
// (a Lineless Movieclip 0.619 square at (0, 17.5): 35 x 35 around its middle,
// turned with it) hits Mario's body, MarioHit(1, 90, -5, +-7, 7, "") unless he is in
// the Sling Star or Bowser's Jump Spin (attack), then Explode(); Explode() too once
// count++ > bcount.
// Explode(): the sound "Explode9" if Mario is within 500 (x) and 400 (y); three
// "MiniMiniMeteor" at its place; it stops and plays its explosion (frames 3 to
// 50), still hurting Mario on its body (unless paused); frame 51:
// gotoAndStop(3), frame 2 again: a new meteor.
// "MiniMiniMeteor": _xscale, _yscale = random(40) + 80; rot = random(360) (taken
// as radians), rotspeed = random(30) / 2, speed = (random(5) + 5) / 4,
// xspeed = sin(rot) * speed, yspeed = |cos(rot)| * speed, count = random(150);
// onEnterFrame (paused or not): it turns and moves, count++, past 150 _alpha -= 5,
// gone at 0.
//
// The backgrounds of 8-13 ("8-13BG": "8-13BGTint", tinted 60% #333333) and of 8-14 and
// 8-15 ("8-14BG", "8-15BG": "8-14BGTint" at (-32, -140.45) / (-32, 29.55), 50% / 40%)
// hold small meteors, moving whatever happens (no PauseGame test):
// "Mini Meteor Falling" (16 in 8-13BGTint, 4 in 8-14BGTint), Re(): _alpha = 100,
// _xscale, _yscale = random(40) + 80, at (_parent.rex, _parent.rey) ((0, -300), (0, 0)),
// rot = -45 + random(90) degrees, rotspeed = random(15) / 2, speed = (random(5) + 5) / 2,
// xspeed = sin(rot) * speed, yspeed = cos(rot) * speed, count = 0, Break = random(3)
// (== true: 1), breakcount = 160 + random(40); each frame it turns and moves, count++;
// broken past breakcount: three MiniMiniMeteor in _parent, it stops and fades
// (_alpha -= 15, Re() at 0); past 470 it fades the same way. At first Re() then
// count = random(470) and that many moves.
// "Mini Meteor" (15 in 8-14BGTint) the same, but from _parent.Meteor (there is none:
// NaN, the place stays), rot = random(360) taken as radians, breakcount = 60 +
// random(40), it fades past 170; at first count = random(150) moves.
#include <citro2d.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "meteor8.h"
#include "camera.h"
#include "game.h"
#include "meteor8_anim.h"
#include "sfx.h"
#include "world.h"

#define MAX_METEORS 16
#define MAX_BITS 48
#define FRAME_EXPLODE 3
#define FRAME_AGAIN 51
#define DEG ((float)M_PI / 180)

typedef struct {
	float x, y, rot, rotspeed, xspeed, yspeed;
	int count, bcount;
	int frame;      // of the clip: 2 flying, 3 to 50 exploding
} Meteor;

typedef struct {
	float x, y, sx, sy, rot, rotspeed, xspeed, yspeed, alpha;
	int count;
	bool on;
} Bit;

typedef struct {
	float x, y, sx, sy, rot, rotspeed, xspeed, yspeed, alpha;
	int count, breakcount;
	bool fading, mini;
} BgMeteor;

#define MAX_BG 32
#define MAX_BG_BITS 24
static BgMeteor bgm[MAX_BG];
static int bgCount;
static Bit bgBits[MAX_BG_BITS];
static float bgX, bgY, bgRex, bgRey, bgTint; // where the Tint clip is in the background, its rex/rey, tint
static bool bgKeep; // 8-16BG has no rex, rey: x = NaN, the falling ones stay where they are

static Meteor meteors[MAX_METEORS];
static void spawnBits(Bit *arr, int max, float x, float y);
static int meteorCount;
static Bit bits[MAX_BITS];
static int originX, originY;
static C2D_SpriteSheet sheet;

static float frand(void)
{
	return rand() / (RAND_MAX + 1.0f);
}

// Flash's random(n): 0 to n - 1
static int flashRandom(int n)
{
	return rand() % n;
}

// frame 2
static void start(Meteor *t, const Mario *m)
{
	float bx, by;
	worldCourseOffset(&bx, &by); // -BackGFX._x, -BackGFX._y
	t->rot = flashRandom(360);
	t->rotspeed = (flashRandom(10) - 5) / 2.0f;
	float speed = 3 + frand() * 2;
	t->y = by - 500 - flashRandom(500);
	t->x = bx + frand() * 1000 - 500;
	float dy = t->y - m->y, dx = t->x - m->x;
	float r = atan2f(dy, dx + frand() * 1000 - 500);
	t->yspeed = -sinf(r) * speed;
	t->xspeed = -cosf(r) * speed;
	t->bcount = 100 + flashRandom(1000);
	t->count = 0;
	t->frame = 2;
}

// Re()
static void bgRe(BgMeteor *b)
{
	b->alpha = 100;
	b->sx = (flashRandom(40) + 80) / 100.0f;
	b->sy = (flashRandom(40) + 80) / 100.0f;
	float rot, speed;
	b->fading = false;
	if (b->mini) {
		rot = flashRandom(360); // radians
		b->rotspeed = flashRandom(15) / 2.0f;
		speed = (flashRandom(5) + 5) / 2.0f;
	} else {
		if (!bgKeep) {
			b->x = bgRex;
			b->y = bgRey;
		}
		rot = (-45 + flashRandom(90)) * DEG;
		b->rotspeed = flashRandom(15) / 2.0f;
		speed = (flashRandom(5) + 5) / 2.0f;
	}
	b->xspeed = sinf(rot) * speed;
	b->yspeed = cosf(rot) * speed;
	b->count = 0;
	bool brk = flashRandom(3) == 1;
	b->breakcount = brk ? (b->mini ? 60 + flashRandom(40) : 160 + flashRandom(40)) : -1;
}

static void bgAdd(bool mini, float x, float y)
{
	if (bgCount >= MAX_BG)
		return;
	BgMeteor *b = &bgm[bgCount++];
	b->mini = mini;
	b->x = x;
	b->y = y;
	b->rot = 0;
	bgRe(b);
	b->count = flashRandom(mini ? 150 : 470);
	for (int i = 0; i < b->count; i++) {
		b->x += b->xspeed;
		b->y += b->yspeed;
	}
}

static void bgUpdate(void)
{
	for (int i = 0; i < bgCount; i++) {
		BgMeteor *b = &bgm[i];
		if (b->fading) {
			b->alpha -= 15;
			if (b->alpha <= 0)
				bgRe(b);
			continue;
		}
		b->rot += b->rotspeed;
		b->x += b->xspeed;
		b->y += b->yspeed;
		b->count++;
		if (b->breakcount >= 0 && b->count > b->breakcount) {
			spawnBits(bgBits, MAX_BG_BITS, b->x, b->y);
			b->xspeed = b->yspeed = 0;
			b->fading = true;
		}
		if (b->count > (b->mini ? 170 : 470))
			b->fading = true;
	}
	for (int k = 0; k < MAX_BG_BITS; k++) {
		Bit *b = &bgBits[k];
		if (!b->on)
			continue;
		b->rot += b->rotspeed;
		b->x += b->xspeed;
		b->y += b->yspeed;
		if (++b->count > 150)
			b->alpha -= 5;
		if (b->alpha <= 0)
			b->on = false;
	}
}

// 8-14BGTint's "Mini Meteor" copies
static const float minis[15][2] = {
	{-91.95f, 186.1f}, {-91.95f, 206.1f}, {-111.95f, 206.1f}, {-111.95f, 186.1f}, {-111.95f, 166.1f},
	{-91.95f, 166.1f}, {-71.95f, 166.1f}, {-71.95f, 186.1f}, {-71.95f, 206.1f}, {-111.95f, 146.1f},
	{-91.95f, 146.1f}, {-71.95f, 146.1f}, {-111.95f, 126.1f}, {-91.95f, 126.1f}, {-71.95f, 126.1f},
};

static void bgInit(const Room *room)
{
	bgCount = 0;
	for (int k = 0; k < MAX_BG_BITS; k++)
		bgBits[k].on = false;
	bool r13 = !strcmp(room->id, "8-13"), r14 = !strcmp(room->id, "8-14"), r15 = !strcmp(room->id, "8-15");
	bgKeep = false;
	if (!strcmp(room->id, "8-16")) {
		// "8-16BG" itself (no tint): 15 "Mini Meteor" and 4 "Mini Meteor Falling", whose
		// _parent has no rex, rey (they stay where they are put)
		static const float falling[4][2] = { {-24.55f, 69.6f}, {-4.55f, 69.6f}, {-4.55f, 89.6f}, {-24.55f, 89.6f} };
		bgX = bgY = bgTint = 0;
		bgKeep = true;
		for (int i = 0; i < 4; i++)
			bgAdd(false, falling[i][0], falling[i][1]);
		for (int i = 0; i < 15; i++)
			bgAdd(true, -112.05f + 20 * (i % 3), 29.6f + 20 * (i / 3));
		return;
	}
	if (!r13 && !r14 && !r15)
		return;
	bgX = r13 ? 0 : -32;
	bgY = r13 ? 0 : r14 ? -140.45f : 29.55f;
	bgTint = r13 ? 0.6f : r14 ? 0.5f : 0.4f;
	bgRex = 0;
	bgRey = r13 ? -300 : 0;
	for (int i = 0; i < (r13 ? 16 : 4); i++)
		bgAdd(false, bgRex, bgRey);
	if (!r13)
		for (int i = 0; i < 15; i++)
			bgAdd(true, minis[i][0], minis[i][1]);
}

bool meteor8BgOn(void)
{
	return bgCount > 0;
}

bool meteor8Init(const Room *room)
{
	bgInit(room);
	originX = room->origin_x;
	originY = room->origin_y;
	meteorCount = 0;
	for (int i = 0; i < MAX_BITS; i++)
		bits[i].on = false;
	for (int i = 0; i < room->entity_count && meteorCount < MAX_METEORS; i++)
		if (room->entities[i].kind == ENT_METEOR8)
			meteors[meteorCount++].frame = -1; // started on the first update (Mario is there)
	if ((meteorCount || bgCount) && !sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/meteor8anim.t3x");
	else if (!meteorCount && !bgCount && sheet) {
		C2D_SpriteSheetFree(sheet);
		sheet = NULL;
	}
	return !(meteorCount || bgCount) || sheet;
}

void meteor8Exit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	meteorCount = 0;
	bgCount = 0;
}

// its body hits Mario's: the box of the turned 35 x 35 square
static bool hits(const Meteor *t, const Mario *m)
{
	float x0, y0, x1, y1;
	if (!marioBodyBox(m, &x0, &y0, &x1, &y1))
		return false;
	float r = t->rot * DEG, h = 17.5f * (fabsf(cosf(r)) + fabsf(sinf(r)));
	return x0 <= t->x + h && x1 >= t->x - h && y0 <= t->y + h && y1 >= t->y - h;
}

static void hurt(const Meteor *t, Mario *m)
{
	// attackFrame "SlingStar" or "JumpSpin" with attack: nothing
	if (m->action == ACT_SLING || m->action == ACT_JUMPSPIN)
		return;
	marioHit(m, 1, 90, -5, m->x > t->x ? 7 : -7, 7, HIT_VOICE, false);
}

// three "MiniMiniMeteor" at (x, y)
static void spawnBits(Bit *arr, int max, float x, float y)
{
	for (int k = 0, n = 0; k < max && n < 3; k++) {
		if (arr[k].on)
			continue;
		Bit *b = &arr[k];
		b->on = true;
		b->x = x;
		b->y = y;
		b->sx = (flashRandom(40) + 80) / 100.0f;
		b->sy = (flashRandom(40) + 80) / 100.0f;
		float rot = flashRandom(360);
		b->rot = rot;
		b->rotspeed = flashRandom(30) / 2.0f;
		float speed = (flashRandom(5) + 5) / 4.0f;
		b->xspeed = sinf(rot) * speed;
		b->yspeed = fabsf(cosf(rot) * speed);
		b->count = flashRandom(150);
		b->alpha = 100;
		n++;
	}
}

static void explode(Meteor *t, const Mario *m)
{
	if (fabsf(m->x - t->x) < 500 && fabsf(m->y - t->y) < 400)
		sfxPlay(SFX_EXPLODE9);
	spawnBits(bits, MAX_BITS, t->x, t->y);
	t->xspeed = t->yspeed = 0;
	t->frame = FRAME_EXPLODE; // play()
}

void meteor8Update(Mario *m)
{
	bgUpdate();
	for (int k = 0; k < MAX_BITS; k++) {
		Bit *b = &bits[k];
		if (!b->on)
			continue;
		b->rot += b->rotspeed;
		b->x += b->xspeed;
		b->y += b->yspeed;
		if (++b->count > 150)
			b->alpha -= 5;
		if (b->alpha <= 0)
			b->on = false;
	}
	if (game.paused)
		return;
	for (int i = 0; i < meteorCount; i++) {
		Meteor *t = &meteors[i];
		if (t->frame < 0) {
			start(t, m);
			continue;
		}
		if (t->frame == 2) {
			t->rot += t->rotspeed;
			t->x += t->xspeed;
			t->y += t->yspeed;
			if (hits(t, m)) {
				hurt(t, m);
				explode(t, m);
			} else if (t->count++ > t->bcount) {
				explode(t, m);
			}
			continue;
		}
		if (hits(t, m))
			hurt(t, m);
		if (++t->frame >= FRAME_AGAIN)
			start(t, m); // gotoAndStop(3)
	}
}

// a clip of meteor8_anim.h on frame f at (ox, oy) on the screen, turned and scaled,
// tinted k of the way to #333333 (0: not)
static void drawAt(const AnimPart *parts, const unsigned short *frames, int f, float ox, float oy,
                   float sx0, float sy0, float rot, float alpha, float k)
{
	float r = rot * DEG, cr = cosf(r), sr = sinf(r);
	for (int i = frames[f]; i < frames[f + 1]; i++) {
		const AnimPart *p = &parts[i];
		C2D_Image img = C2D_SpriteSheetGetImage(sheet, p->piece);
		// world = R(rot) S(sx0, sy0) part
		float a = p->a * sx0, b = p->b * sy0, cc = p->c * sx0, d = p->d * sy0;
		float tx = p->tx * sx0, ty = p->ty * sy0;
		float A = cr * a - sr * b, B = sr * a + cr * b;
		float C = cr * cc - sr * d, D = sr * cc + cr * d;
		float TX = cr * tx - sr * ty, TY = sr * tx + cr * ty;
		float sx = hypotf(A, B), det = A * D - B * C;
		float sy = sx > 0 ? det / sx : 0;
		float w = img.subtex->width * sx, h = img.subtex->height * sy;
		C2D_DrawParams dp = {{ox + TX, oy + TY, w, h}, {animFlipCenter(w), animFlipCenter(h)}, 0.5f, atan2f(B, A)};
		float al = p->alpha * alpha;
		if (k > 0) {
			C2D_ImageTint t;
			C2D_PlainImageTint(&t, C2D_Color32(0x33, 0x33, 0x33, (u8)(255 * fminf(al, 1))), k);
			C2D_DrawImage(img, &dp, &t);
		} else if (al >= 0.999f) {
			C2D_DrawImage(img, &dp, NULL);
		} else {
			C2D_ImageTint t;
			C2D_AlphaImageTint(&t, al);
			C2D_DrawImage(img, &dp, &t);
		}
	}
}

// the same at (x, y) in the room
static void drawClip(const AnimPart *parts, const unsigned short *frames, int f, float x, float y,
                     float sx0, float sy0, float rot, float alpha, float camX, float camY)
{
	float ox = x + originX - camX, oy = y + originY - camY;
	if (viewOutside(ox, oy, 120, 120, 120, 120))
		return;
	drawAt(parts, frames, f, ox, oy, sx0, sy0, rot, alpha, 0);
}

// the background's meteors: (ox, oy) is where the background clip is on the screen
void meteor8DrawBg(float ox, float oy)
{
	if (!sheet || !bgCount)
		return;
	ox += bgX;
	oy += bgY;
	for (int i = 0; i < bgCount; i++) {
		const BgMeteor *b = &bgm[i];
		drawAt(met8_bg_parts, met8_bg_frames, 0, ox + b->x, oy + b->y, b->sx, b->sy, b->rot, fmaxf(b->alpha, 0) / 100, bgTint);
	}
	for (int k = 0; k < MAX_BG_BITS; k++) {
		const Bit *b = &bgBits[k];
		if (b->on)
			drawAt(met8_mini_parts, met8_mini_frames, 0, ox + b->x, oy + b->y, b->sx, b->sy, b->rot, fminf(b->alpha, 100) / 100, bgTint);
	}
}

void meteor8Draw(float camX, float camY)
{
	if (!sheet)
		return;
	for (int i = 0; i < meteorCount; i++) {
		const Meteor *t = &meteors[i];
		if (t->frame >= 2 && t->frame - 2 < MET8_MET_FRAMES)
			drawClip(met8_met_parts, met8_met_frames, t->frame - 2, t->x, t->y, 1, 1, t->rot, 1, camX, camY);
	}
	for (int k = 0; k < MAX_BITS; k++) {
		const Bit *b = &bits[k];
		if (b->on)
			drawClip(met8_mini_parts, met8_mini_frames, 0, b->x, b->y, b->sx, b->sy, b->rot, fminf(b->alpha, 100) / 100,
			         camX, camY);
	}
}
