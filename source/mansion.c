// Boo's Mansion: see mansion.h.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "mansion.h"
#include "camera.h"
#include "castle.h"
#include "collision.h"
#include "game.h"
#include "hints.h"
#include "music.h"
#include "params.h"
#include "platforms.h"
#include "rooms.h"
#include "sfx.h"
#include "trap.h"
#include "world.h"
#include "mansion_sprites.h"
#include "platform_masks.h"
#include "snapbook_data.h"

#define MAX_BOOS 48
#define MAX_KEYS 2

static C2D_SpriteSheet sheet, bookSheet, kingSheet, kingSheet2; // kingSheet2: King Boo's defeat
static int originX, originY;

static bool boxes(const float a[4], const float b[4])
{
	return a[0] <= b[2] && a[2] >= b[0] && a[1] <= b[3] && a[3] >= b[1];
}

static float frand(void)
{
	return rand() / (RAND_MAX + 1.0f);
}

// ---------- Boos ----------

// "Ghost Frames": Chase and Idle show "YI Boo 1", Hide "YI Boo 2"; "Die" isn't
// a label, so the clip keeps the frame it had
typedef enum { B_IDLE, B_CHASE, B_HIDE, B_DIE } BooFrame;

typedef struct {
	float x, y, xspeed, yspeed;
	float scale;
	int dir;             // _xscale > 0: 1 (it faces right), else -1
	BooFrame frame;
	int image;           // what "clip" shows: 0 (YI Boo 1) or 1 (YI Boo 2)
	float alpha;         // _alpha, 0 to 100
	float rot;           // clip._rotation
	float rotmovement, clipY;
	int count;
	u32 tint;            // its instance's tint (the switches' Boos), 0 for none
	float tintAmount;
	int kb;              // 4-10's that come with King Boo's HP (FrontGFX frames 2 and 3), else 0
} Boo;

static Boo boos[MAX_BOOS];
static int booCount;

static void addBoo(const RoomEntity *e, float x, float y)
{
	if (booCount >= MAX_BOOS)
		return;
	const char *p = e->text ? e->text : "";
	Boo *b = &boos[booCount++];
	memset(b, 0, sizeof *b);
	b->x = x;
	b->y = y;
	// "_yscale = scale * 100": with no scale (NaN) Flash leaves it as placed
	b->scale = paramNum(p, "scale", 1);
	b->dir = paramNum(p, "_xscale", 100) > 0 ? 1 : -1;
	b->alpha = paramNum(p, "_alpha", 100);
	b->frame = B_IDLE;
	b->kb = (int)paramNum(p, "kb", 0);
	const char *t = paramFind(p, "tint");
	if (t) {
		unsigned c = strtoul(t, NULL, 16);
		b->tint = C2D_Color32(c >> 16, c >> 8 & 0xFF, c & 0xFF, 255);
		b->tintAmount = paramNum(p, "tintm", 1);
	}
}

// a Lineless Movieclip in the Boo (a, d, tx, ty): 56.5 x 56.5, its bottom at ty
static void partBox(const Boo *b, float a, float d, float tx, float ty, float box[4])
{
	float x0 = tx - 28.25f * a, x1 = tx + 28.25f * a;
	if (b->dir < 0) {
		float t = x0;
		x0 = -x1;
		x1 = -t;
	}
	box[0] = b->x + x0 * b->scale;
	box[2] = b->x + x1 * b->scale;
	box[1] = b->y + (ty - 56.5f * d) * b->scale;
	box[3] = b->y + ty * b->scale;
}

static void booUpdate(Boo *b, Mario *m)
{
	float xd = m->x - b->x, yd = m->y - b->y;
	float dist = sqrtf(xd * xd + yd * yd);
	// Char._xscale > 0: Mario faces left (facing 1)
	bool marioLeft = m->facing > 0;
	if (b->frame != B_DIE) {
		if (dist < 500 && fabsf(yd) < 300) {
			if (fabsf(yd) < fabsf(xd) * 2) {
				if (xd < -10 && marioLeft && b->dir < 0) {
					b->frame = B_CHASE;
					b->xspeed -= 0.5f;
					b->yspeed += fminf(fmaxf(yd / 30, -0.3f), 0.3f);
					b->dir = -1;
				} else if (xd < -10 && !marioLeft && b->dir < 0) {
					b->frame = B_HIDE;
				} else if (b->dir < 0) {
					b->frame = B_IDLE;
				}
				if (xd > 10 && !marioLeft && b->dir > 0) {
					b->frame = B_CHASE;
					b->xspeed += 0.5f;
					b->yspeed += fminf(fmaxf(yd / 30, -0.3f), 0.3f);
					b->dir = 1;
				} else if (xd > 10 && marioLeft && b->dir > 0) {
					b->frame = B_HIDE;
				} else if (b->dir > 0) {
					b->frame = B_IDLE;
				}
			} else {
				b->frame = B_IDLE;
			}
		} else {
			b->frame = B_IDLE;
		}
	}
	// head: (0.442, 0.283) at (0.5, 0); body: (0.513, 0.273) at (-1.5, 14.65)
	float head[4], body[4], mb[4], f[4];
	partBox(b, 0.442f, 0.283f, 0.5f, 0, head);
	partBox(b, 0.513f, 0.273f, -1.5f, 14.65f, body);
	bool hasBody = marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]);
	bool bodyHit = hasBody && boxes(body, mb);
	bool dive = m->action == ACT_DIVE && fabsf(m->xspeed) > 0.3f;
	bool turbo = marioTurboDash(m, 6.999f);
	bool open = b->frame != B_DIE && b->frame != B_HIDE;
	if (marioFeetBox(m, &f[0], &f[1], &f[2], &f[3]) && boxes(head, f) && m->air && m->yspeed > 0 && open) {
		b->frame = B_DIE;
		b->yspeed += fmaxf(m->yspeed, 0) + 5;
		b->xspeed += m->xspeed / 2;
		m->yspeed = m->yspeed / 2 - 13;
		sfxPlay(SFX_IMPACT);
	}
	open = b->frame != B_DIE && b->frame != B_HIDE;
	if (bodyHit && dive && open) {
		b->frame = B_DIE;
		b->yspeed -= 7;
		b->xspeed += m->xspeed / 2;
	}
	open = b->frame != B_DIE && b->frame != B_HIDE;
	if (bodyHit && turbo && open) {
		b->frame = B_DIE;
		b->yspeed -= 7;
		b->xspeed += m->xspeed / 2;
	}
	// the water (the spin, the jets): "a || b || c || (d && ...)" in the original,
	// so the body hit by it doesn't check the frame
	if (marioWaterHits(m, body) || marioWaterHits(m, head)) {
		b->frame = B_DIE;
		b->yspeed -= 9;
		b->xspeed += frand() * 8 - 4;
	}
	open = b->frame != B_DIE && b->frame != B_HIDE;
	if (bodyHit && !dive && !turbo && open) {
		bool sound = m->blink <= 0;
		marioHit(m, 1, 90, -5, m->x > b->x ? 7 : -7, 7, HIT_VOICE, false);
		if (m->blink > 0 && sound)
			sfxPlay(SFX_BOO);
	}
	if (b->frame == B_IDLE) {
		b->xspeed += b->dir > 0 ? 0.3f : -0.3f;
		b->count += rand() % 3 + 1;
		if (b->count > 300) {
			b->count = 0;
			b->dir = -b->dir;
		}
	}
	if (b->frame == B_HIDE)
		b->alpha = fmaxf(b->alpha - 5, 30);
	else
		b->alpha = fminf(b->alpha + 5, 100);
	if (b->frame == B_DIE) {
		b->alpha -= 10;
		b->rot += rand() % 10 + 15;
		if (b->alpha <= 30) {
			b->alpha = fmaxf(b->alpha, 0);
			b->frame = B_IDLE;
		}
	}
	if (b->frame != B_DIE) {
		// _root.groundFriction(clip._rotation, 5, 1.2)
		b->rot = groundFrictionF(b->rot, 5, 1.2f);
		float rotspeed = fabsf(b->xspeed) + 1;
		b->rotmovement += rotspeed / 30;
		b->xspeed *= 0.7f;
		b->yspeed *= 0.7f;
		b->clipY = sinf(b->rotmovement) * 10;
	} else {
		b->xspeed *= 0.9f;
		b->yspeed *= 0.7f;
	}
	if (b->frame == B_CHASE || b->frame == B_IDLE)
		b->image = 0;
	else if (b->frame == B_HIDE)
		b->image = 1;
	b->x += b->xspeed;
	b->y += b->yspeed;
}

// ---------- Boo's keys ----------

typedef struct {
	float x, y;
	bool b;              // lvl4keyB, else lvl4keyA
	bool there;          // star 1: gotoAndStop(2), else 4 (empty)
	int count;
} Key;

static Key keys[MAX_KEYS];
static int keyCount;

static void keyUpdate(Key *k, Mario *m)
{
	if (!k->there)
		return;
	if (k->count <= 3 || m->air) {
		k->count++;
		return;
	}
	// box: a Blank Movieclip 0.283 x 1.904 at (0, 0); or the point 15 over Mario's feet
	float box[4] = {k->x - 26.5f * 0.283f, k->y - 8 * 1.904f, k->x + 26.5f * 0.283f, k->y + 8 * 1.904f}, mb[4];
	bool hit = marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(box, mb);
	if (!hit && !(m->x >= box[0] && m->x <= box[2] && m->y - 15 >= box[1] && m->y - 15 <= box[3]))
		return;
	bool *got = k->b ? &game.lvl4KeyB : &game.lvl4KeyA;
	if (!*got) {
		// attackFrame = "Item" with heldItemMessage (the port: the message, Mario still)
		castleDoorMessage(k->b ? "You got Boo's Key to the West Tower (a.k.a. The Cable Room)."
		                       : "You got Boo's Key to the Staircase", m->x, m);
	}
	*got = true;
	k->there = false;
}

// ---------- cap arrows ----------

// "Invis Cap Arrows" and "Metal Cap Arrows" (4-2, 2-5): a "YI Arrow Animation"
// that shows while the cap is on; _alpha eases to a, and a goes 100, 0, 100...
// every other frame while it is (as in the original)
#define MAX_ARROWS 24
typedef struct {
	float x, y, angle, sx, sy;
	bool metal;
	float alpha, a;
} Arrow;
static Arrow arrows[MAX_ARROWS];
static int arrowCount, arrowFrame;

static void addArrow(const RoomEntity *e, float x, float y)
{
	if (arrowCount >= MAX_ARROWS)
		return;
	Arrow *r = &arrows[arrowCount++];
	memset(r, 0, sizeof *r);
	r->x = x;
	r->y = y;
	r->metal = paramIs(e->text, "cap", "metal", false);
	// the instance's matrix times the arrow's in it (0, -1, 1, 0), as a turn and a scale
	float ia = 1, ib = 0, ic = 0, id = 1;
	if (e->m[0] || e->m[1] || e->m[2] || e->m[3]) {
		ia = e->m[0];
		ib = e->m[1];
		ic = e->m[2];
		id = e->m[3];
	}
	float a = ic, b = id, c = -ia, d = -ib;
	r->sx = sqrtf(a * a + b * b);
	r->angle = atan2f(b, a);
	r->sy = (a * d - b * c) / r->sx;
	if (r->sy < 0) {
		r->sx = -r->sx;
		r->sy = -r->sy;
		r->angle += (float)M_PI;
	}
}

static void arrowsUpdate(void)
{
	arrowFrame = (arrowFrame + 1) % 30;
	for (int i = 0; i < arrowCount; i++) {
		Arrow *r = &arrows[i];
		bool on = r->metal ? game.metal : game.invisible;
		if (on && r->a != 100)
			r->a = 100;
		else if (r->a != 0)
			r->a = 0;
		r->alpha += (r->a - r->alpha) / 5;
	}
}

// ---------- 4-10: King Boo, its windows ----------

// "4-Windows" w1 and w2 of 4-10's Back GFX: 20 frames, stop() on 1 and 11 (here
// 0 and 10), loaded on 11 (open); 2 to 10 open the shutter, 12 to 20 shut it
typedef struct {
	float x, y;
	int frame;
	bool playing;
} Window;
static Window windows[2];
static bool r410;
static float screenFilter; // _root.Stats.screenfilter._alpha (a black screen), 0 to 100

// gotoAndPlay(frame + 1): the stop() of frames 1 and 11 runs when it goes there
// from another frame; to the frame it is on, it only plays on
static void windowGotoPlay(Window *w, int frame)
{
	if (w->frame != frame) {
		w->frame = frame;
		w->playing = frame != 0 && frame != 10;
	} else {
		w->playing = true;
	}
}

static void windowUpdate(Window *w)
{
	if (!w->playing)
		return;
	w->frame = (w->frame + 1) % 20;
	if (w->frame == 0 || w->frame == 10)
		w->playing = false;
}

// _currentframe from 2 to 11
static bool windowOpen(const Window *w)
{
	return w->frame >= 1 && w->frame <= 10;
}

bool mansionWindowShut(int n)
{
	return windows[n - 1].frame == 0;
}

void mansionWindowSwitch(int n)
{
	// Switchfunction(): screenfilter._alpha -= 35 / 2, wN.gotoAndPlay(1)
	screenFilter -= 17.5f;
	windowGotoPlay(&windows[n - 1], 0);
}

// "King Boo Code" (FrontGFX of 4-10), its "King Boo Clip" at one of its labels
typedef enum { KF_SHINE, KF_HURT, KF_DEFEATED, KF_MOVE, KF_TURN, KF_NONE } KingFrame;
// movedir, and "King Boo Move"'s labels: "King Boo Move Up", "... Down", "Boo Move Straight"
enum { MOVE_UP, MOVE_DOWN, MOVE_NONE };

static struct {
	bool there;
	float x, y, xspeed, yspeed, rotmovement;
	int xscale;          // _xscale: 1 (100, as drawn, facing left) or -1
	float alpha;         // _alpha
	int hp;
	bool attack;
	KingFrame attackFrame, shown; // what the clip shows: attackFrame, else "move"
	int sub;             // the frame of the label's clip
	bool touched;        // the fake Shine has been touched ("King Boo Hidden Shine" from "play")
	bool arena;          // BackGFX.gotoAndStop(3): the Switches, platforms and hints of the fight
	int movedir, moveShown, moveFrame, eyes;
} kb;

static const char ramHint[] = "(Now <b>Ram</b> into King Boo using Turbo Fludd!)";
// 4-10 Back GFX frame 3: a Blank Movieclip by each switch (4.378 x 11.731 times
// 54 x 16), while King Boo's HP > 2; the messages aren't quite the same text
static const char switchHint1[] = "(Hint: Hit this switch to open the Windows)";
static const char switchHint2[] = "(Hint: Hit this switch to open the Windows) ";
static const float switchHintZones[2][2] = {{562.6f, 117.15f}, {-1868.0f, 148.4f}};

static void kingStart(float x, float y)
{
	memset(&kb, 0, sizeof kb);
	kb.there = true;
	kb.x = x;
	kb.y = y;
	kb.xscale = 1;
	kb.alpha = 100;
	kb.hp = 3;
	kb.attack = true;
	kb.attackFrame = kb.shown = KF_SHINE;
	kb.movedir = kb.moveShown = MOVE_UP;
	if (game.kingBooDefeated) {
		// stop(), onEnterFrame = null, clip.gotoAndStop("none")
		kb.attackFrame = kb.shown = KF_NONE;
	}
}

// FrontGFX.gotoAndStop(1, 2 or 3): Layer 4's three Boos from frame 2, Layer 5's
// five more on frame 3 (those already there stay); frame 1 has none
static void kingBoos(int frame)
{
	bool have[3] = {false, false, false};
	int n = 0;
	for (int i = 0; i < booCount; i++) {
		const Boo *b = &boos[i];
		if (!b->kb || (frame >= 2 && b->kb == 2) || (frame == 3 && b->kb == 1)) {
			have[b->kb] = true;
			boos[n++] = *b;
		}
	}
	booCount = n;
	const Room *room = worldRoom();
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		int k = e->kind == ENT_BOO ? (int)paramNum(e->text, "kb", 0) : 0;
		if ((k == 2 && frame >= 2 && !have[2]) || (k == 1 && frame == 3 && !have[1]))
			addBoo(e, e->x - originX, e->y - originY);
	}
}

// the "body" of "King Boo Move" and "Turn around": a Lineless Movieclip of
// 1.292 x 1.185 at (1, 32.15) in the clip, the clip at (-1, 9.75)
static bool kingBodyHit(const Mario *m)
{
	float box[4] = {kb.x - 36.5f, kb.y + 9.75f + 32.15f - 56.5f * 1.185f, kb.x + 36.5f, kb.y + 9.75f + 32.15f}, mb[4];
	return marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(box, mb);
}

static void kingArena(void)
{
	// _root.Course.BackGFX.gotoAndStop(3)
	kb.arena = true;
	const Room *room = worldRoom();
	platformsAddSwitched(room);
	trapAddSwitched(room);
}

// "King Boo Hidden Shine": the frame it goes to
static void shineFrame(int f, Mario *m)
{
	(void)m;
	if (f == 43) {
		musicStop();
		sfxPlay(SFX_BOO);
		kingArena();
	} else if (f == 69) {
		game.playpause = true;
	} else if (f == 95) {
		windows[1].playing = true; // w2.play()
	} else if (f == 100) {
		screenFilter = 24;
	} else if (f == 144) {
		windows[0].playing = true;
	} else if (f == 150) {
		screenFilter = 50;
	} else if (f == 199) {
		game.playpause = false;
		musicPlay(NULL, MUSIC_KING_BOO); // StartBossMusic()
	} else if (f == 209) {
		kb.alpha = 10;
		kb.attack = false;
	}
	// its onEnterFrame()s
	if (f >= 49 && f < 59)
		cameraSetZoom(cameraZoomTarget() - 10);
	if ((f >= 95 && f < 100) || (f >= 144 && f < 150))
		screenFilter += 4;
	if (f >= 189 && f < 209)
		kb.alpha -= 5;
}

static void hurtFrame(int f)
{
	if (f == 11) {
		kb.x = kb.x / 3 + frand() * 300 - frand() * 300;
	} else if (f == 20) {
		game.playpause = true;
	} else if (f == 37) {
		sfxPlay(SFX_BOO);
	} else if (f == 44) {
		windowGotoPlay(&windows[0], 11);
		windowGotoPlay(&windows[1], 11);
	} else if (f == 54) {
		screenFilter = 50;
	} else if (f == 59) {
		kingBoos(kb.hp == 2 ? 2 : kb.hp == 1 ? 3 : 1);
	} else if (f == 76) {
		game.playpause = false;
		kb.alpha = 10;
	} else if (f == 79) {
		kb.attack = false;
	}
	if (f >= 44 && f < 54)
		screenFilter += 5;
	if (f >= 59 && f < 76)
		kb.alpha -= 5;
}

static void defeatedFrame(int f, Mario *m)
{
	if (f == 10) {
		kingBoos(1);
		game.playpause = true;
		musicStop();
	} else if (f == 23 || f == 45 || f == 47 || f == 51) {
		sfxPlay(SFX_BOO);
	} else if (f == 76) {
		musicPlay(NULL, "romfs:/music/boos_mansion_repeat.ogg"); // PlayBGSong(_root["4-1Music"])
	} else if (f == 79) {
		game.kingBooDefeated = true;
		m->action = ACT_NONE; // Char.attack = false
	}
}

static void kingUpdate(Mario *m)
{
	if (!kb.there || kb.shown == KF_NONE)
		return;
	int open = windowOpen(&windows[0]) + windowOpen(&windows[1]);
	if (!kb.attack) {
		if (open == 2 && kb.hp > 2)
			hintsSet(ramHint);
		else if (hintsGet() == ramHint)
			hintsSet(NULL);
		kb.alpha = open * 45 + 10;
		if (kingBodyHit(m)) {
			float vx = m->x > kb.x ? 7 : -7;
			if (open >= 2 && fabsf(m->xspeed) > 7) {
				kb.hp--;
				kb.alpha = 100;
				kb.attack = true;
				kb.attackFrame = kb.hp <= 0 ? KF_DEFEATED : KF_HURT;
				marioHit(m, 0, 0, -5, vx, 15, HIT_QUIET, false);
			} else if (open < 2) {
				marioHit(m, 1, 90, -5, vx, 7, HIT_VOICE, false);
			}
		}
	}
	if (!kb.attack || kb.attackFrame == KF_TURN) {
		float xd = m->x - kb.x, yd = m->y - kb.y;
		float rotspeed = fabsf(kb.xspeed / 2) + 2;
		kb.rotmovement += rotspeed / 30;
		kb.yspeed += sinf(kb.rotmovement) * 0.2f;
		kb.yspeed += fminf(fmaxf(yd / 50, -0.3f), 0.3f);
		kb.xspeed += fminf(fmaxf(xd / 20, -1.5f), 1.5f);
		kb.movedir = kb.yspeed > 0.7f ? MOVE_DOWN : kb.yspeed < -0.7f ? MOVE_UP : MOVE_NONE;
	}
	if (!kb.attack && ((kb.xspeed > 1 && kb.xscale > 0) || (kb.xspeed < -1 && kb.xscale < 0))) {
		kb.attack = true;
		kb.attackFrame = KF_TURN;
	}
	// clip.gotoAndStop(frame or attackFrame): another label starts its clip over
	KingFrame want = kb.attack ? kb.attackFrame : KF_MOVE;
	if (want != kb.shown) {
		kb.shown = want;
		kb.sub = 0;
		if (want == KF_MOVE) {
			// "King Boo Move": gotoAndStop(movedir)
			kb.moveShown = kb.movedir;
			kb.moveFrame = kb.eyes = 0;
		}
	}
	kb.xspeed *= 0.8f;
	kb.yspeed *= 0.8f;
	kb.x += kb.xspeed;
	kb.y += kb.yspeed;
}

// the label's clip plays on
static void kingClip(Mario *m)
{
	if (!kb.there)
		return;
	switch (kb.shown) {
	case KF_SHINE:
		if (!kb.touched) {
			// its box: a Blank Movieclip of 0.509 x 2 at (-1.55, 0.45), at (1.1, 0.15) from King Boo
			float box[4] = {kb.x + 1.1f - 13.75f, kb.y + 0.15f - 16, kb.x + 1.1f + 13.75f, kb.y + 0.15f + 16}, mb[4];
			if (marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(box, mb)) {
				// attackFrame = "Dive", xspeed = -15, yspeed = -7; StopBGsong(); gotoAndPlay("play")
				m->action = ACT_DIVE;
				m->xspeed = -15;
				m->yspeed = -7;
				m->air = true;
				musicStop();
				kb.touched = true;
				kb.sub = 29;
			} else {
				kb.sub = (kb.sub + 1) % 28; // frame 29: gotoAndPlay(1)
			}
		} else if (kb.sub < 209) {
			shineFrame(++kb.sub, m);
		}
		break;
	case KF_HURT:
		if (kb.sub < 79)
			hurtFrame(++kb.sub);
		break;
	case KF_DEFEATED:
		if (kb.sub < 79)
			defeatedFrame(++kb.sub, m);
		break;
	case KF_TURN:
		if (kb.sub < 14 && ++kb.sub == 14) {
			kb.attack = false;
			kb.x += kb.xscale;
			kb.xscale = -kb.xscale;
		}
		break;
	case KF_MOVE:
		kb.eyes = (kb.eyes + 1) % 104;
		if (kb.moveFrame > 0) {
			// "King Boo Move Up" and "Down": frame 5 (4 for "Boo Move Straight"):
			// _parent.gotoAndStop(movedir)
			if (++kb.moveFrame >= (kb.moveShown == MOVE_NONE ? 2 : 4)) {
				kb.moveShown = kb.movedir;
				kb.moveFrame = kb.eyes = 0;
			}
		} else if (kb.movedir != kb.moveShown) {
			kb.moveFrame = 1; // its onEnterFrame: play()
		}
		break;
	default:
		break;
	}
}

static void kingHints(const Mario *m)
{
	if (!kb.arena)
		return;
	float mb[4];
	bool body = marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]);
	for (int i = 0; i < 2; i++) {
		const char *mess = i ? switchHint2 : switchHint1;
		float x = switchHintZones[i][0], y = switchHintZones[i][1];
		float box[4] = {x - 27 * 4.378f, y - 8 * 11.731f, x + 27 * 4.378f, y + 8 * 11.731f};
		if (body && boxes(box, mb) && kb.hp > 2) {
			if (!game.playpause)
				hintsSet(mess);
		} else if (hintsGet() == mess) {
			hintsSet(NULL);
		}
	}
}

bool mansionCamera(float *x, float *y)
{
	if (!r410 || !kb.there)
		return false;
	int s = kb.sub;
	const Window *w = NULL;
	bool on = false;
	if (kb.shown == KF_SHINE && kb.touched) {
		if (s >= 69 && s < 115)
			w = &windows[1];
		else if (s >= 115 && s < 164)
			w = &windows[0];
		else
			on = s < 199;
	} else if (kb.shown == KF_HURT) {
		on = s >= 20 && s < 76;
	} else if (kb.shown == KF_DEFEATED) {
		on = s >= 10 && s < 79;
	}
	if (w) {
		*x = w->x;
		*y = w->y;
		return true;
	}
	if (on) {
		*x = kb.x;
		*y = kb.y;
	}
	return on;
}

float mansionScreenFilter(void)
{
	return fminf(fmaxf(screenFilter, 0), 100) / 100;
}

// ---------- rooms ----------

// 4-2 Back GFX, frame 1: Big Boo at stars 1 and 3, once a course
static int booMessage = -1, booCount5;
static const char *const booMessages[] = {
	"Big Boo: Mwahaha! Welcome to my Mansion, Mario.  Come on up to my Balcony, IF YOU CAN GET THERE!!  I've locked all "
	"the doors that you 'humans' need to get up to my balcony. MWAHHAAHA!",
	"The Mansion is empty...\n The Shine Sprite you are looking for must be in the Basement!  You can get there from the "
	"Shack outside",
};

// ---------- 4-11's Snapping Books ----------
// "Snapping Book": stopped on frame 1; it attaches a "BookGround" to Course.Platforms
// (its _xscale = Xscale, the instance's when not set), whose frame follows the
// book's, plus 160 (the frames with the bar against its back) while Mario was in
// "box" less than 10 frames ago. The book plays once Mario is in "box" or in the
// ground (hitTest of his point): it snaps shut and opens again, then (frame 167)
// varplay = false; gotoAndStop(2). Mario on the ground in "box2", above it, is
// pushed away while it shuts (frames 2-70: xspeed *= 0.7; xspeed -= Xscale/30)
// and back while it opens (from frame 123: xspeed *= 0.7; xspeed += Xscale/50).
#define MAX_BOOKS 4
typedef struct {
	float x, y;
	float dir;     // Xscale / 100
	int frame;     // _currentframe, from 1
	bool varplay;
	int offset, count;
	int shape;     // the BookGround
} Book;
static Book books[MAX_BOOKS];
static int bookCount;
static C2D_SpriteSheet snapSheet;
static u8 *snapData;
static ShapeMask snapMasks[SNAPBOOK_MASKS];

// romfs:/col/snapbook.bin (tools/export_books.py)
static bool snapLoad(void)
{
	if (snapData)
		return true;
	FILE *f = fopen("romfs:/col/snapbook.bin", "rb");
	if (!f)
		return false;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	snapData = malloc(n);
	bool ok = snapData && fread(snapData, 1, n, f) == (size_t)n && n >= 2 && (snapData[0] | snapData[1] << 8) == SNAPBOOK_MASKS;
	fclose(f);
	for (int i = 0; ok && i < SNAPBOOK_MASKS; i++) {
		const u8 *e = snapData + 2 + 12 * i;
		u32 off = e[8] | e[9] << 8 | e[10] << 16 | (u32)e[11] << 24;
		snapMasks[i] = (ShapeMask){ (s16)(e[0] | e[1] << 8), (s16)(e[2] | e[3] << 8), (u16)(e[4] | e[5] << 8),
		                            (u16)(e[6] | e[7] << 8), snapData + off };
		ok = off <= (u32)n;
	}
	if (!ok) {
		free(snapData);
		snapData = NULL;
	}
	return ok;
}

static void snapFree(void)
{
	if (snapSheet)
		C2D_SpriteSheetFree(snapSheet);
	snapSheet = NULL;
	free(snapData);
	snapData = NULL;
}

static void addBook(const RoomEntity *e, float x, float y)
{
	if (bookCount >= MAX_BOOKS || !snapLoad())
		return;
	Book *b = &books[bookCount++];
	b->x = x;
	b->y = y;
	b->dir = paramNum(e->text, "Xscale", e->m[0] < 0 ? -100 : 100) / 100;
	b->frame = 1;
	b->varplay = false;
	b->offset = b->count = 0;
	b->shape = colAddShape(&snapMasks[snapbook_ground[0]], false);
	colPlaceShape(b->shape, x, y, 0, b->dir, 1);
}

// a Blank Movieclip (53 x 16) of the book, placed at (tx, ty) scaled (a, d)
static bool inBookBox(const Book *b, float px, float py, float a, float d, float tx, float ty)
{
	float lx = (px - b->x) / b->dir, ly = py - b->y;
	return fabsf(lx - tx) <= 26.5f * a && fabsf(ly - ty) <= 8 * d;
}

static void bookSnapUpdate(Book *b, Mario *m)
{
	// play(): the next frame; on frame 167, varplay = false; gotoAndStop(2)
	if (b->varplay && ++b->frame >= 167) {
		b->varplay = false;
		b->frame = 2;
	}
	bool box2 = !m->air && inBookBox(b, m->x, m->y, 3.944f, 11.438f, 10.35f, -117.85f);
	if (b->frame >= 123 && box2)
		m->xspeed = m->xspeed * 0.7f + b->dir * 2;
	if (b->frame >= 2 && b->frame <= 70 && box2)
		m->xspeed = m->xspeed * 0.7f - b->dir * 100 / 30;
	if (inBookBox(b, m->x, m->y, 3.491f, 1.201f, -9.65f, 2.15f)) {
		b->offset = 160;
		b->count = 0;
		b->varplay = true;
	} else if (++b->count > 10) {
		b->count = 0;
		b->offset = 0;
	}
	if (colShapeHit(b->shape, m->x, m->y))
		b->varplay = true;
	// gotoAndStop(_currentframe + offset): past its last frame, the last one
	int g = b->frame + b->offset;
	g = g > 326 ? 326 : g;
	colSetShapeMask(b->shape, &snapMasks[snapbook_ground[g - 1]]);
	colPlaceShape(b->shape, b->x, b->y, 0, b->dir, 1);
}

// a switch's message, once Mario stands
static const char *switchText;
static int switchCount;

// 4-9: its "Transition Book" (FrontGFX) at (4, -144); warp1 at (-17.7, -156.9) to (28.3, -146.9)
#define BOOK_X 4.0f
#define BOOK_Y (-144.0f)
static bool r49, r44;
static int bookFrame;   // 0: waiting (stop()), then 1 to 46

static bool crank;
static bool zoom48; // 4-8 Back GFX, frame 2: _root.CameraZoom = 80

bool mansionInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	booCount = keyCount = arrowCount = bookCount = 0;
	r49 = !strcmp(room->id, "4-9");
	r44 = !strcmp(room->id, "4-4");
	r410 = !strcmp(room->id, "4-10");
	zoom48 = !strcmp(room->id, "4-8");
	bookFrame = r49 ? 0 : -1;
	switchText = NULL;
	kb.there = false;
	// w1, w2: onClipEvent(load) { gotoAndStop(11); }
	windows[0] = (Window){ -1538.4f, -308.05f, 10, false };
	windows[1] = (Window){ 461.6f, -308.95f, 10, false };
	// the screen filter is the HUD's: it stays dark after the fight, until the castle
	if (strncmp(room->id, "4-", 2))
		screenFilter = 0;
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		const char *p = e->text ? e->text : "";
		float x = e->x - originX, y = e->y - originY;
		if (e->kind == ENT_BOO && !paramFind(p, "kb")) {
			addBoo(e, x, y);
		} else if (e->kind == ENT_KING_BOO) {
			kingStart(x, y);
		} else if (e->kind == ENT_CAP_ARROW) {
			addArrow(e, x, y);
		} else if (e->kind == ENT_SNAP_BOOK) {
			addBook(e, x, y);
		} else if (e->kind == ENT_BOO_KEY && keyCount < MAX_KEYS) {
			Key *k = &keys[keyCount++];
			k->x = x;
			k->y = y;
			k->b = paramIs(p, "key", "lvl4keyB", false);
			k->there = game.starnum == 1;
			k->count = 0;
		}
	}
	booMessage = -1;
	if (!strcmp(room->id, "4-2")) {
		// every time: the "Boo" sound
		sfxPlay(SFX_BOO);
		if ((game.starnum == 1 || game.starnum == 3) && !game.lvl4BooMessage) {
			game.lvl4BooMessage = true;
			booMessage = game.starnum == 1 ? 0 : 1;
			booCount5 = 0;
		}
	}
	if (!r44 && crank) {
		sfxLoop(SFX_CRANK, false);
		crank = false;
	}
	bool need = booCount || keyCount || kb.there || arrowCount;
	if (need && !sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/mansion.t3x");
	if (r410 && !kingSheet)
		kingSheet = C2D_SpriteSheetLoad("romfs:/gfx/kingboo.t3x");
	if (r410 && !kingSheet2 && kb.there && kb.shown != KF_NONE)
		kingSheet2 = C2D_SpriteSheetLoad("romfs:/gfx/kingboo2.t3x");
	if (!r410 && kingSheet) {
		C2D_SpriteSheetFree(kingSheet);
		kingSheet = NULL;
	}
	if ((!r410 || !kb.there || kb.shown == KF_NONE) && kingSheet2) {
		C2D_SpriteSheetFree(kingSheet2);
		kingSheet2 = NULL;
	}
	if (bookCount && !snapSheet)
		snapSheet = C2D_SpriteSheetLoad("romfs:/gfx/snapbook.t3x");
	if (!bookCount)
		snapFree();
	if (r49 && !bookSheet)
		bookSheet = C2D_SpriteSheetLoad("romfs:/gfx/mansionbook.t3x");
	if (!r49 && bookSheet) {
		C2D_SpriteSheetFree(bookSheet);
		bookSheet = NULL;
	}
	if (!need && sheet) {
		C2D_SpriteSheetFree(sheet);
		sheet = NULL;
	}
	return (!need || sheet) && (!bookCount || snapSheet) && (!r49 || bookSheet) && (!r410 || kingSheet) && (!r410 || !kb.there || kb.shown == KF_NONE || kingSheet2);
}

void mansionExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	if (bookSheet)
		C2D_SpriteSheetFree(bookSheet);
	if (kingSheet)
		C2D_SpriteSheetFree(kingSheet);
	if (kingSheet2)
		C2D_SpriteSheetFree(kingSheet2);
	sheet = bookSheet = kingSheet = kingSheet2 = NULL;
	snapFree();
	booCount = keyCount = arrowCount = bookCount = 0;
	kb.there = r410 = false;
	bookFrame = -1;
	if (crank)
		sfxLoop(SFX_CRANK, false);
	crank = false;
}

void mansionSwitch(bool green)
{
	if (green) {
		game.lvl4GreenSwitch = true;
		sfxPlay(SFX_BOO);
		switchText = "Ghost: GAAHH! You've activated 1 of the 2 Ghostly Switches!  Now you might be able to steal our "
		             "locked up Star!";
	} else {
		game.lvl4YellowSwitch = true;
		switchText = "Ghost: NOO!!  The Second Ghost Switch has been activated!  Quick! Ghost Squad assemble at the East "
		             "Tower Chamber!";
	}
	switchCount = 0;
	// 4-7 Front GFX: gotoAndStop(2) as soon as both are pressed
	worldSwapVariant();
}

static void bookUpdate(Mario *m)
{
	if (bookFrame == 0) {
		float f[4];
		float zone[4] = {-17.7f, -156.9f, 28.3f, -146.9f};
		if (!marioFeetBox(m, &f[0], &f[1], &f[2], &f[3]) || !boxes(zone, f))
			return;
		// warp1: Mario stopped, FrontGFX.book.play()
		m->xspeed = m->yspeed = 0;
		bookFrame = 1;
	}
	if (bookFrame >= 1 && bookFrame < 46)
		marioWantNozzle(FLUDD_ROCKET); // put on at frame 46, as 4-11 starts
	if (bookFrame < 0 || bookFrame >= 47)
		return;
	if (bookFrame >= 1 && bookFrame < 8) {
		game.playpause = true;
		m->x += (BOOK_X - m->x) / 5;
	}
	if (bookFrame == 20) {
		// attack = true, attackFrame = "none": Mario is in the book
		game.playpause = false;
		marioStartWarp(m);
	}
	if (bookFrame == 21)
		sfxPlay(SFX_BOWSER_STEP);
	if (bookFrame == 46) {
		// Fluddpow = "R", StopBGsong(), changecourse("StarIn", "4-11", 0, 0, 0, 0, true)
		m->hasRocket = true;
		m->fludd = FLUDD_ROCKET;
		worldWarpTo("4-11", 0, 0, "StarIn", true);
	}
	bookFrame++;
}

void mansionUpdate(Mario *m, const MarioInput *in)
{
	(void)in;
	if (game.paused)
		return;
	for (int i = 0; i < booCount; i++)
		booUpdate(&boos[i], m);
	for (int i = 0; i < keyCount; i++)
		keyUpdate(&keys[i], m);
	arrowsUpdate();
	if (zoom48) {
		cameraSetZoom(80);
		zoom48 = false;
	}
	if (booMessage >= 0 && ++booCount5 > 5 && !m->air && m->action == ACT_NONE) {
		castleDoorMessage(booMessages[booMessage], m->x, m);
		booMessage = -1;
	}
	if (switchText && ++switchCount > 5 && !m->air && m->action == ACT_NONE) {
		castleDoorMessage(switchText, m->x, m);
		switchText = NULL;
	}
	if (r49)
		bookUpdate(m);
	if (!game.playpause)
		for (int i = 0; i < bookCount; i++)
			bookSnapUpdate(&books[i], m);
	if (r410) {
		kingUpdate(m);
		kingClip(m);
		windowUpdate(&windows[0]);
		windowUpdate(&windows[1]);
		kingHints(m);
	}
	// 4-4 Back GFX: "crank" over and over while Char._y - _y < -500, at 30% of BgVolume
	if (r44 && (m->y < -500) != crank) {
		crank = m->y < -500;
		sfxLoop(SFX_CRANK, crank);
		if (crank)
			sfxLoopVolume(0.3f);
	}
}

static void drawSprite(C2D_SpriteSheet s, const SpriteFrame *frames, int idx, float x, float y, float sx, float sy,
                       float angle, u32 tint, float amount, float alpha)
{
	const SpriteFrame *f = &frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(s, f->image);
	float w = img.subtex->width * fabsf(sx), h = img.subtex->height * sy;
	// a negative width only flips the texture in its box: for a mirror around
	// (x, y), the center is measured from the other side
	C2D_DrawParams p = {{x, y, sx < 0 ? -w : w, h}, {sx < 0 ? (img.subtex->width + f->x) * -sx : -f->x * sx, -f->y * sy},
	                    0.5f, angle};
	C2D_ImageTint t;
	C2D_PlainImageTint(&t, (tint ? tint & 0x00FFFFFF : 0xFFFFFF) | (u32)(fmaxf(fminf(alpha, 1), 0) * 255) << 24,
	                   tint ? amount : 0);
	C2D_DrawImage(img, &p, &t);
}

void mansionDraw(float camX, float camY)
{
	for (int i = 0; snapSheet && i < bookCount; i++) {
		const Book *b = &books[i];
		float x = floorf(b->x + originX - camX), y = floorf(b->y + originY - camY);
		if (viewOutside(x, y, 120, 40, 120, 230))
			continue;
		int parts[2] = { SNAPBOOK_BOTTOM, snapbook_top[b->frame - 1] };
		for (int k = 0; k < 2; k++) {
			float s = snapbook_scale[parts[k]];
			drawSprite(snapSheet, snapbook_frames, parts[k], x, y, b->dir * s, s, 0, 0, 0, 1);
		}
	}
	if (bookSheet && bookFrame >= 0) {
		float x = floorf(BOOK_X + originX - camX), y = floorf(BOOK_Y + originY - camY);
		int f = bookFrame >= 47 ? 46 : bookFrame;
		drawSprite(bookSheet, mansionbook_frames, mansionbook_anim_book[f], x, y, 1, 1, 0, 0, 0, 1);
	}
	if (!sheet)
		return;
	for (int i = 0; i < keyCount; i++) {
		const Key *k = &keys[i];
		float x = floorf(k->x + originX - camX), y = floorf(k->y + originY - camY);
		if (k->there && !viewOutside(x, y, 100, 100, 100, 100))
			drawSprite(sheet, mansion_frames, mansion_anim_key[0], x, y, 1, 1, 0, 0, 0, 1);
	}
	for (int i = 0; i < arrowCount; i++) {
		const Arrow *r = &arrows[i];
		float x = floorf(r->x + originX - camX), y = floorf(r->y + originY - camY);
		if (r->alpha > 0.5f && !viewOutside(x, y, 40, 40, 40, 40))
			drawSprite(sheet, mansion_frames, mansion_anim_arrow[arrowFrame], x, y, r->sx, r->sy, r->angle, 0, 0, r->alpha / 100);
	}
	for (int i = 0; i < booCount; i++) {
		const Boo *b = &boos[i];
		float x = floorf(b->x + originX - camX), y = floorf(b->y + originY - camY);
		if (viewOutside(x, y, 40, 40, 40, 40) || b->alpha <= 0)
			continue;
		// "clip" at (0, clip._y), turned by clip._rotation, scaled with the Boo
		float s = b->scale, a = b->rot * (float)M_PI / 180;
		drawSprite(sheet, mansion_frames, mansion_anim_boo[b->image], x, y + b->clipY * s, b->dir * s, s,
		           b->dir > 0 ? a : -a, b->tint, b->tintAmount, b->alpha / 100);
	}
}

static void kingSprite(int idx, float x, float y, int xscale, float alpha)
{
	drawSprite(kingSheet, kingboo_frames, idx, x, y, xscale, 1, 0, 0, 0, alpha);
}

// "Boo Defeated": its big frames are kept at half size
static void kingSprite2(int idx, float x, float y, int xscale, float alpha)
{
	if (!kingSheet2)
		return;
	float s = kingboo2_scale[idx];
	drawSprite(kingSheet2, kingboo2_frames, idx, x, y, xscale * s, s, 0, 0, 0, alpha);
}

void mansionDrawBack(float camX, float camY)
{
	if (!kingSheet)
		return;
	for (int i = 0; i < 2; i++) {
		const Window *w = &windows[i];
		float x = floorf(w->x + originX - camX), y = floorf(w->y + originY - camY);
		// the beam goes 690 pixels below the window, the window 146 above its
		// origin (the margins were the other way round: the beam went away as
		// soon as the window was 150 pixels above the screen)
		if (viewOutside(x, y, 510, 700, 510, 150))
			continue;
		// the shutter's bottom edge, from the top of the window (146 over its origin):
		// it goes up in 9 frames, down in 8
		float cover = w->frame == 0 ? 292 : w->frame < 10 ? 292 - 32.44f * w->frame : w->frame > 10 ? 36.5f * (w->frame - 11) : 0;
		if (w->frame != 0)
			drawSprite(kingSheet, kingboo_frames, kingboo_anim_window[1], x, y, 1, 1, 0, 0, 0, 1);
		if (cover > 0) {
			const SpriteFrame *f = &kingboo_frames[kingboo_anim_window[0]];
			C2D_Image img = C2D_SpriteSheetGetImage(kingSheet, f->image);
			float t = fminf(cover / img.subtex->height, 1);
			Tex3DS_SubTexture sub = *img.subtex;
			sub.bottom = img.subtex->top + (img.subtex->bottom - img.subtex->top) * t;
			sub.height = (u16)(img.subtex->height * t + 0.5f);
			img.subtex = &sub;
			C2D_DrawParams p = {{x + f->x, y + f->y, img.subtex->width, cover}, {0, 0}, 0.5f, 0};
			C2D_DrawImage(img, &p, NULL);
		}
		// its beam (Layer 4): #FFFF66, alpha 0 on frames 2 and 20, 30% on 11
		float a = w->frame == 0 ? 0 : w->frame <= 10 ? 0.302f * (w->frame - 1) / 9 : 0.302f * (19 - w->frame) / 9;
		if (a > 0) {
			u32 c = C2D_Color32(255, 255, 102, (u8)(a * 255));
			C2D_DrawTriangle(x - 93.75f, y - 88.45f, c, x + 92.05f, y - 88.45f, c, x + 501.85f, y + 690.2f, c, 0.5f);
			C2D_DrawTriangle(x - 93.75f, y - 88.45f, c, x + 501.85f, y + 690.2f, c, x - 499.8f, y + 690.2f, c, 0.5f);
			C2D_DrawTriangle(x - 93.75f, y - 88.45f, c, x - 2.4f, y - 144.5f, c, x + 92.05f, y - 88.45f, c, 0.5f);
		}
	}
}

void mansionDrawFront(float camX, float camY)
{
	if (!kingSheet || !kb.there || kb.shown == KF_NONE)
		return;
	float x = floorf(kb.x + originX - camX), y = floorf(kb.y + originY - camY);
	float a = fminf(fmaxf(kb.alpha, 0), 100) / 100;
	if (viewOutside(x, y, 250, 250, 250, 250) || a <= 0)
		return;
	int s = kb.sub;
	switch (kb.shown) {
	case KF_SHINE:    kingSprite(kingboo_anim_kb_shine[s], x, y, kb.xscale, a); break;
	case KF_HURT:     kingSprite(kingboo_anim_kb_hurt[s], x, y, kb.xscale, a); break;
	case KF_DEFEATED: kingSprite2(kingboo2_anim_kb_defeated[s], x, y, kb.xscale, a); break;
	case KF_TURN:     kingSprite(kingboo_anim_kb_turn[s], x, y, kb.xscale, a); break;
	case KF_MOVE: {
		const u16 *anim = kb.moveShown == MOVE_UP ? kingboo_anim_kb_up : kb.moveShown == MOVE_DOWN ? kingboo_anim_kb_down : kingboo_anim_kb_none;
		kingSprite(anim[kb.moveFrame], x, y, kb.xscale, a);
		kingSprite(kingboo_anim_kb_eyes[kb.eyes], x, y, kb.xscale, a);
		break;
	}
	default:
		break;
	}
}

bool mansionDrawSwitch(int look, int frame, float x, float y)
{
	if (!sheet || look < 1 || look > 3 || frame < 0 || frame > 21)
		return false;
	const u16 *anim = look == 1 ? mansion_anim_switch_green : look == 2 ? mansion_anim_switch_gold : mansion_anim_switch_kb;
	drawSprite(sheet, mansion_frames, anim[frame], floorf(x), floorf(y), 1, 1, 0, 0, 0, 1);
	return true;
}
