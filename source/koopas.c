// Koopas, Shy Guys and butterflies, translated from "Koopa Code",
// "Shy Guy Code" and "Butterfly Code".
//
// A Koopa hit by Mario turns into a shell for good, which he can kick around
// and which knocks other enemies over. A flying Shy Guy stomped on makes
// Mario spin and starts walking; a walking one stomped on is squished.

#include <math.h>
#include <stdlib.h>
#include "sfx.h"
#include "koopas.h"
#include "camera.h"
#include "collision.h"
#include "coins.h"
#include "enemies.h"
#include "game.h"
#include "objects.h"
#include "object_sprites.h"
#include "params.h"
#include "water.h"

#define MAX_KOOPAS 24
#define DEG (180 / (float)M_PI)

typedef enum { S_WALK, S_FLYING, S_SHELL, S_TUMBLE, S_SQUISH } State;
typedef enum { F_WALK, F_TURN, F_FLYING, F_SHELL, F_IDLE, F_JUMP, F_TUMBLE, F_SQUISH } Frame;

typedef struct {
	EntityKind kind;
	int tint;          // port: its instance's filter (objectsSetTint)
	float saveX, saveY;
	State state, saveState;
	float x, y, xspeed, yspeed;
	float scale, walkspeed, walkDistance, airspeed, idleTime;
	bool right;              // movedirection
	bool underwater;         // a Koopa's: it walks in the water (slower) instead of hiding
	bool air, idle, bounce, powerhit, coinDropped, active;
	Frame frame, shown;
	int animFrame;
	float shellFrame;
	float randomnum;
	int deadcount;
	float rot, rotspeed;
	// butterflies
	int color, diff, count, waittime;
	float maxxspeed, wave, bscale;
} Koopa;

static Koopa koopas[MAX_KOOPAS];
static int count;
static int originX, originY;
static bool paused;

static float frand(void)
{
	return rand() / (RAND_MAX + 1.0f);
}

static bool anyAt(float x, float y)
{
	return colSolid(x, y) || colSemi(x, y);
}

static bool boxes(const float a[4], const float b[4])
{
	return a[0] <= b[2] && a[2] >= b[0] && a[1] <= b[3] && a[3] >= b[1];
}

// a Lineless Movieclip in the enemy (a, d, tx, ty), as a box in the room
static void partBox(const Koopa *k, float a, float d, float tx, float ty, bool mirror, float box[4])
{
	float x0 = tx - 28.25f * a, x1 = tx + 28.25f * a;
	float y0 = ty - 56.5f * d, y1 = ty;
	if (mirror) {
		float t = x0;
		x0 = -x1;
		x1 = -t;
	}
	box[0] = k->x + x0 * k->scale;
	box[2] = k->x + x1 * k->scale;
	box[1] = k->y + y0 * k->scale;
	box[3] = k->y + y1 * k->scale;
}

static void restart(Koopa *k)
{
	k->state = k->saveState;
	k->frame = F_IDLE;
	k->xspeed = k->yspeed = 0;
	k->air = false;
	k->x = k->saveX;
	k->y = k->saveY;
	k->deadcount = 0;
	k->bounce = false;
	k->idle = true;
	k->rot = k->rotspeed = 0;
	k->powerhit = false;
}

static void addKoopas(const Room *room, bool switched);

bool koopasInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	count = 0;
	paused = false;
	addKoopas(room, false);
	return true;
}

// the ones that come with a Switch
void koopasAddSwitched(const Room *room)
{
	addKoopas(room, true);
}

static void addKoopas(const Room *room, bool switched)
{
	for (int i = 0; i < room->entity_count && count < MAX_KOOPAS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_KOOPA && e->kind != ENT_SHYGUY && e->kind != ENT_BUTTERFLY)
			continue;
		if (!ENTITY_SWITCHED(e) != !switched)
			continue;
		Koopa *k = &koopas[count++];
		*k = (Koopa){ 0 };
		k->kind = e->kind;
		k->tint = objectsTintOf(e->text);
		k->saveX = e->x - originX;
		k->saveY = e->y - originY;
		const char *p = e->text;
		k->scale = paramNum(p, "scale", 1);
		bool shy = e->kind == ENT_SHYGUY;
		k->saveState = paramIs(p, "State", "Flying", false) ? S_FLYING :
		               paramIs(p, "State", "Shell", false) && !shy ? S_SHELL : S_WALK;
		k->walkspeed = paramNum(p, "walkspeed", shy ? 2 : 3);
		k->airspeed = paramNum(p, "airspeed", 1);
		k->walkDistance = paramNum(p, "WalkDistance", shy ? 75 : 100);
		k->idleTime = paramNum(p, "IdleTime", 50);
		k->underwater = paramIs(p, "underwater", "true", false);
		k->right = rand() % 2 == 0;
		k->randomnum = k->right ? 0 : 1;
		restart(k);
		if (e->kind == ENT_BUTTERFLY) {
			k->color = rand() % 6;
			k->diff = rand() % 5;
			k->bscale = (rand() % 40 + 80) / 100.0f * (e->m[0] ? e->m[0] : 1);
			k->maxxspeed = k->diff / 5.0f + 0.4f;
			k->xspeed = k->maxxspeed;
			k->waittime = rand() % 25 + 50;
			k->right = rand() % 2 == 0;
		}
		k->shown = k->frame;
	}
}

void koopasPause(bool on)
{
	paused = on;
}

// Moveright / Moveleft: only walk where there's ground ahead
static void walk(Koopa *k, int dir)
{
	bool offground = true, shy = k->kind != ENT_KOOPA;
	for (int x2 = 15; x2 < 40; x2 += 10) {
		float xs = dir * x2 + k->xspeed * 7;
		float adding = 3;
		for (float ys = -5; ys < 30; ys += (adding += 0.5f)) {
			adding = fminf(adding, 5);
			float px = k->x + xs, py = k->y + ys;
			if (!shy && colLava(px, py)) // lava isn't ground (the Shy Guy doesn't look)
				continue;
			if (anyAt(px, py)) {
				offground = false;
				break;
			}
			// water ahead: no ground, whatever an earlier column found
			if ((shy || !k->underwater) && waterHit(px, py)) {
				offground = true;
				break;
			}
		}
	}
	if (!offground) {
		if (k->frame != F_TURN)
			k->xspeed += (dir * k->walkspeed - k->xspeed) / 5;
	} else {
		k->randomnum = 0;
		// the Shy Guy's "!frame == "Shell"" is never true
		if (k->kind == ENT_KOOPA && !k->air && k->frame != F_SHELL)
			k->frame = F_TURN;
	}
}

// charClip.water and charClip.frame.water: FLUDD's jets and the spin push them
static bool spinHits(const Mario *m, const float body[4], const float head[4])
{
	return marioWaterHits(m, body) || marioWaterHits(m, head);
}

static bool invincible(const Mario *m)
{
	// or charging with the Turbo nozzle (marioinvincible in Koopa Code)
	return (m->action == ACT_DIVE && fabsf(m->xspeed) > 0.3f) || marioTurboDash(m, 7.01f);
}

// thrown by the spin, pushed by the jets
static void spun(Koopa *k, const Mario *m)
{
	k->yspeed -= 1.5f / k->scale;
	marioWaterPush(m, k->x, k->scale, &k->xspeed);
}

// explosions and shells nearby
static void hurtSides(Koopa *k, float push, bool shy)
{
	float wide = 7 * k->scale, tall = 25 * k->scale;
	bool left = enemiesHurtAt(k->x - wide, k->y - tall / 2), right = enemiesHurtAt(k->x + wide, k->y - tall / 2);
	if (!left && !right)
		return;
	k->yspeed -= 7 / 5.0f / k->scale;
	if (left && right)
		k->xspeed += (frand() * 4 - 2 - k->xspeed / 1.5f) / k->scale;
	else if (left)
		k->xspeed += fmaxf((push - k->xspeed / 1.5f) / k->scale, 0);
	else
		k->xspeed += fminf((-push - k->xspeed / 1.5f) / k->scale, 0);
	k->y -= 3;
	if (shy) {
		k->rotspeed = k->xspeed * 2;
		k->state = S_TUMBLE;
		k->powerhit = true;
	} else {
		k->state = S_SHELL;
	}
}

static void hitMario(Koopa *k, Mario *m)
{
	marioHit(m, 1, 90, -5, m->x > k->x ? 7 : -7, 7, HIT_VOICE, false);
}

static void updateKoopa(Koopa *k, Mario *m)
{
	float sc = k->scale, wide = 7 * sc, tall = 25 * sc;
	bool mirror = k->right; // _xscale is negative going right
	if (k->state == S_WALK && anyAt(k->x, k->y + 3)) {
		walk(k, k->right ? 1 : -1);
		if (k->frame == F_TURN)
			k->xspeed = k->right ? -12 / 14.0f : 12 / 14.0f;
		else
			k->randomnum++;
		if (k->randomnum > k->walkDistance) {
			k->frame = F_TURN;
			k->randomnum = 0;
		}
		k->xspeed *= 0.95f;
	}
	if (k->state == S_SHELL)
		k->xspeed *= 0.99f;

	float body[4], head[4], mbody[4], mfeet[4], mhead[4];
	partBox(k, 0.2654f, 0.2651f, 1, 6.4f, mirror, body);
	partBox(k, 0.2654f, 0.1416f, -1, -17, mirror, head);
	bool hasBody = marioBodyBox(m, &mbody[0], &mbody[1], &mbody[2], &mbody[3]);
	bool hasFeet = marioFeetBox(m, &mfeet[0], &mfeet[1], &mfeet[2], &mfeet[3]);
	bool hasHead = marioHeadBox(m, &mhead[0], &mhead[1], &mhead[2], &mhead[3]);
	bool water = spinHits(m, body, head);
	bool inv = invincible(m);
	bool touch = hasBody && boxes(body, mbody);

	if (k->state == S_FLYING && touch && inv) {
		k->xspeed += m->xspeed / 1.5f;
		k->yspeed += m->yspeed / 1.5f;
		k->state = S_SHELL;
	}
	if (k->state == S_WALK && touch && inv) {
		k->xspeed += m->xspeed / 1.5f;
		k->yspeed -= 5;
		k->y -= 5;
		k->state = S_SHELL;
	}
	if (k->state == S_SHELL && touch && inv) {
		k->xspeed += m->x > k->x ? m->yspeed / 2 : -m->yspeed / 2;
		k->xspeed += m->xspeed / 1.5f;
	}
	if (water) {
		k->state = S_SHELL;
		spun(k, m);
	}
	if (k->state == S_FLYING && hasFeet && boxes(head, mfeet) && m->air && m->yspeed > 0) {
		m->yspeed = m->yspeed / 2 - 15;
		k->state = S_WALK;
		sfxPlay(SFX_FLIPPERS);
	}
	if (k->state == S_WALK && hasFeet && boxes(head, mfeet) && m->air && m->yspeed > 0) {
		m->yspeed = m->yspeed / 2 - 12;
		k->xspeed = 0;
		k->state = S_SHELL;
		sfxPlay(SFX_FLIPPERS);
	}
	if (k->state == S_SHELL && hasFeet && boxes(body, mfeet) && m->air && m->yspeed > 0) {
		if (k->air)
			k->yspeed += (m->yspeed - k->yspeed) * 0.5f;
		m->yspeed = m->yspeed / 4 - 12;
		sfxPlay(SFX_FLIPPERS);
		k->xspeed += m->x > k->x ? m->yspeed / 1.5f : -m->yspeed / 1.5f;
		k->xspeed += m->xspeed / 2;
	}
	if ((k->state == S_FLYING || k->state == S_WALK) && touch && !inv)
		hitMario(k, m);
	// a shell is pushed around, it doesn't hurt
	if (k->state == S_SHELL && !inv && ((touch && !m->air) || (hasHead && boxes(body, mhead) && m->air))) {
		k->xspeed += (m->xspeed - k->xspeed) / 2;
		k->xspeed += m->x > k->x ? -3 : 3;
	}
	if (k->state == S_FLYING || k->state == S_WALK)
		hurtSides(k, 5, false);

	// walked into the water: into its shell, or slowed down (underwater)
	if (k->state == S_WALK && waterHit(k->x, k->y)) {
		if (!k->underwater)
			k->state = S_SHELL;
		else
			k->xspeed *= 0.9f;
	}
	// a shell floats up to the surface
	if (k->state == S_SHELL) {
		int n = 0;
		while (waterHit(k->x, k->y - n + 5) && ++n <= 7)
			;
		if (waterHit(k->x, k->y - n + 5)) {
			if (!colSolid(k->x, k->y - 8)) {
				k->yspeed *= 0.9f;
				k->yspeed -= n / 7.0f;
			}
			if (colSolid(k->x, k->y + 3))
				k->y -= 5;
			k->xspeed *= 0.85f;
		}
	}

	if (k->state == S_WALK || k->state == S_SHELL) {
		if (anyAt(k->x, k->y)) {
			k->yspeed = 0;
		} else {
			k->yspeed += 1;
			if (k->yspeed > 7)
				k->yspeed *= 0.9f;
		}
	}
	for (int n = 0; n < 200 && colSolid(k->x + wide, k->y - tall / 2); n++) {
		k->x--;
		if (k->state == S_WALK && k->right)
			k->frame = F_TURN;
		if (k->state == S_SHELL)
			k->xspeed = fminf(-k->xspeed * 0.7f, k->xspeed);
	}
	for (int n = 0; n < 200 && colSolid(k->x - wide, k->y - tall / 2); n++) {
		k->x++;
		if (k->state == S_WALK && !k->right)
			k->frame = F_TURN;
		if (k->state == S_SHELL)
			k->xspeed = fmaxf(-k->xspeed * 0.7f, k->xspeed);
	}
	if (k->state != S_FLYING)
		for (int n = 0; n < 100 && anyAt(k->x, k->y + 3) && !anyAt(k->x, k->y - 1); n++)
			k->y++;
	for (int n = 0; n < 100 && anyAt(k->x, k->y - 1); n++)
		k->y--;
	for (int n = 0; n < 100 && colSolid(k->x, k->y - (k->state == S_SHELL ? 20 : 30)); n++)
		k->y++;
	// in the lava: into its shell, floating on it
	if (colLava(k->x, k->y))
		k->state = S_SHELL;
	if (colLava(k->x, k->y + 3)) {
		k->yspeed -= 0.1f;
		k->yspeed *= 0.8f;
		k->yspeed -= 1; // _root.gravity
	}
	// a Koopa's "air" never changes from false

	if (k->state == S_FLYING)
		k->frame = F_FLYING;
	if (k->state == S_WALK && k->frame != F_TURN)
		k->frame = F_WALK;
	if (k->state == S_SHELL) {
		k->frame = F_SHELL;
		if (fabsf(k->xspeed) > 1)
			enemiesAddHurtBox(k->x, k->y - 7, 0.15f, 0.15f, 1);
	}
	k->xspeed = fmaxf(fminf(k->xspeed, 12), -12);
	k->y += k->yspeed;
	k->x += k->xspeed;
}

// "Shy Guy Squish": Mario is held on its head, then bounces off
static void shySquish(Koopa *k, Mario *m, const MarioInput *in)
{
	if (k->animFrame >= 14)
		return;
	// knocked out (not stomped): the clip plays on, drops the coin at frame
	// 12 and vanishes in a sparkle at 14
	if (!k->bounce) {
		if (++k->animFrame == 12 && !k->coinDropped) {
			k->coinDropped = true;
			coinsDrop(k->x, k->y - 12);
		}
		return;
	}
	if (k->animFrame < 9) {
		m->yspeed = 0;
		float xdivide = fabsf(m->xspeed / 2) + 5;
		float y = k->y - 10.5f;
		if (fabsf(y - m->y) < 15)
			m->y += (y - m->y) / 5;
		if (fabsf(k->x - m->x) < 15)
			m->x += (k->x - m->x) / xdivide;
	}
	int f = ++k->animFrame;
	if (f == 3 || f == 5) {
		if (f == 5)
			sfxPlay(SFX_SHYGUY);
		if (!(m->landTime == 1 && k->bounce)) {
			if (in->jump)
				m->landTime = 2;
			else
				k->animFrame++;
		}
	} else if (f == 7) {
		if (!(m->landTime == 1) && in->jump)
			m->landTime = 2;
	} else if (f == 8) {
		m->y -= 5;

	} else if (f == 9) {
		if (m->action == ACT_EJUMP) {
			m->action = ACT_NONE;
			m->yspeed -= m->landTime == 1 ? 10 : m->landTime == 2 ? 12 : 7;
		} else {
			m->yspeed -= 9;
		}
	} else if (f == 12 && !k->coinDropped) {
		k->coinDropped = true;
		coinsDrop(k->x, k->y - 12);
	}
}

static void updateShyGuy(Koopa *k, Mario *m, const MarioInput *in)
{
	float sc = k->scale, wide = 7 * sc, tall = 25 * sc;
	if (k->state == S_WALK) {
		if (!k->idle) {
			walk(k, k->right ? 1 : -1);
			k->randomnum += frand() * 3 + 1; // randomWalkDistance
			if (k->randomnum > k->walkDistance) {
				k->idle = true;
				k->randomnum = 0;
			}
		} else {
			k->xspeed = groundFrictionF(k->xspeed, 0.5f, 1.2f);
			k->randomnum += frand() * 2 + 1; // randomIdleTime
			if (k->randomnum > k->idleTime) {
				k->idle = false;
				k->randomnum = 0;
				k->right = !k->right;
			}
		}
	}
	if (k->state == S_FLYING && k->airspeed > 0) {
		k->xspeed += ((k->right ? k->airspeed : -k->airspeed) - k->xspeed) / 5;
		if (++k->randomnum > k->walkDistance) {
			k->right = !k->right;
			k->randomnum = 0;
		}
	}
	if (k->state == S_WALK)
		k->xspeed *= 0.95f;

	float body[4], head[4], mbody[4], mfeet[4];
	partBox(k, 0.2123f, 0.1237f, 0, -2.55f, false, body);
	partBox(k, 0.2654f, 0.1416f, 0, -17.5f, false, head);
	bool hasBody = marioBodyBox(m, &mbody[0], &mbody[1], &mbody[2], &mbody[3]);
	bool hasFeet = marioFeetBox(m, &mfeet[0], &mfeet[1], &mfeet[2], &mfeet[3]);
	bool water = spinHits(m, body, head);
	bool inv = invincible(m);
	bool touch = hasBody && boxes(body, mbody);

	if (k->state == S_FLYING && touch && inv) {
		k->xspeed += m->xspeed / 2.5f;
		k->yspeed += m->yspeed / 5;
		k->rotspeed = m->xspeed * 2;
		k->state = S_TUMBLE;
		if (fabsf(k->xspeed / (sc / 2)) > 17)
			k->powerhit = true;
	}
	if ((k->state == S_WALK || k->state == S_TUMBLE) && k->yspeed > -3 && touch && inv) {
		bool walking = k->state == S_WALK;
		k->xspeed += m->xspeed / 1.5f;
		k->yspeed -= 5;
		k->y -= 5;
		k->rotspeed = m->xspeed * 2;
		k->state = S_TUMBLE;
		if (fabsf(k->xspeed / (sc / 2)) > (walking ? 23 : 14))
			k->powerhit = true;
	}
	if ((k->state == S_FLYING || k->state == S_WALK || k->state == S_TUMBLE) && water) {
		spun(k, m);
		k->state = S_TUMBLE;
		if (fabsf(k->xspeed / (sc / 2)) > 21)
			k->powerhit = true;
	}
	if (k->state == S_FLYING && hasFeet && boxes(head, mfeet) && m->air && m->yspeed > 0) {
		m->yspeed /= 2;
		m->xspeed /= 2;
		m->yspeed -= 15;
		m->action = ACT_SPIN;
		k->state = S_WALK;
	}
	if (k->state == S_WALK && hasFeet && boxes(head, mfeet) && m->air && m->yspeed > 0) {
		k->xspeed = 0;
		k->bounce = true;
		k->state = S_SQUISH;
		// frame 1 of "Shy Guy Squish"
		k->animFrame = 0;
		if (m->action == ACT_NONE) {
			m->landTime = in->jump ? 1 : 0;
			m->action = ACT_EJUMP;
		}
	}
	if ((k->state == S_FLYING || k->state == S_WALK) && touch && !inv)
		hitMario(k, m);
	if (k->state == S_FLYING || k->state == S_WALK)
		hurtSides(k, 9, true);

	// knocked out in the water or the lava (not while flying)
	if (k->state != S_FLYING && k->state != S_SQUISH && (waterHit(k->x, k->y) || colLava(k->x, k->y))) {
		k->state = S_SQUISH;
		k->xspeed = k->yspeed = 0;
	}
	if (k->state == S_SQUISH)
		return;
	if (k->state == S_WALK || k->state == S_TUMBLE) {
		if (anyAt(k->x, k->y)) {
			if (k->state == S_TUMBLE) {
				k->xspeed *= 0.9f;
				if (k->yspeed > 3 && k->powerhit) {
					k->state = S_SQUISH;
					k->rot = 0;
				} else if (fabsf(k->xspeed) < 3) {
					k->state = S_WALK;
				}
			}
			k->yspeed = 0;
			k->air = false;
		} else {
			k->yspeed += 1;
			if (k->yspeed > 7)
				k->yspeed *= 0.9f;
			k->air = true;
		}
	}
	for (int n = 0; n < 200 && colSolid(k->x + wide, k->y - tall / 2); n++) {
		k->x--;
		if (k->state == S_WALK)
			k->right = false;
		if (k->state == S_TUMBLE && fabsf(k->xspeed) > 3 && k->powerhit) {
			k->state = S_SQUISH;
			k->rot = -90;
		}
	}
	for (int n = 0; n < 200 && colSolid(k->x - wide, k->y - tall / 2); n++) {
		k->x++;
		if (k->state == S_WALK)
			k->right = true;
		if (k->state == S_TUMBLE && fabsf(k->xspeed) > 3 && k->powerhit) {
			k->state = S_SQUISH;
			k->rot = 90;
		}
	}
	if (k->state != S_FLYING)
		for (int n = 0; n < 100 && anyAt(k->x, k->y + 3) && !anyAt(k->x, k->y - 1); n++) {
			k->y++;
			k->air = false;
		}
	for (int n = 0; n < 100 && anyAt(k->x, k->y - 1); n++) {
		k->y--;
		k->air = false;
	}
	if (k->state == S_FLYING)
		k->frame = F_FLYING;
	if (k->state == S_WALK)
		k->frame = k->air ? F_JUMP : k->idle ? F_IDLE : F_WALK;
	if (k->state == S_TUMBLE) {
		k->frame = F_TUMBLE;
		k->rot += k->rotspeed;
		k->rotspeed *= 0.95f;
	} else if (k->state != S_SQUISH) {
		k->rotspeed = 0;
		k->rot = groundFrictionF(k->rot, 2, 1.1f);
	}
	k->yspeed = fmaxf(fminf(k->yspeed, 12), -12);
	k->xspeed = fmaxf(fminf(k->xspeed, 7), -7);
	k->y += k->yspeed;
	k->x += k->xspeed;
}

static void updateButterfly(Koopa *k)
{
	k->wave += k->maxxspeed / 5;
	if (++k->count > k->waittime) {
		k->right = !k->right;
		k->count = 0;
	}
	k->xspeed += k->right ? 0.1f : -0.1f;
	k->xspeed = fmaxf(fminf(k->xspeed, k->maxxspeed), -k->maxxspeed);
	k->x += k->xspeed;
	// "YI Butterfly Animation" jumps ahead by diff on frames 5 and 14
	k->animFrame++;
	if (k->animFrame == 4 || k->animFrame == 13)
		k->animFrame += k->diff;
	if (k->animFrame >= 18)
		k->animFrame -= 18;
}

// clip.gotoAndStop(frame): a new label starts its clip, the same one plays on
static void animate(Koopa *k)
{
	if (k->frame != k->shown) {
		k->shown = k->frame;
		k->animFrame = 0;
		if (k->frame == F_SHELL)
			k->shellFrame = 1;
		return;
	}
	switch (k->frame) {
	case F_WALK:
		k->animFrame = (k->animFrame + 1) % (k->kind == ENT_KOOPA ? 24 : 12);
		break;
	case F_FLYING:
		k->animFrame = (k->animFrame + 1) % (k->kind == ENT_KOOPA ? 18 : 40);
		break;
	case F_TURN:
		// its last frame turns the Koopa around
		if (++k->animFrame >= 14) {
			k->frame = F_WALK;
			k->right = !k->right;
		}
		break;
	case F_SHELL:
		k->shellFrame += fabsf(k->xspeed);
		while (k->shellFrame > 20)
			k->shellFrame -= 20;
		k->shellFrame = fmaxf(k->shellFrame, 1);
		break;
	default:
		break;
	}
}

void koopasUpdate(Mario *m, const MarioInput *in, float camX, float camY)
{
	for (int i = 0; i < count; i++) {
		Koopa *k = &koopas[i];
		if (k->kind == ENT_BUTTERFLY) {
			updateButterfly(k);
			continue;
		}
		float range = k->kind == ENT_SHYGUY ? 1000 : 600;
		bool near = fabsf(camX - k->x) < range && fabsf(camY - k->y) < range;
		k->active = fabsf(camX - k->x) < 600 && fabsf(camY - k->y) < 600;
		if (near && !paused) {
			if (k->kind == ENT_KOOPA) {
				updateKoopa(k, m);
				animate(k);
			} else if (k->state == S_SQUISH) {
				k->frame = F_SQUISH;
				if (k->shown != F_SQUISH) {
					k->shown = F_SQUISH;
					if (!k->bounce)
						k->animFrame = 0;
				} else {
					shySquish(k, m, in);
				}
			} else {
				updateShyGuy(k, m, in);
				if (k->state == S_SQUISH) {
					k->frame = k->shown = F_SQUISH;
					k->animFrame = 0;
				} else {
					animate(k);
				}
			}
		}
		if (k->state == S_SQUISH)
			k->deadcount++;
		bool far = fabsf(camX - k->x) > 600 || fabsf(camY - k->y) > 600;
		bool saveFar = fabsf(camX - k->saveX) > 600 || fabsf(camY - k->saveY) > 600;
		if ((far || (k->kind == ENT_SHYGUY && k->deadcount > 30)) && saveFar) {
			restart(k);
			k->shown = k->frame;
			k->animFrame = 0;
		}
	}
}

static void draw(int idx, float x, float y, float sx, float sy, float angle)
{
	objectsDrawSpriteEx(idx, x, y, sx, sy, angle, NULL);
}

void koopasDraw(float camX, float camY)
{
	for (int i = 0; i < count; i++) {
		const Koopa *k = &koopas[i];
		objectsSetTint(k->tint);
		float x = floorf(k->x + originX - camX), y = floorf(k->y + originY - camY);
		if (viewOutside(x, y, 60, 60, 60, 60))
			continue;
		int f = k->animFrame;
		if (k->kind == ENT_BUTTERFLY) {
			static const u16 *colors[6] = { obj_anim_butterfly0, obj_anim_butterfly1, obj_anim_butterfly2,
			                                obj_anim_butterfly3, obj_anim_butterfly4, obj_anim_butterfly5 };
			float s = k->bscale;
			draw(colors[k->color][f], x, y + sinf(k->wave) * 5 * s, k->xspeed > 0 ? s : -s, s, 0);
			continue;
		}
		if (!k->active)
			continue;
		float s = k->scale;
		if (k->kind == ENT_KOOPA) {
			// "Koopa Frames" at (0, -14); _xscale is negative going right
			float d = k->right ? -s : s;
			y -= 14 * s;
			switch (k->shown) {
			case F_TURN:   draw(obj_anim_koopa_turn[f > 14 ? 14 : f], x + d * (2 - f * 12 / 14.0f), y, d, s, 0); break;
			case F_FLYING: draw(obj_anim_koopa_fly[f], x + d * 2, y - 5 * s, d, s, 0); break;
			case F_SHELL:  draw(obj_anim_koopa_shell[(int)roundf(k->shellFrame) - 1], x, y + 7 * s, d, s, 0); break;
			default:       draw(obj_anim_koopa_walk[f], x, y - s, d, s, 0); break;
			}
			continue;
		}
		// "Shy Guy Clip" at (0, -10); _xscale is negative going left
		float d = k->right ? s : -s;
		y -= 10 * s;
		switch (k->shown) {
		case F_IDLE:   draw(obj_anim_shyguy_idle[0], x, y, d, s, k->rot * (d < 0 ? -1 : 1)); break;
		case F_WALK:   draw(obj_anim_shyguy_walk[f], x, y, d, s, k->rot * (d < 0 ? -1 : 1)); break;
		case F_JUMP:   draw(obj_anim_shyguy_jump[k->yspeed > 3 ? 2 : 1], x, y, d, s, k->rot * (d < 0 ? -1 : 1)); break;
		case F_TUMBLE: draw(obj_anim_shyguy_tumble[0], x, y, d, s, k->rot * (d < 0 ? -1 : 1)); break;
		case F_FLYING: draw(obj_anim_shyguy_fly[f], x, y + 3 * s, d, s, 0); break;
		case F_SQUISH: draw(obj_anim_shyguy_squish[f > 14 ? 14 : f], x, y + 9 * s, d, s, k->rot * (d < 0 ? -1 : 1)); break;
		default: break;
		}
	}
	objectsSetTint(0);
}
