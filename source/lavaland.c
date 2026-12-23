// Lethal Lava Land's objects: see lavaland.h.

#include <math.h>
#include <string.h>
#include <citro2d.h>
#include "sheets.h"
#include "lavaland.h"
#include "camera.h"
#include "collision.h"
#include "game.h"
#include "params.h"
#include "sfx.h"
#include "readahead.h"
#include "enemies.h"
#include "rooms.h"
#include "music.h"
#include "world.h"
#include "water.h"
#include "cannon.h"
#include <stdlib.h>
#include "lavaland_sprites.h"
#include "galaxy_sprites.h"
#include "block810b.h"
#include "spin65.h"
#include "arch51.h"
#include "mansion_sprites.h"

#define MAX_FLAMES 64
#define MAX_SINKS 72
#define MAX_SKELETONS 72
#define MAX_BONES 96

static C2D_SpriteSheet sheet, sheet2;
static int originX, originY;

// the placement of an instance (a, b, c, d), identity when the room has none
static void placement(const RoomEntity *e, float m[4])
{
	if (e->m[0] == 0 && e->m[1] == 0 && e->m[2] == 0 && e->m[3] == 0) {
		m[0] = 1; m[1] = 0; m[2] = 0; m[3] = 1;
	} else
		memcpy(m, e->m, sizeof(e->m));
}

// ---------- Flame Tower Clip ----------

// frames 0-1: the settings; 2: on (stop), OnWait frames, then 3-8 shrink;
// 9: off (stop), OffWait frames (+ offstart the first time), then 10-20 grow
// back; 21: gotoAndStop(3)
typedef struct {
	float x, y, m[4];
	int frame, count;
	int onWait, offWait, offstart; // onWait < 0: "endless"
	bool playing, visible, graphic;
	int pic; // the "Flame Tower" inside: plays on its own, starts over when it comes back
} Flame;

static Flame flames[MAX_FLAMES];
static int flameCount;

static void flameHit(Flame *f, Mario *m)
{
	const FlameFrame *ff = &flame_frames[f->frame];
	if (ff->ba == 0)
		return;
	if (!((!game.metal && !game.invincible) || game.powerTimer <= 0))
		return;
	// this.body: a Lineless Movieclip, bottom middle at (btx, bty); its bounding
	// box once the clip's placement turns it
	float lx[2] = { ff->btx - 28.25f * ff->ba, ff->btx + 28.25f * ff->ba };
	float ly[2] = { ff->bty - 56.5f * ff->bd, ff->bty };
	float b[4] = { 1e9f, 1e9f, -1e9f, -1e9f };
	for (int i = 0; i < 4; i++) {
		float px = lx[i & 1], py = ly[i >> 1];
		float gx = f->x + f->m[0] * px + f->m[2] * py, gy = f->y + f->m[1] * px + f->m[3] * py;
		b[0] = fminf(b[0], gx); b[1] = fminf(b[1], gy);
		b[2] = fmaxf(b[2], gx); b[3] = fmaxf(b[3], gy);
	}
	float x0, y0, x1, y1;
	if (!marioBodyBox(m, &x0, &y0, &x1, &y1) || x0 > b[2] || x1 < b[0] || y0 > b[3] || y1 < b[1])
		return;
	if (m->blink > 0)
		return;
	// MarioHit(2, 90, 0, +-3, 20, "none"), then "Lava" (or "Faint" without HP)
	if (marioHit(m, 2, 90, 0, m->x > f->x ? 3 : -3, 20, HIT_QUIET, false) && game.hp > 0) {
		m->yspeed = fminf(-16, m->yspeed);
		m->action = ACT_LAVA;
	}
}

static void flameUpdate(Flame *f, Mario *m, float camX, float camY)
{
	if (f->frame < 2) {
		f->frame++;
		return;
	}
	if (f->playing) {
		f->frame++;
		if (f->frame == 9) {
			// stop(); count = 0: off
			f->playing = false;
			f->count = 0;
			return;
		}
		if (f->frame >= 21) {
			// gotoAndStop(3): on again
			f->frame = 2;
			f->playing = false;
			f->count = 0;
		}
		if (f->frame == 10)
			f->pic = 0;
	}
	bool hitting = f->frame == 2 || f->frame >= 10;
	if (hitting && !f->graphic) {
		f->visible = fabsf(camX - f->x) < 600 && fabsf(camY - f->y) < 600;
		if (f->visible)
			flameHit(f, m);
	}
	if (f->playing)
		return;
	if (f->frame == 2) {
		if (f->onWait >= 0 && ++f->count > f->onWait)
			f->playing = true;
	} else if (f->frame == 9) {
		if (f->offstart) {
			f->count += f->offstart;
			f->offstart = 0;
		}
		if (++f->count > f->offWait)
			f->playing = true;
	}
}

// ---------- Sinking Lava Platform Code ----------

typedef struct {
	float x, y, saveY, speed, m[4];
	float fall1, fall2, rise1, rise2, deep;
	int frame, sinktime, offcount, startcount;
	bool sink, landedon;
	int shape;
} Sink;

static Sink sinks[MAX_SINKS];
static int sinkCount;

static void sinkUpdate(Sink *s, Mario *m)
{
	if (game.playpause)
		return;
	if (s->startcount > 5) {
		if (s->sink)
			s->offcount = 0;
		else
			s->offcount++;
		if (s->sink || s->offcount <= s->sinktime) {
			if (s->y > s->saveY + s->deep - s->speed * 3 + 3) {
				s->speed = (s->saveY + s->deep - s->y) / 25;
			} else {
				s->speed += s->fall1;
				s->speed *= s->fall2;
			}
		} else if (s->y > s->saveY + 5) {
			s->speed -= s->rise1;
			s->speed *= s->rise2;
		} else {
			s->speed = (s->saveY - s->y) / 15;
		}
	} else {
		s->startcount++;
	}
	s->y += s->speed;
	// its SinkingLavaGround (where it was last frame): Mario's point, a little
	// lower by the platform's speed
	if (colShapeHit(s->shape, m->x, m->y + s->speed + 3) && m->yspeed > -3) {
		m->y += s->speed;
		if (!s->landedon)
			s->sink = true;
		s->landedon = true;
	} else {
		if (s->landedon) {
			s->sink = false;
			m->yspeed += s->speed / 2;
		}
		s->landedon = false;
	}
	colPlaceShape(s->shape, s->x, s->y, 0, s->m[0], s->m[3]);
}


// ---------- Skeleton Goonie Code ----------

typedef enum { SK_FLY, SK_RUN, SK_GONE } SkelFrame;

typedef struct {
	float x, y, xspeed, yspeed, saveX, saveY;
	float flyx, flyy, run;
	int dir, saveDir;   // _xscale: 1 (100, the art's way: it goes left) or -1
	SkelFrame frame, saveFrame;
	bool air;
	int blink;
	int anim;           // the shown clip's frame
} Skeleton;

static Skeleton skels[MAX_SKELETONS];
static int skelCount;
static float roomX0, roomX1, roomY0, roomY1; // CamEdge's bounds

// "Skeleton Goonie Bone": flies off turning, fades after 18 frames
typedef struct {
	float x, y, xspeed, yspeed, rot, rotspeed, alpha;
	int count;
} Bone;
static Bone bones[MAX_BONES];
static int boneCount;

static float frand(void)
{
	return rand() / (RAND_MAX + 1.0f);
}

static void addBones(float x, float y, int n)
{
	for (int i = 0; i < n && boneCount < MAX_BONES; i++) {
		Bone *b = &bones[boneCount++];
		b->xspeed = frand() * 4 - 2;
		b->yspeed = frand() * 3 - 3.5f;
		b->rotspeed = ((rand() % 2) - 0.5f) * (fabsf(b->xspeed) + fabsf(b->yspeed)) * 10;
		b->count = rand() % 9;
		b->x = x + ((rand() % 100) - 50) / 10.0f;
		b->y = y + ((rand() % 100) - 50) / 10.0f;
		b->rot = rand() % 360;
		b->alpha = 100;
	}
}

static void bonesUpdate(void)
{
	int n = 0;
	for (int i = 0; i < boneCount; i++) {
		Bone *b = &bones[i];
		b->x += b->xspeed;
		b->y += b->yspeed;
		b->rot += b->rotspeed;
		b->yspeed += 0.15f;
		if (++b->count > 18) {
			b->alpha -= 20;
			if (b->alpha < 10)
				continue;
		}
		bones[n++] = *b;
	}
	boneCount = n;
}

// a Lineless Movieclip of the code (0.265 x 0.142, its bottom middle at (-2, ty)),
// turned with _xscale
static void skelBox(const Skeleton *k, float ty, float b[4])
{
	float x0 = -2 - 7.49f, x1 = -2 + 7.49f;
	b[0] = k->x + (k->dir > 0 ? x0 : -x1);
	b[2] = k->x + (k->dir > 0 ? x1 : -x0);
	b[1] = k->y + ty - 8.02f;
	b[3] = k->y + ty;
}

static bool boxHit(const float a[4], float x0, float y0, float x1, float y1)
{
	return a[0] <= x1 && a[2] >= x0 && a[1] <= y1 && a[3] >= y0;
}

static bool anyGround(float x, float y)
{
	return colSolid(x, y) || colSemi(x, y);
}

static void skelToRun(Skeleton *k)
{
	addBones(k->x, k->y, 8);
	k->frame = SK_RUN;
	k->blink = 10;
	k->anim = 0;
}

static void skelUpdate(Skeleton *k, Mario *m, float camX, float camY)
{
	const float wide = 10, tall = 7;
	if (!(fabsf(camX - k->x) < 1000 && fabsf(camY - k->y) < 1000 && k->frame != SK_GONE)) {
		if (k->frame == SK_GONE && k->anim < 2) {
			// "Goonie Gone" plays on: frame 3 scatters 5 bones and shows nothing
			if (++k->anim == 2)
				addBones(k->x, k->y, 5);
		}
		if ((fabsf(camX - k->x) > 1000 || fabsf(camY - k->y) > 1000) &&
		    (fabsf(camX - k->saveX) > 1000 || fabsf(camY - k->saveY) > 1000)) {
			// restartvars()
			k->x = k->saveX;
			k->y = k->saveY;
			k->frame = k->saveFrame;
			k->dir = k->saveDir;
			k->air = true;
			k->blink = 0;
			k->anim = rand() % 18;
		}
		return;
	}
	float head[4], body[4], mf[4], mb[4];
	skelBox(k, -6.5f, head);
	skelBox(k, 4.5f, body);
	bool feet = marioFeetBox(m, &mf[0], &mf[1], &mf[2], &mf[3]);
	bool mbody = marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]);
	bool hurtL = enemiesHurtAt(k->x - wide, k->y - tall / 2), hurtR = enemiesHurtAt(k->x + wide, k->y - tall / 2);
	if (k->frame == SK_FLY) {
		k->xspeed = k->flyx;
		k->yspeed = k->flyy;
		if (feet && boxHit(head, mf[0], mf[1], mf[2], mf[3]) && m->yspeed > 0) {
			m->yspeed = m->yspeed / 2.5f - 12;
			skelToRun(k);
			sfxPlay(SFX_FLIPPERS);
		}
		if (marioWaterHits(m, body)) {
			skelToRun(k);
			k->yspeed = -4;
			k->xspeed = m->x > k->x ? 4 : -4;
		}
		if (mbody && boxHit(body, mb[0], mb[1], mb[2], mb[3]))
			marioHit(m, 1, 90, -3, m->x > k->x ? 5 : -5, 7, HIT_VOICE, false);
		if (k->frame == SK_FLY || k->frame == SK_RUN) {
			if (hurtL && hurtR) {
				k->yspeed = -4;
				k->xspeed = 0;
				skelToRun(k);
			} else {
				if (hurtL) {
					k->yspeed = -4;
					k->xspeed = 4;
					skelToRun(k);
				}
				if (hurtR) {
					k->yspeed = -4;
					k->xspeed = -4;
					skelToRun(k);
				}
			}
		}
	} else {
		if (k->blink > 0)
			k->blink--;
		if (anyGround(k->x, k->y)) {
			k->air = false;
			k->yspeed = 0;
			k->xspeed = k->run;
		} else {
			k->air = true;
			k->yspeed += marioGravity;
		}
		for (int i = 0; i < 200 && anyGround(k->x, k->y - 3); i++) {
			k->air = false;
			k->y--;
		}
		for (int i = 0; i < 200 && colSolid(k->x + wide, k->y - tall / 2); i++) {
			k->x--;
			k->dir = 1;
		}
		for (int i = 0; i < 200 && colSolid(k->x - wide, k->y - tall / 2); i++) {
			k->x++;
			k->dir = -1;
		}
		for (int i = 0; i < 200 && anyGround(k->x, k->y + 3) && !(colSolid(k->x, k->y - 1) || colSemi(k->x, k->y - 3)); i++)
			k->y++;
		for (int i = 0; i < 200 && (colSolid(k->x, k->y - 1) || colSemi(k->x, k->y - 3)); i++)
			k->y--;
		if (k->blink <= 0) {
			if (marioWaterHits(m, body))
				addBones(k->x, k->y, 8);
			skelBox(k, -6.5f, head);
			skelBox(k, 4.5f, body);
			if (feet && boxHit(head, mf[0], mf[1], mf[2], mf[3]) && m->air && m->yspeed > 0) {
				m->yspeed = m->yspeed / 2.5f - 9;
				k->frame = SK_GONE;
				k->anim = 0;
				sfxPlay(SFX_FLIPPERS);
			}
			if (mbody && boxHit(body, mb[0], mb[1], mb[2], mb[3])) {
				k->blink = 7;
				marioHit(m, 1, 90, -2, m->x > k->x ? 4 : -4, 7, HIT_VOICE, false);
			}
			if ((k->frame == SK_RUN) && (hurtL || hurtR)) {
				k->frame = SK_GONE;
				k->anim = 0;
			}
		}
	}
	if (colLava(k->x, k->y) && k->frame != SK_GONE) {
		k->frame = SK_GONE;
		k->anim = 0;
	}
	// it goes round the room (CamEdge's bounds)
	float w = roomX1 - roomX0, h = roomY1 - roomY0;
	if (k->x > roomX1 + 5)
		k->x -= w;
	if (k->x < roomX0 - 5)
		k->x += w;
	if (k->y > roomY1 + 5)
		k->y -= h;
	if (k->y < roomY0 - 5)
		k->y += h;
	k->x += k->xspeed * -k->dir;
	k->y += k->yspeed;
	if (k->frame == SK_FLY)
		k->anim = (k->anim + 1) % 18;
	else if (k->frame == SK_RUN) {
		// No wings Running: stopped on its first frame in the air, then 3-5 over and over
		if (k->anim < 2 && !k->air)
			k->anim = 2;
		else if (k->anim >= 2 && ++k->anim > 5)
			k->anim = 2;
	}
}


// ---------- Enemy Blast Cannon ----------

// 200 frames over and over, from a frame at random; frames 51 and 145 fire a lit
// Bob-omb ("ExplodeBomb-ombCode") when near the view
typedef struct {
	float x, y;
	int frame;
} Cannon;
#define MAX_CANNONS 8
static Cannon cannons[MAX_CANNONS];
static int cannonCount;

static void cannonUpdate(Cannon *c, float camX, float camY)
{
	c->frame = (c->frame + 1) % 200;
	if ((c->frame == 50 || c->frame == 144) && fabsf(camX - c->x) < 1500 && fabsf(camY - c->y) < 1500) {
		if (c->frame == 50)
			enemiesSpawnBomb(c->x + 50, c->y, 10 + rand() % 5, -2 - rand() % 4);
		else
			enemiesSpawnBomb(c->x + 50, c->y - 20, 12 + rand() % 5, -7 - rand() % 8);
	}
}

// ---------- Blarg Clip ----------

// hidden ("end", frame 32) until Mario comes within 100 pixels: it rises (1-14),
// waits up (15) while he stays near, then sinks back (16-31); burns like lava
typedef struct {
	float x, y;
	int frame, dir;
	bool playing, up; // up: the code of frame 15 runs, else that of frame 32
} Blarg;
#define MAX_BLARGS 4
static Blarg blargs[MAX_BLARGS];
static int blargCount;

static void blargUpdate(Blarg *b, Mario *m)
{
	if (b->playing) {
		b->frame = (b->frame + 1) % 32;
		if (b->frame == 14 || b->frame == 31) {
			b->playing = false;
			b->up = b->frame == 14;
		}
	}
	float distance = fminf(fabsf(b->x - m->x), 100);
	b->dir = m->x > b->x ? -1 : 1;
	bool hit = b->up;
	if (b->up) {
		if (distance >= 100)
			b->playing = true;
	} else if (distance < 100) {
		b->playing = true;
		hit = true;
	}
	const float *bb = blarg_body[b->frame];
	if (!hit || bb[0] == 0 || m->blink > 0)
		return;
	float x0 = bb[2] - 28.25f * bb[0], x1 = bb[2] + 28.25f * bb[0];
	float box[4] = { b->x + (b->dir > 0 ? x0 : -x1), b->y + bb[3] - 56.5f * bb[1], b->x + (b->dir > 0 ? x1 : -x0), b->y + bb[3] };
	float mx0, my0, mx1, my1;
	if (!marioBodyBox(m, &mx0, &my0, &mx1, &my1) || !boxHit(box, mx0, my0, mx1, my1))
		return;
	if (marioHit(m, 2, 90, 0, m->x > b->x ? 3 : -3, 20, HIT_QUIET, false) && game.hp > 0) {
		m->yspeed = fminf(-16, m->yspeed);
		m->action = ACT_LAVA;
	}
}


// ---------- the volcano (5-4, 5-6) ----------

// 5-6's top (warp1): L5VolErupt, then 5-4, where "5-4 Volcano Eruption FGFX"
// throws Mario up (frame 2: yspeed -17, FrontGFX.nextFrame(): the eruption's
// sound), without control (Controll = false) until he lands, from frame 97:
// L5VolStar (Shine 22 shows), L5VolErupt false
static char prevRoom[16];
static int volcano = -1;  // the clip's frame while it plays, else -1
static bool volcanoSound, enter56, dry; // dry: inside the volcano (5-5, 5-6)
#define VOLCANO_SOUND_X 41.0f    // the FrontGFX's "Sound FX Clip" (range 15 / 100)
#define VOLCANO_SOUND_Y (-581.8f)

// What the eruption throws out ("5-4VolFire1" to 4, attached to the FrontGFX
// by Volcano(), every other frame): 1 and 2 glows (red, orange), 3 a small
// brown blob, 4 a rock (5-4VolRockFrame, a frame at random) that turns. Each
// flies (yspeed += 0.5, then speeds * 0.98) for 88 frames.
#define MAX_FIRES 64
typedef struct {
	float x, y, xspeed, yspeed, rot, rotspeed;
	int type, frame, rock;
} Fire;
static Fire fires[MAX_FIRES];
static int vcount, fireCount;
static bool r54;
// the FGFX's place in 5-4's BackGFX
#define ERUPTION_X (-590.9f)
#define ERUPTION_Y 308.9f

static void addFire(int type)
{
	if (fireCount >= MAX_FIRES)
		return;
	Fire *f = &fires[fireCount++];
	f->type = type;
	f->x = -100 + rand() % 250;
	f->y = -730 - rand() % 25;
	f->frame = 0;
	f->yspeed = -(rand() % 13 + 9);
	f->xspeed = (rand() % 6 - 2.5f) * 3;
	f->rot = 0;
	f->rotspeed = type == 4 ? (rand() % 6 - 2.5f) * 3 : 0;
	f->rock = rand() % 6;
}

// Volcano(), with _quality "HIGH": vcount += 3
static void volcanoFire(void)
{
	if (vcount > 5) {
		vcount = 0;
		addFire(rand() % 4 + 1);
	} else if (vcount == 0) {
		addFire(rand() % 2 + 1);
	}
	vcount += 3;
}

static void firesUpdate(void)
{
	int n = 0;
	for (int i = 0; i < fireCount; i++) {
		Fire *f = &fires[i];
		// frame 87 sets "end"; the next onEnterFrame removes it
		if (f->frame >= 88)
			continue;
		f->y += f->yspeed;
		f->x += f->xspeed;
		f->rot += f->rotspeed;
		f->yspeed = (f->yspeed + 0.5f) * 0.98f;
		f->xspeed *= f->type == 4 ? 0.99f : 0.98f;
		f->frame++;
		if (f->frame < 88)
			fires[n++] = *f;
	}
	fireCount = n;
}

// a shape tween's value at a frame: keys k[] (frames f[]), easing per span
static float tweenAt(const float *f, const float *k, const float *ease, int n, float frame)
{
	if (frame <= f[0])
		return k[0];
	for (int i = 0; i + 1 < n; i++)
		if (frame < f[i + 1]) {
			float t = (frame - f[i]) / (f[i + 1] - f[i]);
			t += ease[i] * t * (1 - t);
			return k[i] + (k[i + 1] - k[i]) * t;
		}
	return k[n - 1];
}

// a radial gradient: flat to r1 of the radius, then clear at the edge
static void drawGlow(float x, float y, float radius, float r1, u32 rgb, float alpha)
{
	if (alpha <= 0.004f || radius <= 0)
		return;
	u32 in = rgb | (u32)(alpha * 255) << 24, out = rgb;
	float ri = radius * r1;
	const int N = 20;
	for (int i = 0; i < N; i++) {
		float a0 = i * 2 * (float)M_PI / N, a1 = (i + 1) * 2 * (float)M_PI / N;
		float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
		if (ri > 0.5f)
			C2D_DrawTriangle(x, y, in, x + c0 * ri, y + s0 * ri, in, x + c1 * ri, y + s1 * ri, in, 0.5f);
		C2D_DrawTriangle(x + c0 * ri, y + s0 * ri, in, x + c0 * radius, y + s0 * radius, out,
		                 x + c1 * ri, y + s1 * ri, in, 0.5f);
		C2D_DrawTriangle(x + c1 * ri, y + s1 * ri, in, x + c0 * radius, y + s0 * radius, out,
		                 x + c1 * radius, y + s1 * radius, out, 0.5f);
	}
}

static u32 mixRGB(u32 a, u32 b, float t)
{
	int r = (a & 255) + ((int)(b & 255) - (int)(a & 255)) * t;
	int g = (a >> 8 & 255) + ((int)(b >> 8 & 255) - (int)(a >> 8 & 255)) * t;
	int bl = (a >> 16 & 255) + ((int)(b >> 16 & 255) - (int)(a >> 16 & 255)) * t;
	return r | g << 8 | bl << 16;
}

static void drawSprite(int idx, float x, float y, int dir, float angle, float alpha);

static void firesDraw(float camX, float camY)
{
	// the glows' keyframes: 0, 19, 32 (19-32 eased in), 87
	static const float kf[4] = {0, 19, 32, 87}, ease[3] = {0, -1, 0};
	static const float radius[4] = {12.78f, 25.72f, 28.11f, 23.0f}, alpha[4] = {0, 0.443f, 0.702f, 0};
	static const float r1a[4] = {0.161f, 0.059f, 0.243f, 0.161f}, r1b[4] = {0, 0.031f, 0.22f, 0.161f};
	// "5-4VolFire2": yellow, orange, orange, red (C2D_Color32 order)
	static const u32 col2[4] = {0x1DD6EB, 0x1B83ED, 0x1B83ED, 0x1D1DEB};
	// the blob: 0, 19, 32, 79 (then it fades by 87)
	static const float kb[4] = {0, 19, 32, 79}, blob[4] = {3, 4, 5, 5};
	for (int i = 0; i < fireCount; i++) {
		const Fire *f = &fires[i];
		float x = f->x + originX - camX, y = f->y + originY - camY;
		if (x < -60 || x > 460 || y < -60 || y > 300)
			continue;
		float fr = f->frame;
		if (f->type <= 2) {
			float r = tweenAt(kf, radius, ease, 4, fr), a = tweenAt(kf, alpha, ease, 4, fr);
			float r1 = tweenAt(kf, f->type == 1 ? r1a : r1b, ease, 4, fr);
			u32 c = 0x1D1DEB;
			if (f->type == 2) {
				int k = fr < 19 ? 0 : fr < 32 ? 1 : 2;
				float t = (fr - kf[k]) / (kf[k + 1] - kf[k]);
				c = mixRGB(col2[k], col2[k + 1], fminf(fmaxf(t, 0), 1));
			}
			drawGlow(x, y, r, r1, c, a);
		} else if (f->type == 3) {
			float r = tweenAt(kb, blob, ease, 4, fr), a = fr < 79 ? 1 : 1 - (fr - 79) / 8;
			C2D_DrawCircleSolid(x, y, 0.5f, r, C2D_Color32(0x9A, 0x60, 0x3D, (u8)(fmaxf(a, 0) * 255)));
		} else {
			float a = fr < 4 ? fr / 4 : fr < 79 ? 1 : 1 - (fr - 79) / 8;
			drawSprite(lavaland_rocks[f->rock], x, y, 1, f->rot * (float)M_PI / 180, a);
		}
	}
}

static void volcanoUpdate(Mario *m, float camX, float camY)
{
	if (enter56) {
		// 5-6BackGFX, frame 2: attack = false, yspeed = -11, _y += 20
		enter56 = false;
		m->yspeed = -11;
		m->y += 20;
	}
	// 5-5BackGFX, 5-6BackGFX: WaterAmount = max(WaterAmount - 50, 0) every frame
	if (dry)
		m->water = fmaxf(m->water - 50, 0);
	if (volcanoSound) {
		float d = fminf(100, hypotf(camX - VOLCANO_SOUND_X, camY - VOLCANO_SOUND_Y) * 0.15f);
		sfxLoopVolume((100 - d) / 100);
	}
	firesUpdate();
	if (volcano < 0)
		return;
	volcano++;
	volcanoFire();
	if (volcano == 1) {
		m->yspeed = -17;
		sfxLoop(SFX_VOLCANO, true);
		volcanoSound = true;
	}
	if (volcano < 96 || game.l5VolErupt)
		m->stunTime = 2; // Controll = false
	if (volcano >= 96 && game.l5VolErupt && !m->air) {
		game.l5VolStar = true;
		game.l5VolErupt = false;
	}
}


// ---------- 5-6's rising lava ----------

// "5-6FrontLava" ("lava" in the FrontGFX, at (0, 33.5)): for 3 seconds Mario
// can't move, the view goes up to its Target1 (after 1 s: the music stops), then
// the room shakes (MoveAllPlats +-3) for a second; then the boss music and the
// lava rises: 0.3 a frame, faster the further below Mario it is, up to
// y -1100. Its Lava (what burns), its Ground and its CamEdge follow it.
#define LAVA56_X 0.0f
#define LAVA56_Y 33.5f
#define LAVA56_TARGET_X 46.5f
#define LAVA56_TARGET_Y (-1186.4f)
static bool r56;
static int lavaCount;
static float lavaY, shake;
static int lavaGround = -1;

static bool maskHit(const ShapeMask *k, float ox, float oy, float x, float y)
{
	int px = (int)floorf(x - ox) - k->x, py = (int)floorf(y - oy) - k->y;
	if (px < 0 || py < 0 || px >= k->w || py >= k->h)
		return false;
	return k->bits[py * ((k->w + 7) / 8) + (px >> 3)] & (0x80 >> (px & 7));
}

static bool lava56(float x, float y)
{
	return maskHit(&mask_lava56, 50.5f, lavaY, x, y);
}

static void lava56Update(Mario *m)
{
	worldSetEntry(0, -50); // BackGFX.StartClip._y = -50
	lavaCount++;
	shake = 0;
	if (lavaCount > 32 * 3) {
		if (lavaCount == 32 * 4)
			musicPlay(NULL, MUSIC_KING_BOO); // StartBossMusic()
		if (lavaCount > 32 * 4) {
			// _root.currentCamY: Camcenter's _y, Mario himself (the main loop puts
			// Camcenter back on Char every frame), not the view: right after the
			// cinema the view is still up at Target1 and the lava would rush up
			float diff = fmaxf(-1000, fminf(0, m->y - lavaY));
			lavaY -= 0.3f - diff / 100;
			lavaY = fmaxf(lavaY, -1100);
		} else
			shake = lavaCount % 2 == 0 ? 3 : -3;
	} else
		m->stunTime = 2; // Controll = false
	if (lavaCount == 32)
		musicStop(); // StopBGsong()
	colPlaceShape(lavaGround, 29.9f, lavaY, 0, 1, 1);
	// the Lava layer's code, as in mario.c
	if (lava56(m->x, m->y) && game.hp >= 0 && !m->dead && m->action != ACT_DROWN && m->action != ACT_WARP &&
	    m->action != ACT_PIPE && m->action != ACT_SQUISH && !game.metal && !game.invincible && !game.playpause &&
	    m->yspeed > -3) {
		m->blink = 0;
		marioHit(m, 3, 20, 0, 0, 20, HIT_QUIET, false);
		if (game.hp > 0) {
			m->yspeed = fminf(-16, m->yspeed);
			m->action = ACT_LAVA;
		}
		for (int i = 0; i < 500 && lava56(m->x, m->y + 1); i++)
			m->y--;
	}
}

static bool grateCamera(float *x, float *y);

bool lavalandCamera(float *x, float *y)
{
	if (grateCamera(x, y)) // 9-03: _root.Camcenter = the grate
		return true;
	if (!r56 || lavaCount <= 32 || lavaCount >= 32 * 4)
		return false;
	*x = LAVA56_TARGET_X;
	*y = LAVA56_TARGET_Y;
	return true;
}

bool lavalandViewBottom(float *y)
{
	// 5-6CamLava: CamEdge from 29 under the lava's top
	if (!r56)
		return false;
	*y = lavaY + 29;
	return true;
}

float lavalandShake(void)
{
	return r56 ? shake : 0;
}


// ---------- 5-5's Switch ----------

// "5-5SwitchGFX" (BackGFX) and "5-5SwitchPLGround" (Platforms), both at
// (621.9, -38.05): while SwitchPL the ground is there and the picture fades in
// (+20 a frame), with a "Tick" every 64 frames, then 16 (after 320), 8 (480: back
// to 60 % each time), 4 (576: 40 %); after 640 it fades out (-10) and is gone
// M2-1's "M2-1 Switch PL 1" (BackGFX, at (409.55, 163.2)) is the same with a
// duration of 320 (Ticks every 32 frames), its ground "M2-1-SPL1" attached to
// Platforms at (0, 0)
#define SWITCH55_X 621.9f
#define SWITCH55_Y (-38.05f)
static bool r55, switchPL;
// M2-3's "M2-3SwitchGFX" (BackGFX, (-624.65, 171.55)) too: duration 1000, a Tick
// every 32 frames, its ground "M2-3SwitchGround" (in M2-3Ground, (-624.2, 170.95))
static int swCount, swWait, swGround = -1, swDur, swPic, swWait0;
static float swAlpha, swX, swY;
static C2D_SpriteSheet splSheet; // M2-1's and M2-3's pictures (gfx/switchpl, at half size)

void lavalandSwitch(void)
{
	if (!r55 || switchPL)
		return;
	switchPL = true;
	swCount = 0;
	swWait = swWait0;
	sfxPlay(SFX_TICK); // the clip's frame 2: "Activated Sound fx"
	colEnableShape(swGround, true);
}

bool lavalandSwitchOn(void)
{
	return switchPL;
}

static void switchUpdate55(void)
{
	if (!switchPL || game.playpause)
		return;
	if (swAlpha <= 100 && swCount < swDur)
		swAlpha = fminf(swAlpha + 20, 100);
	swCount++;
	if (swCount % swWait == 0) {
		if (swCount > swDur / 2) {
			swWait = 16;
			if (swCount > swDur * 3 / 4) {
				swWait = 8;
				swAlpha = 60;
			}
			if (swCount > swDur * 9 / 10) {
				swWait = 4;
				swAlpha = 40;
			}
		}
		sfxPlay(SFX_TICK);
	}
	if (swCount > swDur) {
		swWait = swDur;
		swAlpha -= 10;
		if (swAlpha <= 0) {
			swAlpha = 0;
			swCount = 0;
			switchPL = false;
			colEnableShape(swGround, false);
		}
	}
}


// ---------- the glow over the lava ----------

// "5-1 Lava FG Ray" (FrontGFX): a band 4568 wide, from 50.5 pixels above its
// place down to it, filled with a gradient from red (bottom) to clear (top);
// its _yscale goes up and down: startscale + sin(wave) * flux, wave += 0.05
#define MAX_RAYS 8
typedef struct {
	float x, y, sx, start, flux, wave;
	float ux, uy, vx, vy; // its axes, turned (BC-x: the one beside the lava wall)
	bool turned, moving;  // moving: _x -= 1.5 a frame (BC-1 to BC-3)
} Ray;
static Ray rays[MAX_RAYS];
static int rayCount;

static void addRay(const RoomEntity *e, const char *roomId)
{
	Ray *r = &rays[rayCount++];
	r->x = e->x - originX;
	r->y = e->y - originY;
	float a = e->m[0], b = e->m[1], c = e->m[2], d = e->m[3];
	if (!a && !b && !c && !d)
		a = d = 1;
	r->turned = fabsf(b) > 0.01f || fabsf(c) > 0.01f;
	r->sx = r->turned ? hypotf(a, b) : (a ? a : 1);
	float sy = r->turned ? hypotf(c, d) : (d ? d : 1);
	r->ux = a / hypotf(a, b);
	r->uy = b / hypotf(a, b);
	r->vx = c / hypotf(c, d);
	r->vy = d / hypotf(c, d);
	// the ones of BC-1 to BC-3 turned a quarter (beside the lava wall: _x -= 1.5)
	// go with it; BC-1's bottom one is only slanted and stays (its _y -= 0.2 is
	// commented out)
	r->moving = fabsf(b) > fabsf(a) && !strncmp(roomId, "BC-", 3);
	r->start = sy * 100 + 50;
	r->flux = roundf(r->start * 0.02f) * 50 * 0.3f;
	r->wave = 0;
}

float lavalandRayFloor(float x, float w, float below)
{
	// the lowest a "Lava FG Ray" (in front of everything) still reaches, at its
	// shortest: under it the room is drawn without the red glow
	float floor = INFINITY;
	for (int i = 0; i < rayCount; i++) {
		const Ray *r = &rays[i];
		if (r->turned)
			continue;
		float rx = r->x + originX, half = 2284 * r->sx;
		if (rx + half < x || rx - half > x + w)
			continue;
		float bottom = r->y + originY - 0.475f * (r->start + r->flux) / 100;
		if (bottom >= below && bottom < floor)
			floor = bottom;
	}
	return floor;
}

// in front of the FrontGFX's lava; the eruption's fire over that (attached
// at the FrontGFX's highest depth)
static void currentsDraw(float camX, float camY);

void lavalandDrawFront(float camX, float camY)
{
	for (int i = 0; i < rayCount; i++) {
		const Ray *r = &rays[i];
		float ys = (r->start + sinf(r->wave) * r->flux) / 100;
		if (r->turned) {
			// the same band along its own axes: u along it, v (its height) across
			u32 cols[4] = {C2D_Color32(255, 0, 0, 255), C2D_Color32(255, 0, 0, 255), C2D_Color32(255, 0, 0, 90), C2D_Color32(255, 55, 34, 0)};
			float vs[4] = {-0.475f, -1.45f, -18.4f, -49.5f};
			float ox = r->x + originX - camX, oy = r->y + originY - camY, L = 2284 * r->sx;
			for (int k = 0; k < 3; k++) {
				float v0 = vs[k] * ys, v1 = vs[k + 1] * ys;
				float ax = ox - r->ux * L + r->vx * v0, ay = oy - r->uy * L + r->vy * v0;
				float bx = ox + r->ux * L + r->vx * v0, by = oy + r->uy * L + r->vy * v0;
				float cx = ox - r->ux * L + r->vx * v1, cy = oy - r->uy * L + r->vy * v1;
				float dx = ox + r->ux * L + r->vx * v1, dy = oy + r->uy * L + r->vy * v1;
				C2D_DrawTriangle(ax, ay, cols[k], bx, by, cols[k], cx, cy, cols[k + 1], 0.5f);
				C2D_DrawTriangle(bx, by, cols[k], dx, dy, cols[k + 1], cx, cy, cols[k + 1], 0.5f);
			}
			continue;
		}
		float x = r->x + originX - camX - 2284 * r->sx, w = 4568 * r->sx;
		float y = r->y + originY - camY;
		if (y + 0.5f * ys < -20 || y - 50.5f * ys > 260)
			continue;
		// the gradient's stops: 1.45 (red), 18.4 (red, 35%), 49.5 (#FF3722, clear) above
		u32 red = C2D_Color32(255, 0, 0, 255), mid = C2D_Color32(255, 0, 0, 90), top = C2D_Color32(255, 55, 34, 0);
		float y0 = y - 0.475f * ys, y1 = y - 1.45f * ys, y2 = y - 18.4f * ys, y3 = y - 49.5f * ys;
		C2D_DrawRectSolid(x, y1, 0.5f, w, y0 - y1, red);
		C2D_DrawRectangle(x, y2, 0.5f, w, y1 - y2, mid, mid, red, red);
		C2D_DrawRectangle(x, y3, 0.5f, w, y2 - y3, top, top, mid, mid);
	}
	if (sheet)
		firesDraw(camX, camY);
	currentsDraw(camX, camY);
}

// ---------- turning grounds (5-2, 9-11) ----------

// "5-2 Spinning Ground Code" (Platforms, "Wheel") turns by -0.5 degree a frame,
// carrying Mario round with it while he stands on it; its GFX follows it.
// 9-11: "9-11 Spinning Ground Ground" (-1 degree a frame) and "9-11 Spinning
// Ground 2 Ground" (+0.25) do the same (Platforms), and their pictures, in
// FrontGFX, turn on their own by as much ("9-11 Spinning Ground", "… 2").
// 6-5's "6-5 Moving Ground Ground" and "… GFX" are the same as the first.
#define WHEEL_X 1350.1f
#define WHEEL_Y 30.1f
typedef struct {
	const char *room;
	float x, y, speed;      // the ground: where it is, degrees a frame
	const ShapeMask *mask;
	const char *sheet;      // the picture: its atlas and image
	int image;
	float gx, gy, ox, oy;   // where it is, its top-left corner from there
	bool front;             // FrontGFX: drawn over Mario
	float rot0;             // its _rotation where it's placed
} WheelDef;
static const WheelDef wheel_defs[] = {
	{"5-2", WHEEL_X, WHEEL_Y, -0.5f, &mask_wheel52, "romfs:/gfx/wheel52.t3x", 0, WHEEL_X, WHEEL_Y, WHEEL52_X, WHEEL52_Y, false},
	{"9-11", 497, -221.75f, -4 * 0.25f, &mask_spin911_0, "romfs:/gfx/spin911.t3x", 0, 498.7f, -223.9f, SPIN911_0_X, SPIN911_0_Y, true},
	{"9-11", 602.7f, -1039.45f, 0.25f, &mask_spin911_1, "romfs:/gfx/spin911.t3x", 1, 602.9f, -1042.45f, SPIN911_1_X, SPIN911_1_Y, true},
	// 6-5: "6-5 Moving Ground Ground" (in "6-5 Ground") and its GFX (FrontGFX), placed
	// turned by 90 degrees, -1 degree a frame
	{"6-5", 0, 249.95f, -4 * 0.25f, &mask_spin65, "romfs:/gfx/spin65.t3x", 0, 0, 250, SPIN65_X, SPIN65_Y, true, 90},
};
#define WHEEL_DEFS (int)(sizeof(wheel_defs) / sizeof(wheel_defs[0]))
#define MAX_WHEELS 2
static struct {
	const WheelDef *def;
	float rot;   // _rotation (the ground and its picture turn alike)
	bool on;     // landedon
	int shape;
} wheels[MAX_WHEELS];
static int wheelCount;
static C2D_SpriteSheet wheelSheet;
static const char *wheelSheetName;

static void wheelUpdate(Mario *m)
{
	if (game.playpause)
		return;
	for (int i = 0; i < wheelCount; i++) {
		const WheelDef *d = wheels[i].def;
		wheels[i].rot += d->speed;
		colPlaceShape(wheels[i].shape, d->x, d->y, wheels[i].rot, 1, 1);
		float dx = d->x - m->x, dy = d->y - m->y;
		float dist = hypotf(dx, dy), rot = atan2f(dy, dx), sp = d->speed * (float)M_PI / 180;
		float xdiff = cosf(rot) * dist - cosf(rot + sp) * dist, ydiff = sinf(rot) * dist - sinf(rot + sp) * dist;
		if (colShapeHit(wheels[i].shape, m->x, m->y + 3) && !m->air) {
			m->x += xdiff;
			m->y += ydiff;
			if (!wheels[i].on)
				m->xspeed -= xdiff;
			wheels[i].on = true;
		} else {
			if (wheels[i].on) {
				m->xspeed += xdiff;
				m->yspeed += ydiff;
			}
			wheels[i].on = false;
		}
	}
}

// The Silver Stars and the Star Coin in it (their enterFrame): they keep their
// distance to (1350, 30) and turn by the Wheel's _rotation + 90 degrees
float lavalandWheelTurn(float x0, float y0, float *x, float *y)
{
	float sx = x0 - 1350, sy = y0 - 30;
	float saverot = atan2f(sy, sx), distance = hypotf(sx, sy);
	float wheelRot = wheelCount ? wheels[0].rot : 0;
	float rotation = (wheelRot + 90) * (float)M_PI / 180 + saverot;
	*x = sinf(rotation) * distance + 1350;
	*y = -cosf(rotation) * distance + 30;
	return rotation * 180 / (float)M_PI;
}

static void wheelsInit(const Room *room)
{
	wheelCount = 0;
	const char *need = NULL;
	for (int i = 0; i < WHEEL_DEFS && wheelCount < MAX_WHEELS; i++) {
		const WheelDef *d = &wheel_defs[i];
		if (strcmp(room->id, d->room))
			continue;
		wheels[wheelCount].def = d;
		wheels[wheelCount].rot = d->rot0;
		wheels[wheelCount].on = false;
		wheels[wheelCount].shape = colAddShape(d->mask, false);
		colPlaceShape(wheels[wheelCount].shape, d->x, d->y, d->rot0, 1, 1);
		wheelCount++;
		need = d->sheet;
	}
	if (wheelSheet && (!need || strcmp(need, wheelSheetName))) {
		C2D_SpriteSheetFree(wheelSheet);
		wheelSheet = NULL;
	}
	if (need && !wheelSheet) {
		wheelSheet = C2D_SpriteSheetLoad(need);
		wheelSheetName = need;
	}
}

static void wheelsDraw(float camX, float camY, bool front)
{
	for (int i = 0; wheelSheet && i < wheelCount; i++) {
		const WheelDef *d = wheels[i].def;
		if (d->front != front)
			continue;
		C2D_Image img = C2D_SpriteSheetGetImage(wheelSheet, d->image);
		float x = floorf(d->gx + originX - camX), y = floorf(d->gy + originY - camY);
		C2D_DrawParams p = {{x, y, img.subtex->width, img.subtex->height}, {-d->ox, -d->oy}, 0.5f,
		                    wheels[i].rot * (float)M_PI / 180};
		C2D_DrawImage(img, &p, NULL);
	}
}

// ---------- 5-1's water arches ----------

// "5-1 F- Water Wheel Mask" (twice in 5-1 Front GFX): two "Water Block Small", a
// (at -10, -3, alpha 0.25, _rotation += 1 a frame) and c (10, 4, alpha 0.35,
// -= 1.1), seen through an arch-shaped mask, a black line over them. The mask is
// put in the framebuffer's alpha (only alpha written), then each block is blended
// with it (only colour written): dst = block * dstA + dst * (1 - dstA).
static const float arch_at[2][2] = { {438.15f, 114.1f}, {812.15f, 114.1f} };
static const float arch_block[2][4] = { {-10, -3, 0.25f, 1}, {10, 4, 0.3515625f, -1.1f} };
static bool r51;
static float archRot[2];
static C2D_SpriteSheet archSheet;

static void archesInit(const Room *room)
{
	r51 = !strcmp(room->id, "5-1");
	archRot[0] = archRot[1] = 0;
	if (r51 && !archSheet)
		archSheet = C2D_SpriteSheetLoad("romfs:/gfx/arch51.t3x");
	else if (!r51 && archSheet) {
		C2D_SpriteSheetFree(archSheet);
		archSheet = NULL;
	}
}

static void archesDraw(float camX, float camY)
{
	if (!r51 || !archSheet)
		return;
	C2D_Image mask = C2D_SpriteSheetGetImage(archSheet, ARCH51_MASK);
	C2D_Image block = C2D_SpriteSheetGetImage(archSheet, ARCH51_BLOCK);
	C2D_Image line = C2D_SpriteSheetGetImage(archSheet, ARCH51_LINE);
	for (int i = 0; i < 2; i++) {
		float x = floorf(arch_at[i][0] + originX - camX), y = floorf(arch_at[i][1] + originY - camY);
		if (viewOutside(x, y, 260, 260, 260, 260))
			continue;
		for (int k = 0; k < 2; k++) {
			C2D_Flush();
			C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALPHA);
			C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ZERO, GPU_ONE, GPU_ONE, GPU_ZERO);
			// dstA = 0 where the block may go, then the arch times the block's alpha
			C2D_DrawRectSolid(x - 230, y - 230, 0.5f, 460, 460, C2D_Color32(0, 0, 0, 0));
			C2D_ImageTint t;
			C2D_AlphaImageTint(&t, arch_block[k][2]);
			C2D_DrawImageAt(mask, x + ARCH51_MASK_X, y + ARCH51_MASK_Y, 0.5f, &t, 1, 1);
			C2D_Flush();
			C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_RED | GPU_WRITE_GREEN | GPU_WRITE_BLUE);
			C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_DST_ALPHA, GPU_ONE_MINUS_DST_ALPHA, GPU_ZERO, GPU_ONE);
			C2D_DrawParams p = {{x + arch_block[k][0], y + arch_block[k][1], block.subtex->width, block.subtex->height},
			                    {-ARCH51_BLOCK_X, -ARCH51_BLOCK_Y}, 0.5f, archRot[k] * (float)M_PI / 180};
			C2D_DrawImage(block, &p, NULL);
			C2D_Flush();
		}
		// citro2d's own state back
		C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
		C2D_DrawImageAt(line, x + ARCH51_LINE_X, y + ARCH51_LINE_Y, 0.5f, NULL, 1, 1);
	}
}

// ---------- 9-03's grate ----------

// "9-03SwitchGround", twice at (1126.25, 407.35): its picture in BackGFX, its
// ground in Platforms. The switch sets BackGFX.Switched = true (lavalandGrate):
// playpause, Camcenter = the grate while Y < 120, then after 32 frames it goes
// down 3 a frame, shaking (x +-2), with the "WaterGurgle" sound, until Y > 160.
// Switched = "gone" (a clip of BackGFX's Crrent layer, only on frame 2, where
// Mario comes back in from 9-03-D): already down by 160.
#define GRATE_X 1126.25f
#define GRATE_Y 407.35f
static struct {
	bool on, moving;
	int count, arrive, shape;
	float dx, dy, Y;
	bool sounded;
} grate;
static C2D_SpriteSheet grateSheet;

static void grateInit(const Room *room)
{
	grate.on = !strcmp(room->id, "9-03");
	grate.moving = grate.sounded = false;
	grate.count = grate.arrive = 0;
	grate.dx = grate.dy = grate.Y = 0;
	grate.shape = -1;
	if (!grate.on) {
		if (grateSheet)
			C2D_SpriteSheetFree(grateSheet);
		grateSheet = NULL;
		return;
	}
	grate.shape = colAddShape(&mask_grate903, false);
	colPlaceShape(grate.shape, GRATE_X, GRATE_Y, 0, 1, 1);
	if (!grateSheet)
		grateSheet = C2D_SpriteSheetLoad("romfs:/gfx/grate903.t3x");
}

void lavalandGrate(void)
{
	if (grate.on && !grate.moving && grate.dy == 0)
		grate.moving = true;
}

static void grateUpdate(Mario *m)
{
	if (!grate.on)
		return;
	if (grate.arrive < 3 && ++grate.arrive == 3 && !grate.moving && grate.dy == 0) {
		// the Crrent layer's clip, frame 2: Switched = "gone"
		float b[4];
		if (marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]) && b[2] >= 1037.9f && b[0] <= 1187.9f
		    && b[3] >= 391.27f && b[1] <= 567.63f) {
			grate.dy = 160;
			colPlaceShape(grate.shape, GRATE_X, GRATE_Y + grate.dy, 0, 1, 1);
		}
	}
	if (!grate.moving)
		return;
	grate.count++;
	game.playpause = true;
	if (grate.count > 32) {
		if (!grate.sounded) {
			grate.sounded = true;
			sfxPlay(SFX_WATER_GURGLE);
		}
		grate.dx += grate.count % 2 == 0 ? 2 : -2;
		grate.dy += 3;
		grate.Y += 3;
		if (grate.Y > 160) {
			game.playpause = false;
			grate.moving = false;
		}
	}
	colPlaceShape(grate.shape, GRATE_X + grate.dx, GRATE_Y + grate.dy, 0, 1, 1);
}

static bool grateCamera(float *x, float *y)
{
	if (!grate.moving || grate.Y >= 120)
		return false;
	*x = GRATE_X + grate.dx;
	*y = GRATE_Y + grate.dy;
	return true;
}

static void grateDraw(float camX, float camY)
{
	if (!grate.on || !grateSheet)
		return;
	C2D_Image img = C2D_SpriteSheetGetImage(grateSheet, 0);
	float x = floorf(GRATE_X + grate.dx + originX - camX) + GRATE903_X;
	float y = floorf(GRATE_Y + grate.dy + originY - camY) + GRATE903_Y;
	if (x > 400 + VIEW_EXTRA || y > 240 || x + img.subtex->width < -VIEW_EXTRA || y + img.subtex->height < 0)
		return;
	C2D_DrawImageAt(img, x, y, 0.5f, NULL, 1, 1);
}

// ---------- 9-03-2 "The Cave of Empuzzlement" ----------

// The water ("9-03-2Water"'s Water Code, placed at y 0) follows BackGFX.waterlevel
// (-60 at first) by 2 a frame, set by four Switches to their own _y. A fifth sets
// Cannonvar: the cannon's enterFrame then sets cannonsetup (its lid opens) and
// Platforms.cannon.gotoAndStop(2) (a hole in the ground under it).
// "9-03-2 Floating Cannon" (BackGFX, "cannon") floats on the water and carries
// BackGFX.cannon2 (the cannon) and Platforms.cannon (its ground) with it.
// "3-1 Turbo Door" (BackGFX) breaks when Mario rams it going left with the Turbo
// nozzle; Platforms.turbodoor ("3-3 Turbo Break Ground") goes with it. 8-10 has
// the same door (in front of its Rainbow Star), drawn from the same atlas.
//
// M2-3's Water Code (placed at y 50) sets M2-3WaterLevel to 50 as it loads and
// follows it by 5 a frame (_y = Y), set by two Switches.
// Wet-Dry World (M2-1, M2-2) has the same water: its Water Code follows
// _root["M2-1WaterLevel"] (-200 as the course starts, kept from one room to the
// other: game.m21WaterLevel), with _y = Y + 420, and Switches that set it. M2-1
// has the same floating cannon, at (513.95, 412.7), whose cannon (cannon2) sets
// Cannonvar as it loads: open from the start.
static float floatX, floatY0, cgroundX; // 9-03-2: (850.3, -226.25), ground at 849.15
static float doorX, doorY;     // "3-1 Turbo Door": 9-03-2's (-111.6, -1038.4), 8-10's
static bool r9032, r810, rM2, rM21, rM23, cannonVar, cannonOpen;
static float waterLevel, waterY;
static struct {
	float y, yspeed, maxY;
	int shape;
} fc;
static struct {
	int shape, frame;   // the door's frame: 0 whole, 1 to 30 breaking, 31 gone
	float lastXs;
} td;
static C2D_SpriteSheet caveSheet;

static const struct { const char *room; float x, y; int kind; float level; } cave_switches[] = {
	{"9-03-2", 674, -51.25f, CAVE_LEVEL, -60},  // gotoAndStop("end"): waterlevel = -60
	{"9-03-2", 641.95f, -348.55f, CAVE_LEVEL, -348.55f},
	{"9-03-2", -22.5f, -751.35f, CAVE_LEVEL, -751.35f},
	{"9-03-2", 760.2f, -302.9f, CAVE_LEVEL, -302.9f},
	{"9-03-2", 2332.15f, 156.1f, CAVE_CANNON, 0},
	// _root["M2-1WaterLevel"] = n
	{"M2-1", 694.95f, -36.55f, CAVE_LEVEL, -430},
	{"M2-1", 1444.45f, 240.5f, CAVE_LEVEL, -180},
	{"M2-1", 705.35f, 420.3f, CAVE_LEVEL, 0},
	{"M2-2", -375.7f, 349.5f, CAVE_LEVEL, -80},
	{"M2-2", -929.6f, 181.1f, CAVE_LEVEL, -80 + (180 - 348)},
	// _root["M2-3WaterLevel"] = this._y (+ 20)
	{"M2-3", -1561.45f, 226.5f, CAVE_LEVEL, 226.5f},
	{"M2-3", -1545.4f, 1148, CAVE_LEVEL, 1168},
};

// Wet-Dry World's Water PLs: onClipEvent(load) _y = M2-1WaterLevel + 420, then
// kept between lo and hi (where it has these lines)
static const struct { const char *room; float x, y, lo, hi; } m2_water_pls[] = {
	{"M2-1", -61.05f, 192.95f, -9999, 420},
	{"M2-2", 157.3f, 219.55f, -9999, 9999},
	{"M2-2", 18.35f, 171.6f, -300, 9999},
	{"M2-2", -442.75f, 139.85f, -70, 385},
	{"M2-2", -745.65f, 318.6f, -70, 385},
	{"M2-2", -790.65f, -16.45f, -300, -40},
	{"M2-2", -304.7f, -39.45f, -300, -40},
	{"M2-2", -427.8f, -38.45f, -300, -40},
	{"M2-2", -647.65f, -19.4f, -140, -40},
};

float lavalandWaterPlStart(const char *room, float x, float y)
{
	for (int i = 0; i < (int)(sizeof(m2_water_pls) / sizeof(m2_water_pls[0])); i++)
		if (!strcmp(m2_water_pls[i].room, room) && fabsf(m2_water_pls[i].x - x) < 2 && fabsf(m2_water_pls[i].y - y) < 2)
			return fmaxf(fminf(game.m21WaterLevel + 420, m2_water_pls[i].hi), m2_water_pls[i].lo);
	return y;
}

int lavalandCaveSwitchKind(const char *room, float x, float y, float *level)
{
	for (int i = 0; i < (int)(sizeof(cave_switches) / sizeof(cave_switches[0])); i++) {
		if (!strcmp(cave_switches[i].room, room) && fabsf(cave_switches[i].x - x) < 2 && fabsf(cave_switches[i].y - y) < 2) {
			*level = cave_switches[i].level;
			return cave_switches[i].kind;
		}
	}
	return 0;
}

void lavalandCaveSwitch(int kind, float level)
{
	if (kind == CAVE_LEVEL && rM2)
		game.m21WaterLevel = level;
	else if (kind == CAVE_LEVEL)
		waterLevel = level;
	else if (kind == CAVE_CANNON)
		cannonVar = true;
}

float lavalandWaterLevel(void)
{
	return rM2 ? game.m21WaterLevel : waterLevel;
}

// M2-3's six "YI Arrow Animation" (FrontGFX, AdjustColor hue -135: the m23arrow
// atlas), over Mario. Each one's onClipEvent(enterFrame): when M2-3WaterLevel > 1000,
// _alpha -= 10, and at 0 it's removed.
static const struct { float x, y, a, b; } m23_arrows[] = {
	{-1549.4f, 1068.4f, -1, 0}, {-1617.4f, 1099.8f, -0.7071f, 0.7071f}, {-1474.4f, 1099.8f, -0.7071f, -0.7071f},
	{-1768.35f, 264.35f, -1, 0}, {-1767.35f, 596.45f, -1, 0}, {-1768.35f, 793.4f, -1, 0},
};
static C2D_SpriteSheet m23Sheet;
static int m23Frame, m23Alpha; // the arrows' frame (30, looping) and _alpha (they fade together)

static bool m23Init(const Room *room)
{
	m23Frame = 0;
	m23Alpha = 100;
	return sheetKeep(&m23Sheet, !strcmp(room->id, "M2-3"), "romfs:/gfx/m23arrow.t3x");
}

static void m23Update(void)
{
	if (!rM23)
		return;
	m23Frame = (m23Frame + 1) % 30;
	if (waterLevel > 1000 && m23Alpha > 0)
		m23Alpha -= 10;
}

static void m23Draw(float camX, float camY)
{
	if (!rM23 || !m23Sheet || m23Alpha <= 0)
		return;
	const SpriteFrame *f = &m23arrow_frames[m23arrow_anim_arrow_m23[m23Frame]];
	C2D_Image img = C2D_SpriteSheetGetImage(m23Sheet, f->image);
	C2D_ImageTint t;
	C2D_AlphaImageTint(&t, m23Alpha / 100.0f);
	for (int i = 0; i < (int)(sizeof(m23_arrows) / sizeof(m23_arrows[0])); i++) {
		float x = floorf(m23_arrows[i].x + originX - camX), y = floorf(m23_arrows[i].y + originY - camY);
		if (viewOutside(x, y, 40, 40, 40, 40))
			continue;
		C2D_DrawParams p = {{x, y, img.subtex->width, img.subtex->height}, {-f->x, -f->y}, 0.5f,
		                    atan2f(m23_arrows[i].b, m23_arrows[i].a)};
		C2D_DrawImage(img, &p, &t);
	}
}

static void caveInit(const Room *room)
{
	r9032 = !strcmp(room->id, "9-03-2");
	r810 = !strcmp(room->id, "8-10");
	rM21 = !strcmp(room->id, "M2-1");
	rM2 = rM21 || !strcmp(room->id, "M2-2");
	rM23 = !strcmp(room->id, "M2-3");
	cannonVar = cannonOpen = false;
	waterLevel = waterY = rM23 ? 50 : -60;
	floatX = 850.3f;
	floatY0 = -226.25f;
	cgroundX = 849.15f;
	if (rM2) {
		waterY = game.m21WaterLevel;
		waterSetLevel(waterY + 420); // Water Code, load: Y = M2-1WaterLevel, _y = Y + 420
	}
	if (rM21) {
		floatX = 513.95f;
		floatY0 = 412.7f;
		cgroundX = 513.95f - 1.15f;
		cannonVar = true; // cannon2's load: BackGFX.Cannonvar = true
	}
	fc.shape = td.shape = -1;
	td.frame = 0;
	td.lastXs = 0;
	if (r810) {
		// its door at (-597.55, -19.25), Platforms' "3-3 Turbo Break Ground" at (-606.45, -19.05)
		doorX = -597.55f;
		doorY = -19.25f;
		td.shape = colAddShape(&mask_turbo903, false);
		colPlaceShape(td.shape, -606.45f, -19.05f, 0, 1, 1);
		if (!caveSheet)
			caveSheet = C2D_SpriteSheetLoad("romfs:/gfx/cave903.t3x");
		return;
	}
	if (!r9032 && !rM21) {
		if (caveSheet)
			C2D_SpriteSheetFree(caveSheet);
		caveSheet = NULL;
		return;
	}
	if (r9032)
		waterSetLevel(waterY); // Water Code, load: _y = Y = waterlevel
	fc.y = fc.maxY = floatY0;
	fc.yspeed = 0;
	fc.shape = colAddShape(&mask_cannon903_0, false);
	colPlaceShape(fc.shape, cgroundX, fc.y, 0, 1, 1);
	if (rM21) {
		if (!caveSheet)
			caveSheet = C2D_SpriteSheetLoad("romfs:/gfx/cave903.t3x");
		return;
	}
	doorX = -111.6f;
	doorY = -1038.4f;
	td.shape = colAddShape(&mask_turbo903, false);
	colPlaceShape(td.shape, -100.15f, -1045.75f, 0, 1, 1);
	if (!caveSheet)
		caveSheet = C2D_SpriteSheetLoad("romfs:/gfx/cave903.t3x");
}

// HitTest("Water", X, Y) of the floating cannon: the water there, or BPlatforms
// at the cannon itself
static bool floatHit(float x, float y)
{
	return waterHit(x, y) || colSemi(floatX, fc.y);
}

static void turboDoorUpdate(Mario *m, const MarioInput *in)
{
	// the Turbo Door: hitTest of (Char._x - wide * 1.5, Char._y - tall / 2), the
	// FLUDD button held, water in the tank, the Turbo nozzle, xspeed < -7. The
	// original lets Mario into the ground behind the door for a frame at that
	// speed, so that the point reaches the door; here the wall stops him at once:
	// the point is taken where his speed of the frame before would have put him
	if (td.frame == 0 && !game.playpause) {
		float px = fminf(m->x, m->prevX + td.lastXs) - m->wide * 1.5f, py = m->y - m->tall / 2.0f;
		const short *c = cave903_corners[1];
		bool hit = px >= doorX + c[0] && px <= doorX + c[0] + 19 && py >= doorY + c[1] && py <= doorY + c[1] + 83;
		if (hit && in->fludd && m->water > 0 && m->power >= 0 && m->fludd == FLUDD_TURBO
		    && (m->xspeed < -7 || td.lastXs < -7)) {
			td.frame = 1;
			colEnableShape(td.shape, false); // Platforms.turbodoor.gotoAndStop(2)
		}
	} else if (td.frame > 0 && td.frame < 31 && !game.playpause) {
		td.frame++;
	}
	td.lastXs = m->xspeed;
}

static void caveUpdate(Mario *m, const MarioInput *in)
{
	if (r810)
		turboDoorUpdate(m, in);
	if (!r9032 && !rM2 && !rM23)
		return;
	if (!game.playpause) {
		// Water Code: Y moves 2 a frame towards waterlevel (M2-3: 5)
		float level = lavalandWaterLevel(), step = rM23 ? 5 : 2, near = rM23 ? 5 : 3;
		if (waterY - level > near)
			waterY -= step;
		else if (waterY - level < -near)
			waterY += step;
		waterSetLevel(rM2 ? waterY + 420 : rM23 ? waterY - 50 : waterY);
	}
	if (!r9032 && !rM21)
		return;
	// the floating cannon (its onEnterFrame doesn't wait for playpause)
	fc.yspeed *= 0.7f;
	if (floatHit(floatX, fc.y)) {
		int n = 0;
		for (int i = 0; i < 7; i++)
			n += floatHit(floatX, fc.y - i * 2);
		fc.yspeed -= n / 10.0f;
	} else {
		fc.yspeed += 1;
	}
	fc.y = fminf(fc.y + fc.yspeed, fc.maxY);
	cannonsFloat(fc.y);
	colPlaceShape(fc.shape, cgroundX, fc.y, 0, 1, 1);
	// the cannon's enterFrame: Cannonvar, and Char.attack false
	if (cannonVar && !cannonOpen && m->action == ACT_NONE && !game.playpause) {
		cannonOpen = true;
		cannonsSetup();
		colSetShapeMask(fc.shape, &mask_cannon903_1);
	}
	if (r9032)
		turboDoorUpdate(m, in);
}

static void caveDraw(float camX, float camY)
{
	if (!(r9032 || r810 || rM21) || !caveSheet)
		return;
	const short *c = cave903_corners[0];
	if (r9032 || rM21)
		C2D_DrawImageAt(C2D_SpriteSheetGetImage(caveSheet, 0), floorf(floatX + originX - camX) + c[0],
		                floorf(fc.y + originY - camY) + c[1], 0.5f, NULL, 1, 1);
	if ((r9032 || r810) && td.frame < 31) {
		c = cave903_corners[1 + td.frame];
		C2D_DrawImageAt(C2D_SpriteSheetGetImage(caveSheet, 1 + td.frame), floorf(doorX + originX - camX) + c[0],
		                floorf(doorY + originY - camY) + c[1], 0.5f, NULL, 1, 1);
	}
}

// ---------- the currents' streaks (9-03, 9-10-2) ----------

// "Water Current Animation" (FrontGFX): one of the four pictures of "9-10-2 Water
// Current Item" (random(4), picked as the clip starts its frame 0) goes 200 along
// the clip's x axis in 59 frames, fading in (frames 0-9) and out (49-59). Frames
// 60-114 are empty; frame 60: gotoAndPlay(random(30) + _currentframe) and
// _y += random(10) - 5. Each clip starts on gotoAndPlay(random(100) + 1).
#define MAX_CURRENTS 40
#define CURRENT_FRAMES 115
typedef struct {
	const CurrentDef *def;
	int frame, pic;
	float dy;
} Current;
static Current currents[MAX_CURRENTS];
static int currentCount;
static C2D_SpriteSheet currentSheet;

static void currentFrame(Current *c)
{
	if (c->frame == 0)
		c->pic = rand() % 4;
	if (c->frame == 60) {
		c->frame += rand() % 30;
		c->dy += rand() % 10 - 5;
	}
}

static void currentsInit(const Room *room)
{
	currentCount = 0;
	for (int i = 0; i < (int)(sizeof(current_defs) / sizeof(current_defs[0])) && currentCount < MAX_CURRENTS; i++) {
		if (strcmp(current_defs[i].room, room->id))
			continue;
		Current *c = &currents[currentCount++];
		c->def = &current_defs[i];
		c->frame = rand() % 100;
		c->pic = rand() % 4;
		c->dy = 0;
		currentFrame(c);
	}
	sheetKeep(&currentSheet, currentCount > 0, "romfs:/gfx/current.t3x");
}

static void currentsUpdate(void)
{
	for (int i = 0; i < currentCount; i++) {
		Current *c = &currents[i];
		if (++c->frame >= CURRENT_FRAMES)
			c->frame = 0;
		currentFrame(c);
	}
}

static void currentsDraw(float camX, float camY)
{
	if (!currentSheet)
		return;
	for (int i = 0; i < currentCount; i++) {
		const Current *c = &currents[i];
		int f = c->frame;
		if (f >= 59)
			continue; // frame 59: alpha 0, then nothing
		// the item's tween: (0, 0) alpha 0, (30.5, 0) on 9, (166.1, 0) on 49, (200, 0) alpha 0 on 59
		float x, alpha = 1;
		if (f < 9) {
			x = 30.5f * f / 9;
			alpha = f / 9.0f;
		} else if (f < 49) {
			x = 30.5f + (166.1f - 30.5f) * (f - 9) / 40;
		} else {
			x = 166.1f + (200 - 166.1f) * (f - 49) / 10;
			alpha = 1 - (f - 49) / 10.0f;
		}
		if (alpha <= 0)
			continue;
		const CurrentDef *d = c->def;
		float u = x + current_corners[c->pic][0], v = current_corners[c->pic][1];
		float px = d->a * u + d->c * v + d->tx + originX - camX;
		float py = d->b * u + d->d * v + d->ty + c->dy + originY - camY;
		if (px < -120 || px > 520 || py < -120 || py > 360)
			continue;
		C2D_Image img = C2D_SpriteSheetGetImage(currentSheet, c->pic);
		float sx = hypotf(d->a, d->b), sy = sx > 0 ? (d->a * d->d - d->b * d->c) / sx : 0;
		C2D_DrawParams dp = {
			{ px, py, img.subtex->width * sx / CURRENT_SCALE, img.subtex->height * sy / CURRENT_SCALE },
			{ 0, 0 }, 0.5f, atan2f(d->b, d->a)
		};
		C2D_ImageTint tint;
		C2D_AlphaImageTint(&tint, alpha);
		C2D_DrawImage(img, &dp, alpha < 1 ? &tint : NULL);
	}
}

// ---------- 8-10-b: the grey blocks ----------
// "8-10-bBlock" (BackGFX) and "8-10-bBlock 2" (Platforms): onClipEvent(enterFrame)
// _y = sink1._y (the picture 3 higher), or (sink2._y + sink3._y) / 2
static struct {
	bool on;
	int sink[3];      // sink1, sink2, sink3 in sinks[]
	int shape[2];
	float y[2];
	C2D_SpriteSheet sheet;
} blocks;

static int sinkNear(float x)
{
	int best = -1;
	for (int i = 0; i < sinkCount; i++)
		if (best < 0 || fabsf(sinks[i].x - x) < fabsf(sinks[best].x - x))
			best = i;
	return best;
}

// 8-E5-2's "Lava Rock#2Special Clip" (FrontGFX, at the place of the Sinking Lava
// Platform lavarock2): the same lava rock as its frame 17, over Mario, whose
// onEnterFrame puts it at lavarock2._y
static int frontRock = -1;

static void blocksInit(const Room *room)
{
	frontRock = !strcmp(room->id, "8-E5-2") ? sinkNear(-762.95f) : -1;
	if (frontRock >= 0 && sinks[frontRock].frame != 17)
		frontRock = -1;
	blocks.on = !strcmp(room->id, "8-10-b") && sinkCount >= 3;
	sheetKeep(&blocks.sheet, blocks.on, "romfs:/gfx/block810b.t3x");
	if (!blocks.on)
		return;
	// sink1 (230.75, -1233.45), sink2 (-96.05), sink3 (-275.25) in BackGFX
	blocks.sink[0] = sinkNear(230.75f);
	blocks.sink[1] = sinkNear(-96.05f);
	blocks.sink[2] = sinkNear(-275.25f);
	for (int i = 0; i < 2; i++) {
		blocks.y[i] = block810b_at[i][1];
		blocks.shape[i] = colAddShape(&block810b_mask, false);
		colPlaceShape(blocks.shape[i], block810b_at[i][0], blocks.y[i], 0, 1, 1);
	}
}

static void blocksUpdate(void)
{
	if (!blocks.on)
		return;
	blocks.y[0] = sinks[blocks.sink[0]].y;
	blocks.y[1] = (sinks[blocks.sink[1]].y + sinks[blocks.sink[2]].y) / 2;
	for (int i = 0; i < 2; i++)
		colPlaceShape(blocks.shape[i], block810b_at[i][0], blocks.y[i], 0, 1, 1);
}

static void blocksDraw(float camX, float camY)
{
	if (!blocks.on || !blocks.sheet)
		return;
	C2D_Image img = C2D_SpriteSheetGetImage(blocks.sheet, 0);
	for (int i = 0; i < 2; i++)
		C2D_DrawImageAt(img, floorf(block810b_at[i][0] + BLOCK810B_PIC_X + originX - camX),
		                floorf(blocks.y[i] - 3 + BLOCK810B_PIC_Y + originY - camY), 0.5f, NULL, 1, 1);
}

void lavalandDrawBack(float camX, float camY)
{
	grateDraw(camX, camY);
	caveDraw(camX, camY);
	blocksDraw(camX, camY);
	// 5-2's Spinning Ground GFX is on BackGFX's bottom layer (Back Castle),
	// under its platforms, Silver Stars and coins
	wheelsDraw(camX, camY, false);
}

// ----------

static void addSkeleton(const RoomEntity *e)
{
	if (skelCount >= MAX_SKELETONS)
		return;
	Skeleton *k = &skels[skelCount++];
	memset(k, 0, sizeof(*k));
	k->x = k->saveX = e->x - originX;
	k->y = k->saveY = e->y - originY;
	k->dir = k->saveDir = paramNum(e->text, "_xscale", 100) < 0 ? -1 : 1;
	k->frame = k->saveFrame = paramIs(e->text, "frame", "run", false) ? SK_RUN : SK_FLY;
	k->flyx = paramNum(e->text, "flyxspeed", 1.5f + frand() * 0.5f);
	k->flyy = paramNum(e->text, "flyyspeed", -0.1f - frand() * 0.2f);
	k->run = paramNum(e->text, "runspeed", 2 + frand() * 1.5f);
	k->air = true;
	k->anim = k->frame == SK_FLY ? rand() % 18 : 0;
}

// 9-08: the Skeleton Goonies of a frame of BackGFX ("bgframe")
void lavalandAddFrame(const Room *room, int frame)
{
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind == ENT_SKELETON && ENTITY_SWITCHED(e) && (int)paramNum(e->text, "bgframe", 0) == frame)
			addSkeleton(e);
	}
}

bool lavalandInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	flameCount = sinkCount = skelCount = boneCount = cannonCount = blargCount = rayCount = 0;
	r54 = !strcmp(room->id, "5-4");
	fireCount = vcount = 0;
	if (r54 && !strcmp(prevRoom, "5-6"))
		game.l5VolErupt = true;
	volcano = -1;
	if (r54 && game.l5VolErupt) {
		game.l5VolStar = false;
		volcano = 0;
		sfxPrefetch(SFX_VOLCANO, LOAD_NOW); // looped on its first frame
	}
	wheelsInit(room);
	currentsInit(room);
	grateInit(room);
	caveInit(room);
	bool m23ok = m23Init(room);
	bool m21 = !strcmp(room->id, "M2-1"), m23 = !strcmp(room->id, "M2-3");
	r55 = !strcmp(room->id, "5-5") || m21 || m23;
	switchPL = false;
	swAlpha = 0;
	swGround = -1;
	if (r55) {
		// SwitchPL = false as the room starts
		swDur = m21 ? 320 : m23 ? 1000 : 640;
		swWait0 = m21 || m23 ? 32 : 64;
		swPic = m21 ? 0 : m23 ? 1 : -1; // in splSheet, else LAVALAND2_SWITCH55
		swX = m21 ? 409.55f : m23 ? -624.65f : SWITCH55_X;
		swY = m21 ? 163.2f : m23 ? 171.55f : SWITCH55_Y;
		swGround = colAddShape(m21 ? &mask_spl21 : m23 ? &mask_spl23 : &mask_switch55, false);
		colPlaceShape(swGround, m21 ? 0 : m23 ? -624.2f : SWITCH55_X, m21 ? 0 : m23 ? 170.95f : SWITCH55_Y, 0, 1, 1);
		colEnableShape(swGround, false);
	}
	sheetKeep(&splSheet, r55 && swPic >= 0, "romfs:/gfx/switchpl.t3x");
	enter56 = r56 = !strcmp(room->id, "5-6");
	lavaCount = 0;
	lavaY = LAVA56_Y;
	shake = 0;
	lavaGround = -1;
	if (r56) {
		// 5-6FrontLava, frame 1: if (_root.CharHP <= 0) CharHP = 8
		if (game.hp <= 0)
			game.hp = 8;
		lavaGround = colAddShape(&mask_lava56_ground, false);
		colPlaceShape(lavaGround, 29.9f, lavaY, 0, 1, 1);
	}
	dry = enter56 || !strcmp(room->id, "5-5");
	strncpy(prevRoom, room->id, sizeof(prevRoom) - 1);
	roomX0 = -originX;
	roomY0 = -originY;
	roomX1 = room->width - originX;
	roomY1 = room->height - originY;
	bool later = false;
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind == ENT_FLAME_TOWER && flameCount < MAX_FLAMES) {
			Flame *f = &flames[flameCount++];
			memset(f, 0, sizeof(*f));
			f->x = e->x - originX;
			f->y = e->y - originY;
			placement(e, f->m);
			// OnWait 64 and OffWait 92 unless set ("endless": on for good)
			f->onWait = paramIs(e->text, "OnWait", "endless", false) ? -1 : (int)paramNum(e->text, "OnWait", 64);
			f->offWait = (int)paramNum(e->text, "OffWait", 92);
			f->offstart = (int)paramNum(e->text, "offstart", 0);
			f->graphic = paramIs(e->text, "graphic", "true", false);
			f->visible = true;
		} else if (e->kind == ENT_SKELETON) {
			if (ENTITY_SWITCHED(e))
				later = true; // 9-08's, with a frame of BackGFX (lavalandAddFrame)
			else
				addSkeleton(e);
		} else if (e->kind == ENT_BLAST_CANNON && cannonCount < MAX_CANNONS) {
			cannons[cannonCount++] = (Cannon){ e->x - originX, e->y - originY, rand() % 200 };
		} else if (e->kind == ENT_LAVA_RAY && rayCount < MAX_RAYS) {
			addRay(e, room->id);
		} else if (e->kind == ENT_BLARG && blargCount < MAX_BLARGS) {
			blargs[blargCount++] = (Blarg){ e->x - originX, e->y - originY, 31, 1, false, false };
		} else if (e->kind == ENT_SINK_PL && sinkCount < MAX_SINKS) {
			Sink *s = &sinks[sinkCount++];
			memset(s, 0, sizeof(*s));
			s->x = e->x - originX;
			s->y = s->saveY = e->y - originY;
			placement(e, s->m);
			s->fall1 = paramNum(e->text, "fallspeed1", 0.2f);
			s->fall2 = paramNum(e->text, "fallspeed2", 0.8f);
			s->rise1 = paramNum(e->text, "risespeed1", 0.1f);
			s->rise2 = paramNum(e->text, "risespeed2", 0.85f);
			s->deep = paramNum(e->text, "deepness", 32);
			s->sinktime = (int)paramNum(e->text, "sinktime", 32);
			s->frame = (int)paramNum(e->text, "frame", 1);
			if (s->frame < 1 || s->frame > 27)
				s->frame = 1;
			s->offcount = s->sinktime;
			s->shape = colAddShape(mask_sink[s->frame - 1], false);
			colPlaceShape(s->shape, s->x, s->y, 0, s->m[0], s->m[3]);
		}
	}
	blocksInit(room);
	archesInit(room);
	bool need = flameCount || sinkCount || skelCount || r54 || later;
	sheetKeep(&sheet, need, "romfs:/gfx/lavaland.t3x");
	bool need2 = cannonCount || blargCount || r56 || r55;
	sheetKeep(&sheet2, need2, "romfs:/gfx/lavaland2.t3x");
	return (!need || sheet) && (!need2 || sheet2) && (!wheelCount || wheelSheet) && (!grate.on || grateSheet) && (!(r9032 || r810 || rM21) || caveSheet) && (!currentCount || currentSheet) &&
	       (!blocks.on || blocks.sheet) && m23ok;
}

void lavalandExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	if (sheet2)
		C2D_SpriteSheetFree(sheet2);
	sheet2 = NULL;
	if (wheelSheet)
		C2D_SpriteSheetFree(wheelSheet);
	wheelSheet = NULL;
	if (archSheet)
		C2D_SpriteSheetFree(archSheet);
	archSheet = NULL;
	r51 = false;
	wheelCount = 0;
	if (grateSheet)
		C2D_SpriteSheetFree(grateSheet);
	grateSheet = NULL;
	grate.on = false;
	if (caveSheet)
		C2D_SpriteSheetFree(caveSheet);
	caveSheet = NULL;
	r9032 = r810 = rM2 = rM21 = rM23 = false;
	if (m23Sheet)
		C2D_SpriteSheetFree(m23Sheet);
	m23Sheet = NULL;
	if (splSheet)
		C2D_SpriteSheetFree(splSheet);
	splSheet = NULL;
	if (blocks.sheet)
		C2D_SpriteSheetFree(blocks.sheet);
	blocks.sheet = NULL;
	blocks.on = false;
	if (currentSheet)
		C2D_SpriteSheetFree(currentSheet);
	currentSheet = NULL;
	currentCount = 0;
	if (volcanoSound)
		sfxLoop(SFX_VOLCANO, false);
	volcanoSound = false;
	flameCount = sinkCount = skelCount = boneCount = cannonCount = blargCount = rayCount = 0;
}

void lavalandUpdate(Mario *m, const MarioInput *in, float camX, float camY)
{
	if (game.paused)
		return;
	for (int i = 0; i < flameCount; i++) {
		flameUpdate(&flames[i], m, camX, camY);
		flames[i].pic++;
	}
	for (int i = 0; i < sinkCount; i++)
		sinkUpdate(&sinks[i], m);
	blocksUpdate();
	for (int i = 0; i < skelCount; i++)
		skelUpdate(&skels[i], m, camX, camY);
	bonesUpdate();
	volcanoUpdate(m, camX, camY);
	if (r56)
		lava56Update(m);
	switchUpdate55();
	grateUpdate(m);
	caveUpdate(m, in);
	m23Update();
	currentsUpdate();
	wheelUpdate(m);
	// (its onEnterFrame: a._rotation += 1; c._rotation -= 1.1)
	archRot[0] += arch_block[0][3];
	archRot[1] += arch_block[1][3];
	for (int i = 0; i < cannonCount; i++)
		cannonUpdate(&cannons[i], camX, camY);
	for (int i = 0; i < blargCount; i++)
		blargUpdate(&blargs[i], m);
	for (int i = 0; i < rayCount; i++) {
		rays[i].wave += 0.05f;
		if (rays[i].moving && !game.playpause)
			rays[i].x -= 1.5f;
	}
}

// a Flash placement (a, b, c, d, tx, ty) of an image of the atlas
static void drawPlaced(int idx, float a, float b, float c, float d, float x, float y);

static void drawSpriteIn(C2D_SpriteSheet sh, const SpriteFrame *f, float x, float y, int dir, float angle, float alpha)
{
	C2D_Image img = C2D_SpriteSheetGetImage(sh, f->image);
	float w = img.subtex->width;
	C2D_DrawParams p = {{x, y, dir < 0 ? -w : w, img.subtex->height}, {dir < 0 ? img.subtex->width + f->x : -f->x, -f->y},
	                    0.5f, angle};
	C2D_ImageTint t;
	C2D_AlphaImageTint(&t, fmaxf(fminf(alpha, 1), 0));
	C2D_DrawImage(img, &p, &t);
}

static void drawSprite(int idx, float x, float y, int dir, float angle, float alpha)
{
	drawSpriteIn(sheet, &lavaland_frames[idx], x, y, dir, angle, alpha);
}

static void drawPlaced(int idx, float a, float b, float c, float d, float x, float y)
{
	const SpriteFrame *f = &lavaland_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->image);
	float sx = hypotf(a, b);
	if (sx < 1e-4f)
		return;
	float angle = atan2f(b, a), sy = (a * d - b * c) / sx;
	if (sy < 0) {
		sx = -sx;
		sy = -sy;
		angle += (float)M_PI;
	}
	float w = img.subtex->width * fabsf(sx), h = img.subtex->height * sy;
	C2D_DrawParams p = {{x, y, sx < 0 ? -w : w, h}, {sx < 0 ? (img.subtex->width + f->x) * -sx : -f->x * sx, -f->y * sy},
	                    0.5f, angle};
	C2D_DrawImage(img, &p, NULL);
}

void lavalandDraw(float camX, float camY)
{
	// the eruption's big rock (its Layer 4), still there on "End" once L5VolStar
	int vf = volcano >= 0 ? (volcano < 97 ? volcano : 97) : (r54 && game.l5VolStar ? 97 : 0);
	if (sheet && vf > 0 && !isnan(volcano_rock[vf][0])) {
		drawSprite(LAVALAND_BIG_ROCK, ERUPTION_X + volcano_rock[vf][0] + originX - camX,
		           ERUPTION_Y + volcano_rock[vf][1] + originY - camY, 1, 0, 1);
	}
	for (int i = 0; sheet2 && i < cannonCount; i++) {
		float x = floorf(cannons[i].x + originX - camX), y = floorf(cannons[i].y + originY - camY);
		if (!viewOutside(x, y, 80, 60, 40, 60))
			drawSpriteIn(sheet2, &lavaland2_frames[lavaland2_cannon[cannons[i].frame]], x, y, 1, 0, 1);
	}
	for (int i = 0; sheet2 && i < blargCount; i++) {
		const Blarg *b = &blargs[i];
		float x = floorf(b->x + originX - camX), y = floorf(b->y + originY - camY);
		if (!viewOutside(x, y, 60, 60, 60, 60))
			drawSpriteIn(sheet2, &lavaland2_frames[lavaland2_blarg[b->frame]], x, y, b->dir, 0, 1);
	}
	if (sheet2 && r56)
		drawSpriteIn(sheet2, &lavaland2_frames[LAVALAND2_LAVA56], floorf(LAVA56_X + originX - camX),
		             floorf(lavaY + originY - camY), 1, 0, 1);
	if (r55 && swAlpha > 0 && swPic >= 0 && splSheet) {
		const SpriteFrame *f = &switchpl_frames[swPic];
		C2D_Image img = C2D_SpriteSheetGetImage(splSheet, f->image);
		C2D_DrawParams p = {{floorf(swX + originX - camX), floorf(swY + originY - camY), img.subtex->width * 2, img.subtex->height * 2},
		                    {-f->x * 2, -f->y * 2}, 0.5f, 0};
		C2D_ImageTint t;
		C2D_AlphaImageTint(&t, fminf(swAlpha / 100, 1));
		C2D_DrawImage(img, &p, &t);
	} else if (sheet2 && r55 && swAlpha > 0)
		drawSpriteIn(sheet2, &lavaland2_frames[LAVALAND2_SWITCH55], floorf(swX + originX - camX),
		             floorf(swY + originY - camY), 1, 0, swAlpha / 100);
	if (!sheet)
		return;
	for (int i = 0; i < sinkCount; i++) {
		const Sink *s = &sinks[i];
		float x = floorf(s->x + originX - camX), y = floorf(s->y + originY - camY);
		if (viewOutside(x, y, 900, 450, 900, 450))
			continue;
		drawPlaced(lavaland_sink[s->frame - 1], s->m[0], s->m[1], s->m[2], s->m[3], x, y);
	}
	for (int i = 0; i < skelCount; i++) {
		const Skeleton *k = &skels[i];
		float x = floorf(k->x + originX - camX), y = floorf(k->y + originY - camY);
		if (viewOutside(x, y, 40, 40, 40, 40))
			continue;
		int idx = k->frame == SK_FLY ? lavaland_skel_fly[k->anim % 18]
		        : k->frame == SK_RUN ? lavaland_skel_run[k->anim % 6] : k->anim < 2 ? lavaland_skel_gone[k->anim] : -1;
		if (idx >= 0)
			drawSprite(idx, x, y, k->dir, 0, 1);
	}
	for (int i = 0; i < boneCount; i++) {
		const Bone *b = &bones[i];
		float x = floorf(b->x + originX - camX), y = floorf(b->y + originY - camY);
		if (!viewOutside(x, y, 10, 10, 10, 10))
			drawSprite(lavaland_skel_bone[0], x, y, 1, b->rot * (float)M_PI / 180, b->alpha / 100);
	}
	for (int i = 0; i < flameCount; i++) {
		const Flame *f = &flames[i];
		const FlameFrame *ff = &flame_frames[f->frame];
		if (!f->visible || (ff->a == 0 && ff->d == 0))
			continue;
		float x = floorf(f->x + originX - camX), y = floorf(f->y + originY - camY);
		if (viewOutside(x, y, 120, 120, 120, 120))
			continue;
		// the instance's placement times the picture's in the clip
		const float *M = f->m;
		float a = M[0] * ff->a + M[2] * ff->b, b = M[1] * ff->a + M[3] * ff->b;
		float c = M[0] * ff->c + M[2] * ff->d, d = M[1] * ff->c + M[3] * ff->d;
		float tx = M[0] * ff->tx + M[2] * ff->ty, ty = M[1] * ff->tx + M[3] * ff->ty;
		drawPlaced(lavaland_flame[(f->pic / 2) % 4], a, b, c, d, x + tx, y + ty);
	}
}

void lavalandDrawFrontGFX(float camX, float camY)
{
	if (sheet && frontRock >= 0 && frontRock < sinkCount) {
		const Sink *s = &sinks[frontRock];
		float x = floorf(s->x + originX - camX), y = floorf(s->y + originY - camY);
		if (!viewOutside(x, y, 900, 450, 900, 450))
			drawPlaced(lavaland_sink[s->frame - 1], s->m[0], s->m[1], s->m[2], s->m[3], x, y);
	}
	wheelsDraw(camX, camY, true);
	archesDraw(camX, camY);
	m23Draw(camX, camY);
}
