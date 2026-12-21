// "Water Code" (Effects/Water): a wave made of points on springs ("Ocean" by Jim
// Bumgardner, in the original), filled down to WaterDeepness. Its frame 1 makes
// the points (makeWave) and its onEnterFrame (simWave) shakes them a little,
// lets Mario stir them, moves them and draws the shape again. Course.Water's
// hitTest() goes by that shape, so the surface Mario swims under moves with it.

#include <citro2d.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "water.h"
#include "game.h"
#include "ldlevel.h"
#include "splash_sprites.h"

#define MAX_BODIES 32 // a Level Designer level's; 8 in the rooms
#define TURB_PROB 0.1f
#define DAMP 0.85f

typedef struct {
	float x, y, fx, fy, vx, vy, restLen;
} WavePoint;

typedef struct {
	const WaterDef *def;
	WavePoint *pts;
	int n;
	bool drawn;          // simWave hasn't drawn it yet: nothing there
	float inv[6];        // room -> clip
	float ty;            // the clip's _y: m[5], moved by waterSetLevel
	float x0, y0, x1, y1; // where the shape is, in the clip
} Body;

static Body bodies[MAX_BODIES];
static int bodyCount;

// a "<room>Water" clip that is a plain shape (_alpha = 0 or _visible = false)
// instead of "Water Code" clips: Mario swims in it, the water seen is the room's
// tiles (C-7's room under the star door) or Water Code waves of the FrontGFX that
// only cover its top (3-5; 3-8; 9-10-2: 100 px deep, the shape goes down to 460). Or a
// shape drawn next to Water Code clips, in the Water clip itself (9-04: the pool
// under two 40 px deep waves, #2880D7 at 50 %). The shapes are made of
// rectangles, several rows for one room; color 0: not drawn
typedef struct {
	const char *room;
	float x0, y0, x1, y1;
	u8 r, g, b, a;
} StillWater;
static const StillWater stillWaters[] = {
	{"C-7", 534.45f, 102.55f, 821.45f, 291.5f},
	{"3-5", -2539.25f, -712.65f, -2316.9f, -628.65f},
	// "3-8 Water" (placed at y + 4): the whole pool up to the Shine; the Water Code
	// of the FrontGFX only covers x 40 to 1840
	{"3-8", 34.95f, 198.1f, 2604.65f, 1146.25f},
	{"9-04", 3086.8f, 255.0f, 4571.5f, 943.15f, 40, 128, 215, 128},
	// "9-10-2 Water" (twips / 20)
	{"9-10-2", -1172.1f, 40.5f, -31.15f, 358.05f},
	{"9-10-2", -1732.0f, 98.3f, -1172.1f, 358.05f},
	{"9-10-2", -1732.0f, 358.05f, -852.05f, 374.05f},
	{"9-10-2", -1855.05f, 374.05f, -852.05f, 459.45f},
};
static const StillWater *still;
static int stillCount;
static const RoomCurrents *currents;

#define MAX_EFFECTS 16
enum { FX_SPLASH, FX_BUBBLE };
typedef struct {
	int kind, frame;
	float x, y;
} Effect;
static Effect effects[MAX_EFFECTS];
static int effectCount;
static C2D_SpriteSheet sheet;

static void addEffect(int kind, float x, float y)
{
	if (effectCount < MAX_EFFECTS)
		effects[effectCount++] = (Effect){kind, 0, x, y};
}

void waterSplash(float x, float y)
{
	addEffect(FX_SPLASH, x, y);
}

void waterBubble(float x, float y)
{
	addEffect(FX_BUBBLE, x, y);
}

// they play on their own, then removeMovieClip() (splash: frame 9, bubble: 39)
static void updateEffects(void)
{
	int n = 0;
	for (int i = 0; i < effectCount; i++) {
		Effect *e = &effects[i];
		if (e->kind == FX_BUBBLE)
			e->y -= 3;
		if (++e->frame >= (e->kind == FX_SPLASH ? 9 : 39))
			continue;
		effects[n++] = *e;
	}
	effectCount = n;
}

void waterDrawEffects(float camX, float camY)
{
	if (!effectCount)
		return;
	if (!sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/splash.t3x");
	if (!sheet)
		return;
	for (int i = 0; i < effectCount; i++) {
		const Effect *e = &effects[i];
		const SpriteFrame *sf = &splash_frames[e->kind == FX_SPLASH ? splash_anim_splash[e->frame] : splash_anim_bubble[e->frame]];
		C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, sf->image), floorf(e->x - camX) + sf->x,
		                floorf(e->y - camY) + sf->y, 0.5f, NULL, 1, 1);
	}
}

static float rnd(void)
{
	return rand() / (RAND_MAX + 1.0f);
}

void waterFree(void)
{
	for (int i = 0; i < bodyCount; i++)
		free(bodies[i].pts);
	bodyCount = 0;
}

static void place(Body *b)
{
	const float *m = b->def->m;
	float det = m[0] * m[3] - m[2] * m[1];
	b->inv[0] = m[3] / det;
	b->inv[1] = -m[1] / det;
	b->inv[2] = -m[2] / det;
	b->inv[3] = m[0] / det;
	b->inv[4] = -(b->inv[0] * m[4] + b->inv[2] * b->ty);
	b->inv[5] = -(b->inv[1] * m[4] + b->inv[3] * b->ty);
}

void waterLoad(const char *room)
{
	waterFree();
	effectCount = 0;
	currents = NULL;
	still = NULL;
	stillCount = 0;
	for (unsigned i = 0; i < sizeof(stillWaters) / sizeof(stillWaters[0]); i++)
		if (!strcmp(stillWaters[i].room, room)) {
			if (!still)
				still = &stillWaters[i];
			stillCount++;
		}
	for (int i = 0; i < room_currents_count; i++)
		if (!strcmp(room_currents[i].room, room))
			currents = &room_currents[i];
	const RoomWater *rw = NULL;
	for (int i = 0; i < room_water_count; i++)
		if (!strcmp(room_waters[i].room, room))
			rw = &room_waters[i];
	RoomWater ld = { room };
	if (!rw && (ld.defs = ldWaters(room, &ld.count)))
		rw = &ld;
	if (!rw)
		return;
	for (int i = 0; i < rw->count && bodyCount < MAX_BODIES; i++) {
		const WaterDef *d = &rw->defs[i];
		Body *b = &bodies[bodyCount];
		b->pts = calloc(d->polygons, sizeof(WavePoint));
		if (!b->pts)
			continue;
		b->def = d;
		b->n = d->polygons;
		b->drawn = false;
		// makeWave: segLen = (SW + 100) / kNbrPts, from x = -50
		float from = d->straight ? 0 : -50;
		float seg = (d->length - 2 * from) / b->n;
		for (int k = 0; k < b->n; k++) {
			b->pts[k].x = from + k * seg;
			b->pts[k].restLen = 0.5f * seg;
		}
		b->ty = d->m[5];
		place(b);
		bodyCount++;
	}
}

void waterSetLevel(float dy)
{
	for (int i = 0; i < bodyCount; i++) {
		bodies[i].ty = bodies[i].def->m[5] + dy;
		place(&bodies[i]);
	}
}

bool waterInRoom(void)
{
	return bodyCount > 0 || still;
}

static void simWave(Body *b, const Mario *m)
{
	const WaterDef *d = b->def;
	WavePoint *p = b->pts;
	int n = b->n;
	float rw = d->randomwave;

	// some noise, kept on one point out of ten
	for (int i = 0; i < n; i++) {
		p[i].fy += rnd() * (rw * 2) - rw;
		p[i].fx = 0;
		if (!(rnd() < TURB_PROB))
			p[i].fy = 0;
	}
	// Mario going through the surface fast pushes the point he's at. The points
	// next to it were meant to move too, but their index (mouseI) is undefined.
	if (!d->graphics && fabsf(m->yspeed) > 5 && fabsf(m->y - b->ty) < 20) {
		float X = m->x - d->m[4] + m->xspeed;
		int i = (int)floorf(X / d->length * n + 0.5f);
		if (i >= 0 && i < n) {
			p[i].fy = m->yspeed > 0 ? m->yspeed / 2 : m->yspeed / 3;
			p[i].fx += m->xspeed / 5;
			p[i].fx += m->xspeed / 10 + m->xspeed / 20;
		}
	}
	// springs
	for (int i = 0; i < n - 1; i++) {
		float dx = p[i + 1].x - p[i].x, dy = p[i + 1].y - p[i].y;
		float dist = sqrtf(dx * dx + dy * dy);
		if (dist <= 0)
			continue;
		float f = d->strength * (dist - p[i].restLen);
		float sx = f * dx / dist, sy = f * dy / dist;
		if (i != 0) {
			p[i].fx += sx;
			p[i].fy += sy;
		}
		if (i != n - 2) {
			p[i + 1].fx -= sx;
			p[i + 1].fy -= sy;
		}
	}
	// the ends stay where they are
	b->y0 = fminf(p[0].y, p[n - 1].y);
	for (int i = 1; i < n - 1; i++) {
		p[i].vx = p[i].vx * DAMP + p[i].fx;
		p[i].vy = p[i].vy * DAMP + p[i].fy;
		p[i].x += p[i].vx;
		p[i].y += p[i].vy;
		b->y0 = fminf(b->y0, p[i].y);
	}
	b->x0 = p[0].x;
	b->x1 = p[n - 1].x;
	for (int i = 1; i < n - 1; i++) {
		b->x0 = fminf(b->x0, p[i].x);
		b->x1 = fmaxf(b->x1, p[i].x);
	}
	b->y1 = d->deep;
	b->drawn = true;
}

static float friction(float a, float b, float c)
{
	float d = a > 0 ? 1 : -1;
	a = fabsf(a) - b;
	return (a < 0 ? 0 : a) / c * d;
}

void waterUpdate(Mario *m)
{
	updateEffects();
	// the currents' onClipEvent(enterFrame): hitTest(Char.charClip.body) && Char.Water
	float b[4];
	if (currents && m->inWater && marioBodyBox(m, &b[0], &b[1], &b[2], &b[3])) {
		for (int i = 0; i < currents->count; i++) {
			const WaterCurrent *c = &currents->currents[i];
			if (b[0] > c->x1 || b[2] < c->x0 || b[1] > c->y1 || b[3] < c->y0)
				continue;
			m->xspeed = friction(m->xspeed, c->xa, c->xb) + c->xd;
			m->yspeed = friction(m->yspeed, c->ya, c->yb) + c->yd;
		}
	}
	if (game.paused)
		return;
	for (int i = 0; i < bodyCount; i++)
		// only near Mario: Char._y - (_y + FrontGFX._y) within 1000
		if (fabsf(m->y - bodies[i].ty) < 1000)
			simWave(&bodies[i], m);
}

// the filled shape: the wave, then down to WaterDeepness and back (even-odd)
static bool inside(const Body *b, float x, float y)
{
	const WavePoint *p = b->pts;
	int n = b->n;
	float deep = b->def->deep;
	bool in = false;
	float px = p[n - 1].x, py = p[n - 1].y;
	// closing edges: last point -> (last x, deep) -> (first x, deep) -> first point
	float ex[3] = {p[n - 1].x, p[0].x, p[0].x};
	float ey[3] = {deep, deep, p[0].y};
	for (int k = 0; k < 3; k++) {
		if ((py > y) != (ey[k] > y) && x < px + (y - py) * (ex[k] - px) / (ey[k] - py))
			in = !in;
		px = ex[k];
		py = ey[k];
	}
	for (int i = 1; i < n; i++) {
		float ax = p[i - 1].x, ay = p[i - 1].y, bx = p[i].x, by = p[i].y;
		if ((ay > y) != (by > y) && x < ax + (y - ay) * (bx - ax) / (by - ay))
			in = !in;
	}
	return in;
}

bool waterHit(float x, float y)
{
	for (int i = 0; i < stillCount; i++)
		if (x >= still[i].x0 && x <= still[i].x1 && y >= still[i].y0 && y <= still[i].y1)
			return true;
	for (int i = 0; i < bodyCount; i++) {
		const Body *b = &bodies[i];
		if (!b->drawn || b->def->gas)
			continue;
		float lx = b->inv[0] * x + b->inv[2] * y + b->inv[4];
		float ly = b->inv[1] * x + b->inv[3] * y + b->inv[5];
		if (lx < b->x0 || lx > b->x1 || ly < b->y0 || ly > b->y1)
			continue;
		if (inside(b, lx, ly))
			return true;
	}
	return false;
}

void waterDraw(float camX, float camY, float viewW, float viewH)
{
	// the shapes first: under the Water Code clips of the same layer
	for (int i = 0; i < stillCount; i++) {
		const StillWater *w = &still[i];
		if (!w->a || w->x1 < camX || w->x0 > camX + viewW || w->y1 < camY || w->y0 > camY + viewH)
			continue;
		C2D_DrawRectSolid(w->x0 - camX, w->y0 - camY, 0.5f, w->x1 - w->x0, w->y1 - w->y0,
		                  C2D_Color32(w->r, w->g, w->b, w->a));
	}
	for (int i = 0; i < bodyCount; i++) {
		const Body *b = &bodies[i];
		if (!b->drawn)
			continue;
		const float *m = b->def->m;
		// the shape's corners in the room, to skip it when it's off the view
		float cx[4] = {b->x0, b->x1, b->x0, b->x1}, cy[4] = {b->y0, b->y0, b->y1, b->y1};
		float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
		for (int k = 0; k < 4; k++) {
			float rx = m[0] * cx[k] + m[2] * cy[k] + m[4], ry = m[1] * cx[k] + m[3] * cy[k] + b->ty;
			minX = fminf(minX, rx);
			maxX = fmaxf(maxX, rx);
			minY = fminf(minY, ry);
			maxY = fmaxf(maxY, ry);
		}
		if (maxX < camX || minX > camX + viewW || maxY < camY || minY > camY + viewH)
			continue;

		u32 color = C2D_Color32(b->def->r, b->def->g, b->def->b, b->def->a);
		float deep = b->def->deep;
		const WavePoint *p = b->pts;
		for (int k = 0; k < b->n - 1; k++) {
			float qx[4] = {p[k].x, p[k + 1].x, p[k + 1].x, p[k].x};
			float qy[4] = {p[k].y, p[k + 1].y, deep, deep};
			float sx[4], sy[4];
			for (int v = 0; v < 4; v++) {
				sx[v] = m[0] * qx[v] + m[2] * qy[v] + m[4] - camX;
				sy[v] = m[1] * qx[v] + m[3] * qy[v] + b->ty - camY;
			}
			if (fmaxf(sx[0], sx[1]) < 0 || fminf(sx[0], sx[1]) > viewW)
				continue;
			C2D_DrawTriangle(sx[0], sy[0], color, sx[1], sy[1], color, sx[2], sy[2], color, 0.5f);
			C2D_DrawTriangle(sx[0], sy[0], color, sx[2], sy[2], color, sx[3], sy[3], color, 0.5f);
		}
	}
}
