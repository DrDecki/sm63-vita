// Enemies of a room, translated from their clips' code: Goombas and Bob-ombs.
//
// Like in the original, an enemy only runs while it's within 600 pixels of
// the camera. Once it's far enough, a defeated enemy comes back where it
// started, but only the first defeat drops a coin.

#include <math.h>
#include <stdlib.h>
#include "enemies.h"
#include "params.h"
#include "camera.h"
#include "sfx.h"
#include "collision.h"
#include "coins.h"
#include "game.h"
#include "objects.h"
#include "object_sprites.h"
#include "water.h"

#define MAX_ENEMIES 96
#define DEG (180 / (float)M_PI)

typedef enum { G_IDLE, G_JUMP, G_WALKRIGHT, G_WALKLEFT, G_SQUISH, G_TUMBLE } GoombaFrame;
// labels of "Bomb omb frames"; "Idle" isn't one, so it keeps the last one
typedef enum { B_WALKLEFT, B_WALKRIGHT, B_TUMBLE, B_EXPLODE, B_EXPLODE2, B_IDLE } BombFrame;

// _root.Course.Enemyhurt: what explosions leave for a few ticks, which knocks
// enemies over. "EnemyHurtBox" is a 100 pixel circle.
typedef struct {
	float x, y, rx, ry;
	int time, count;
} HurtBox;

#define MAX_HURTBOXES 16
static HurtBox hurtBoxes[MAX_HURTBOXES];

typedef struct {
	EntityKind kind;
	int tint;             // port: its instance's filter (objectsSetTint)
	float scale;          // Goomba: "scale" (2 in some rooms), its size and weight
	float saveX, saveY;   // where it starts, in the original's coordinates
	float x, y, xspeed, yspeed;
	bool active;          // near the camera last tick
	bool coinDropped;     // _root["coindata"...][coinnum]
	bool spawned, removed; // thrown by King Bob-omb: gone once it has blown up
	bool arena;           // battleArena (Kamek's): always running, a coin each time, gone once beaten

	// Goomba
	GoombaFrame frame, shownFrame;
	int animFrame;        // frame of the clip "Goomba Frames" shows
	bool seeing, see, hurt, tumble, powerhit, air, jump, bounce;
	float tumblerot;
	int randomnum, deadcount;
	int moveDirection;    // 1 right, -1 left
	int eyeFrame;         // the "eye" clip, its bounds are the Goomba's sight
	float eyeRotation;

	// Bob-omb
	BombFrame bframe, bshown;
	bool exploding;
	int explodetimer;
	int winderFrame;
} Enemy;

static C2D_SpriteSheet sheet;
static Enemy enemies[MAX_ENEMIES];
static int enemyCount;
static int originX, originY;
static int arenaDefeated; // _root.Course.BackGFX.defeatedcount

static void goombaRestart(Enemy *e)
{
	e->deadcount = 0;
	e->powerhit = e->seeing = e->see = e->hurt = false;
	e->frame = G_IDLE;
	e->xspeed = e->yspeed = 0;
	e->air = e->tumble = false;
	e->tumblerot = 0;
	e->bounce = false;
	e->x = e->saveX;
	e->y = e->saveY;
	e->explodetimer = 0;
	e->exploding = false;
	if (e->kind == ENT_BOBOMB)
		e->bframe = B_IDLE;
}

static void addHurtBox(float x, float y, float scaleX, float scaleY, int time)
{
	for (int i = 0; i < MAX_HURTBOXES; i++) {
		if (hurtBoxes[i].time == 0) {
			hurtBoxes[i] = (HurtBox){ x, y, 50 * scaleX, 50 * scaleY, time, 0 };
			return;
		}
	}
}

static bool hurtAt(float x, float y)
{
	for (int i = 0; i < MAX_HURTBOXES; i++) {
		const HurtBox *h = &hurtBoxes[i];
		if (h->time == 0)
			continue;
		float dx = (x - h->x) / h->rx, dy = (y - h->y) / h->ry;
		if (dx * dx + dy * dy <= 1)
			return true;
	}
	return false;
}

void enemiesAddHurtBox(float x, float y, float scaleX, float scaleY, int time)
{
	addHurtBox(x, y, scaleX, scaleY, time);
}

bool enemiesHurtAt(float x, float y)
{
	return hurtAt(x, y);
}

// count >= time: removeMovieClip
static void updateHurtBoxes(void)
{
	for (int i = 0; i < MAX_HURTBOXES; i++) {
		HurtBox *h = &hurtBoxes[i];
		if (h->time == 0)
			continue;
		if (h->count >= h->time)
			h->time = 0;
		else
			h->count++;
	}
}

// what both enemies do when an explosion is next to them, at their sides
static void explosionHit(Enemy *e, float wide, float tall)
{
	float sc = e->scale > 0 ? e->scale : 1; // a big Goomba is pushed less
	bool left = hurtAt(e->x - wide, e->y - tall / 2), right = hurtAt(e->x + wide, e->y - tall / 2);
	if (left && right) {
		e->tumble = true;
		e->yspeed -= 7 / 5.0f / sc;
		e->xspeed += ((rand() / (float)RAND_MAX * 4 - 2) - e->xspeed / 1.5f) / sc;
		e->y -= 3;
		if (fabsf(e->yspeed / (sc / 2)) > 5)
			e->powerhit = true;
		return;
	}
	if (left) {
		e->tumble = true;
		e->yspeed -= 7 / 5.0f / sc;
		e->xspeed += fmaxf((12 - e->xspeed / 1.5f) / sc, 0);
		e->y -= 3;
		if (fabsf(e->xspeed / (sc / 2)) > 10)
			e->powerhit = true;
	}
	if (right) {
		e->tumble = true;
		e->yspeed -= 7 / 5.0f / sc;
		e->xspeed += fminf((-12 - e->xspeed / 1.5f) / sc, 0);
		e->y -= 3;
		if (fabsf(e->xspeed / (sc / 2)) > 10)
			e->powerhit = true;
	}
}

static void addEnemies(const Room *room, bool switched);

bool enemiesInit(const Room *room)
{
	sheet = objectsSheet(); // freed by objectsExit()
	originX = room->origin_x;
	originY = room->origin_y;
	enemyCount = 0;
	arenaDefeated = 0;
	addEnemies(room, false);
	for (int i = 0; i < MAX_HURTBOXES; i++)
		hurtBoxes[i].time = 0;
	return sheet != NULL;
}

// the ones that come with a Switch
void enemiesAddSwitched(const Room *room)
{
	addEnemies(room, true);
}

static void addEnemies(const Room *room, bool switched)
{
	for (int i = 0; i < room->entity_count && enemyCount < MAX_ENEMIES; i++) {
		const RoomEntity *re = &room->entities[i];
		if (re->kind != ENT_GOOMBA && re->kind != ENT_BOBOMB)
			continue;
		if (!ENTITY_SWITCHED(re) != !switched)
			continue;
		Enemy *e = &enemies[enemyCount++];
		*e = (Enemy){0};
		e->kind = re->kind;
		e->tint = objectsTintOf(re->text);
		e->scale = re->kind == ENT_GOOMBA ? fmaxf(paramNum(re->text, "scale", 1), 0.1f) : 1;
		e->saveX = re->x - originX;
		e->saveY = re->y - originY;
		// movedirection and the walk counter start at random
		e->randomnum = rand() % 2;
		e->moveDirection = e->randomnum == 0 ? 1 : -1;
		goombaRestart(e);
		e->shownFrame = G_IDLE;
		e->animFrame = 0;
		e->bframe = e->bshown = B_WALKLEFT;
		// a lit one falling in (onClipEvent: tumble, xspeed, yspeed, exploding)
		if (paramIs(re->text, "tumble", "true", false)) {
			e->tumble = true;
			e->xspeed = paramNum(re->text, "xspeed", 0);
			e->yspeed = paramNum(re->text, "yspeed", 0);
		}
		if (paramIs(re->text, "exploding", "true", false)) {
			e->exploding = true;
			e->explodetimer = (int)paramNum(re->text, "explodetimer", 0);
		}
	}
}

// a Bob-omb that shows up later in the room (1-2's "Bomb Layer"): an
// ordinary one, falling in with "tumble = true" and its xspeed
void enemiesAddBomb(float x, float y, float xspeed)
{
	if (enemyCount >= MAX_ENEMIES)
		return;
	Enemy *e = &enemies[enemyCount++];
	*e = (Enemy){0};
	e->kind = ENT_BOBOMB;
	e->scale = 1;
	e->saveX = x;
	e->saveY = y;
	e->randomnum = rand() % 2;
	e->moveDirection = e->randomnum == 0 ? 1 : -1;
	goombaRestart(e);
	e->shownFrame = G_IDLE;
	e->bframe = e->bshown = B_WALKLEFT;
	e->tumble = true;
	e->xspeed = xspeed;
}

// King Bob-omb throws a lit Bob-omb ("BombombCode" attached to BackGFX)
void enemiesSpawnBomb(float x, float y, float xspeed, float yspeed)
{
	Enemy *e = NULL;
	for (int i = 0; i < enemyCount && !e; i++)
		if (enemies[i].removed)
			e = &enemies[i];
	if (!e) {
		if (enemyCount >= MAX_ENEMIES)
			return;
		e = &enemies[enemyCount++];
	}
	*e = (Enemy){0};
	e->kind = ENT_BOBOMB;
	e->saveX = e->x = x;
	e->saveY = e->y = y;
	e->xspeed = xspeed;
	e->yspeed = yspeed;
	e->spawned = true;
	e->coinDropped = true;
	e->tumble = true;
	e->tumblerot = 45;
	e->exploding = true;
	e->explodetimer = 0;
	e->moveDirection = xspeed > 0 ? 1 : -1;
	e->bframe = e->bshown = B_TUMBLE;
}

// "GoombaCode" / "BombombCode" attached by Kamek's spells and pipes, with
// battleArena = true: they run however far the camera is, drop their coin every
// time, never start over, and are taken away once beaten
// (_root.Course.BackGFX.defeatedcount++)
void enemiesSpawnArena(EntityKind kind, float x, float y)
{
	Enemy *e = NULL;
	for (int i = 0; i < enemyCount && !e; i++)
		if (enemies[i].removed)
			e = &enemies[i];
	if (!e) {
		if (enemyCount >= MAX_ENEMIES)
			return;
		e = &enemies[enemyCount++];
	}
	*e = (Enemy){0};
	e->kind = kind;
	e->scale = 1;
	e->saveX = x;
	e->saveY = y;
	e->arena = true;
	e->randomnum = rand() % 2;
	e->moveDirection = e->randomnum == 0 ? 1 : -1;
	goombaRestart(e);
	e->shownFrame = G_IDLE;
	e->bframe = e->bshown = B_WALKLEFT;
}

int enemiesArenaDefeated(void)
{
	return arenaDefeated;
}

void enemiesExit(void)
{
	sheet = NULL;
}

static bool anyAt(float x, float y)
{
	return colSolid(x, y) || colSemi(x, y);
}

static bool boxes(const float a[4], const float b[4])
{
	return a[0] <= b[2] && a[2] >= b[0] && a[1] <= b[3] && a[3] >= b[1];
}

// Moveright / Moveleft: only walk on where there's ground ahead
static void goombaMove(Enemy *e, int dir)
{
	bool offground = true;
	for (int x2 = 15; x2 < 30; x2 += 10) {
		float xs = dir * x2 + e->xspeed * 7;
		float adding = 3;
		for (float ys = -5; ys < 30; ys += (adding += 0.5f)) {
			adding = fminf(adding, 5);
			if (colLava(e->x + xs, e->y + ys)) // lava isn't ground
				continue;
			if (anyAt(e->x + xs, e->y + ys)) {
				offground = false;
				break;
			}
			// water ahead: no ground, whatever an earlier column found
			if (waterHit(e->x + xs, e->y + ys)) {
				offground = true;
				break;
			}
		}
	}
	if (!offground) {
		e->xspeed += dir * 0.5f; // walkspeed
	} else {
		e->randomnum = 0;
		e->moveDirection = -dir;
		// Moveleft's version of this test can never be true
		if (dir > 0 && !e->air)
			e->frame = G_IDLE;
	}
}

// bounding box of the eye clip ("Goomba Eyesight"): a cone drawn invisible,
// longer on some frames, turned by a few degrees at random
static void eyeBox(const Enemy *e, float box[4])
{
	float x0 = -209, x1 = 209, y0 = -63, y1 = 35;
	if (e->eyeFrame == 19) {
		x0 = -288; x1 = 286; y0 = -85; y1 = 85;
	} else if (e->eyeFrame >= 9 && e->eyeFrame <= 11) {
		x0 = -288; x1 = 288; y0 = -75; y1 = 35;
	}
	float r = e->eyeRotation / DEG, c = cosf(r), s = sinf(r);
	float cx[4] = { x0, x1, x1, x0 }, cy[4] = { y0, y0, y1, y1 };
	box[0] = box[1] = 1e9f;
	box[2] = box[3] = -1e9f;
	for (int i = 0; i < 4; i++) {
		// the eye sits in the scaled clip (its own scale undoes the size)
		float px = cx[i] * c - cy[i] * s + e->x + 0.1f * e->scale, py = cx[i] * s + cy[i] * c + e->y - 2.95f * e->scale;
		box[0] = fminf(box[0], px); box[2] = fmaxf(box[2], px);
		box[1] = fminf(box[1], py); box[3] = fmaxf(box[3], py);
	}
}

static void eyeUpdate(Enemy *e)
{
	if (e->eyeFrame == 19) {
		if (!e->seeing) {
			e->eyeFrame = 0;  // gotoAndPlay(1)
		}
		return;
	}
	if (e->seeing) {
		e->eyeFrame = 19; // gotoAndStop(20)
		e->eyeRotation = 0;
		return;
	}
	if (++e->eyeFrame == 12)
		e->eyeRotation = rand() / (float)RAND_MAX * 20 - 10;
	if (e->eyeFrame >= 18)
		e->eyeFrame = 0;
}

// "Goomba Squished", while it holds Mario on top after a stomp. Frames are
// counted from 0 in animFrame.
static void squishFrame(Enemy *e, Mario *m, const MarioInput *in)
{
	int f = e->animFrame;
	if (f == 0) {
		if (e->bounce && m->action == ACT_NONE) {
			m->landTime = in->jump ? 1 : 0;
			m->action = ACT_EJUMP;
		}
	} else if (f == 3 || f == 5) {
		if (!(m->landTime == 1 && e->bounce)) {
			if (in->jump)
				m->landTime = 2;
			else
				e->animFrame++; // nextFrame()
		}
	} else if (f == 7) {
		sfxPlay(SFX_GOOMBA_DIE);
		if (e->bounce)
			m->y -= 5;
		if (!(m->landTime == 1 && e->bounce) && in->jump)
			m->landTime = 2;
	} else if (f == 8) {
		if (e->bounce) {
			if (m->action == ACT_EJUMP) {
				m->action = ACT_NONE;
				m->yspeed -= m->landTime == 1 ? 10 : m->landTime == 2 ? 12 : 8;
			} else {
				m->yspeed -= 9;
			}
		}
	} else if (f == 11) {
		if (!e->coinDropped) {
			e->coinDropped = true;
			coinsDrop(e->x, e->y - 12);
		}
	}
}

static void squishUpdate(Enemy *e, Mario *m, const MarioInput *in)
{
	if (e->animFrame >= 12)
		return;
	// frames 1 to 8: Mario is held on the Goomba's head
	if (e->bounce && e->animFrame < 8) {
		m->yspeed = 0;
		float xdivide = fabsf(m->xspeed / 2) + 5;
		float y = e->y - fmaxf(7 - 1.5f * e->scale, 2) * e->scale; // Y -= count*scale
		if (fabsf(y - m->y) < 15)
			m->y += (y - m->y) / 5;
		if (fabsf(e->x - m->x) < 15)
			m->x += (e->x - m->x) / xdivide;
	}
	e->animFrame++;
	squishFrame(e, m, in);
}

static void goombaUpdate(Enemy *e, Mario *m, const MarioInput *in)
{
	if (e->hurt) {
		e->xspeed = e->yspeed = 0;
		e->tumble = false;
	}

	// _xscale = _yscale = scale*100: its clips (and so its body and head) grow
	float sc = e->scale;
	float body[4] = { e->x - 7.5f * sc, e->y - 7.04f * sc, e->x + 7.5f * sc, e->y + 0.95f * sc };
	float head[4] = { e->x - 7.5f * sc, e->y - 21.0f * sc, e->x + 7.5f * sc, e->y - 13.0f * sc };
	float mbody[4], mfeet[4], eye[4];
	bool hasBody = marioBodyBox(m, &mbody[0], &mbody[1], &mbody[2], &mbody[3]);
	bool hasFeet = marioFeetBox(m, &mfeet[0], &mfeet[1], &mfeet[2], &mfeet[3]);
	eyeBox(e, eye);

	// _root.playpause (reading a sign) blinds them
	if (hasBody && boxes(eye, mbody) && !e->tumble && m->action != ACT_SIGN && m->action != ACT_TALK) {
		if (!e->seeing) {
			e->see = true;
			sfxPlay(SFX_GOOMBA_SEE);
		}
		e->seeing = true;
	} else {
		e->seeing = e->see = false;
	}

	// knocked over by a dive
	if (hasBody && boxes(body, mbody) && m->action == ACT_DIVE && fabsf(m->xspeed) > 1) {
		e->tumble = true;
		e->yspeed -= fabsf((m->xspeed + 1) / 5) / sc;
		e->xspeed += (m->xspeed - e->xspeed / 1.5f) / sc;
		e->y -= 3;
		if (fabsf(e->xspeed / (sc / 2)) > 17)
			e->powerhit = true;
	}

	// knocked over by Mario charging with the Turbo nozzle (Goomba: |xspeed| >= 7)
	if (hasBody && boxes(body, mbody) && marioTurboDash(m, 7)) {
		e->tumble = true;
		e->yspeed -= fabsf((m->xspeed + 1) / 5) / sc;
		e->xspeed += (m->xspeed - e->xspeed / 1.5f) / sc;
		e->y -= 3;
		if (fabsf(e->xspeed / (sc / 2)) > 25)
			e->powerhit = true;
	}

	explosionHit(e, 10 * sc, 25 * sc);

	// the spin throws it away, FLUDD's jets push it (charClip.frame.water, charClip.water)
	if (marioWaterHits(m, body) || marioWaterHits(m, head)) {
		e->tumble = true;
		e->yspeed -= 1.5f / sc;
		marioWaterPush(m, e->x, sc, &e->xspeed);
		if (fabsf(e->xspeed / (sc / 2)) > 9)
			e->powerhit = true;
		e->y -= 3;
	}

	// touching Mario hurts him, unless he dives into it
	if (hasBody && boxes(body, mbody) && !e->tumble &&
	    !(m->action == ACT_DIVE && fabsf(m->xspeed) > 0.3f) && !marioTurboDash(m, 7.01f))
		marioHit(m, 1, 90, -5, m->x > e->x ? 7 : -7, 7, HIT_VOICE, false);

	// stomped
	if (hasFeet && boxes(head, mfeet) && m->air && m->yspeed > 0) {
		m->yspeed = 0;
		e->hurt = true;
		e->tumblerot = 0;
		e->bounce = true;
	}
	if (waterHit(e->x, e->y)) {
		e->hurt = true;
		e->tumblerot = 0;
	}

	if (!anyAt(e->x, e->y)) {
		e->y += e->yspeed;
		e->yspeed += 1;
		e->yspeed *= 0.98f;
		e->air = true;
	}
	if (anyAt(e->x, e->y)) {
		if (e->air)
			e->jump = false;
		e->air = false;
		if (!e->tumble) {
			e->yspeed = fminf(0, e->yspeed);
		} else {
			if (fabsf(e->yspeed) + fabsf(e->xspeed / 2) > 11) {
				e->tumble = false;
				if (e->powerhit) {
					e->tumblerot = 0;
					e->hurt = true;
				}
			}
			if (e->yspeed > 3) {
				e->yspeed = fminf(0, -e->yspeed + 2);
				e->xspeed = groundFrictionF(e->xspeed, 2, 1.2f);
			} else {
				e->xspeed = groundFrictionF(e->xspeed, 0.5f, 1.1f);
				e->yspeed = 0;
			}
			if (fabsf(e->xspeed) < 2) {
				e->tumble = false;
				if (e->powerhit) {
					e->tumblerot = 0;
					e->hurt = true;
				}
			}
		}
	}
	for (int n = 0; n < 100 && anyAt(e->x, e->y - 3); n++)
		e->y--;

	// walls (wide 10*scale, tall 25*scale)
	for (int n = 0; n < 100 && colSolid(e->x + 10 * sc, e->y - 12.5f * sc); n++) {
		e->x--;
		e->moveDirection = -1;
		e->randomnum = 0;
		if (e->tumble) {
			if (e->xspeed < 7)
				e->xspeed = fmaxf(e->xspeed * 0.7f, -e->xspeed * 0.7f);
			else if (e->xspeed > 0 && e->powerhit) {
				e->hurt = true;
				e->tumblerot = -90;
			}
		}
	}
	for (int n = 0; n < 100 && colSolid(e->x - 10 * sc, e->y - 12.5f * sc); n++) {
		e->x++;
		e->moveDirection = 1;
		e->randomnum = 0;
		if (e->tumble) {
			if (e->xspeed > 7)
				e->xspeed = fminf(e->xspeed * 0.7f, -e->xspeed * 0.7f);
			else if (e->xspeed < 0 && e->powerhit) {
				e->hurt = true;
				e->tumblerot = 90;
			}
		}
	}

	// down slopes, then out of the ground
	for (int n = 0; n < 100 && anyAt(e->x, e->y + 3) && !(colSolid(e->x, e->y - 1) || colSemi(e->x, e->y - 3)); n++)
		e->y++;
	for (int n = 0; n < 100 && (colSolid(e->x, e->y - 1) || colSemi(e->x, e->y - 3)); n++)
		e->y--;

	// squashed by the lava, without a bounce (the original also sets Mario's
	// yspeed to 0 here, copied from the stomp: left out)
	if (colLava(e->x, e->y)) {
		e->hurt = true;
		e->tumblerot = 0;
		e->bounce = false;
	}

	if (e->hurt) {
		if (e->frame != G_SQUISH)
			sfxPlay(SFX_GOOMBA_STOMP);
		e->frame = G_SQUISH;
	}
	if (e->air && e->frame != G_SQUISH)
		e->frame = G_JUMP;

	if (e->seeing && !e->tumble && e->frame != G_SQUISH) {
		if (m->x > e->x && fabsf(m->x - e->x) > 20)
			goombaMove(e, 1);
		else if (m->x < e->x && fabsf(m->x - e->x) > 20)
			goombaMove(e, -1);
		else if (!e->air)
			e->frame = G_IDLE;
	}
	if (!e->seeing && !e->tumble && e->frame != G_SQUISH) {
		e->randomnum++;
		goombaMove(e, e->moveDirection);
		if (e->randomnum > 100) { // WalkDistance
			e->moveDirection = -e->moveDirection;
			e->randomnum = 0;
		}
	}
	if (e->see) {
		e->jump = true;
		e->see = false;
	}
	if (e->jump && !e->air) {
		e->yspeed = -5;
		e->y -= 3;
		e->jump = false;
		e->frame = G_JUMP;
	}

	bool ground3 = anyAt(e->x, e->y + 3);
	if (!e->air && e->frame != G_SQUISH && !e->tumble && fabsf(e->xspeed) > 0.3f && ground3)
		e->frame = e->xspeed > 0 ? G_WALKRIGHT : G_WALKLEFT;
	else if (!e->air && e->frame != G_SQUISH && !e->tumble)
		e->frame = G_IDLE;
	// "air == true && Platforms(y+3) || BPlatforms(y+3)", as written
	if ((e->air && colSolid(e->x, e->y + 3)) || colSemi(e->x, e->y + 3)) {
		if (e->frame != G_SQUISH && !e->tumble && fabsf(e->xspeed) > 0.3f && ground3)
			e->frame = e->xspeed > 0 ? G_WALKRIGHT : G_WALKLEFT;
		else if (!e->air && e->frame != G_SQUISH && !e->tumble)
			e->frame = G_IDLE;
	}
	if (e->tumble && !e->hurt) {
		e->tumblerot += e->xspeed * 3;
		e->frame = G_TUMBLE;
	}

	if (e->yspeed > 7)
		e->yspeed *= 0.9f;
	e->yspeed = fmaxf(fminf(e->yspeed, 10), -10);
	e->xspeed = fmaxf(fminf(e->xspeed, 15), -15);
	e->x += e->xspeed;
	if (!e->tumble)
		e->xspeed = groundFrictionF(e->xspeed, 0.3f, 1.1f);
	else
		e->xspeed = groundFrictionF(e->xspeed, 0.05f, 1.01f);
	if (!e->tumble && fabsf(e->tumblerot) > 0) {
		e->tumblerot = groundFrictionF(e->tumblerot, 5, 1.3f);
		e->frame = G_TUMBLE;
	}
}


// ---- Bob-omb ("Bomb omb Code") ----

// Moveright / Moveleft of the Bob-omb look further down, and walk faster once lit
static void bombMove(Enemy *e, int dir)
{
	bool offground = true;
	for (int x2 = 15; x2 < 30; x2 += 10) {
		float xs = dir * x2 + e->xspeed * 7;
		float adding = 3;
		// "adding += 2" going right, "+= 0.5" going left
		for (float ys = -5; ys < 100; ys += (adding += dir > 0 ? 2 : 0.5f)) {
			adding = fminf(adding, 5);
			if (colLava(e->x + xs, e->y + ys))
				continue;
			if (anyAt(e->x + xs, e->y + ys)) {
				offground = false;
				break;
			}
			// water: this column looks no further down
			if (waterHit(e->x + xs, e->y + ys))
				break;
		}
	}
	if (!offground) {
		e->xspeed += dir * 0.5f;
		if (e->exploding)
			e->xspeed += dir * 0.5f / 3;
	} else {
		e->randomnum = 0;
		e->moveDirection = -dir;
	}
}

static bool exploded(const Enemy *e)
{
	return e->bframe == B_EXPLODE || e->bframe == B_EXPLODE2;
}

static void bombExplode(Enemy *e, float hurtY, float hurtScaleX, float hurtScaleY)
{
	if (!exploded(e)) {
		addHurtBox(e->x, e->y - hurtY, hurtScaleX, hurtScaleY, 6);
		sfxPlay(SFX_EXPLOSION);
	}
	e->bframe = e->air ? B_EXPLODE2 : B_EXPLODE;
}

static void bombUpdate(Enemy *e, Mario *m)
{
	if (e->hurt) {
		e->xspeed = e->yspeed = 0;
		e->tumble = false;
	}
	if (exploded(e) && !e->coinDropped) {
		e->coinDropped = true;
		coinsDrop(e->x, e->y - 12);
		if (e->arena)
			arenaDefeated++;
	}
	if (exploded(e))
		return;

	float body[4] = { e->x - 7.5f, e->y - 7.04f, e->x + 7.5f, e->y + 0.95f };
	float mbody[4], eye[4];
	bool hasBody = marioBodyBox(m, &mbody[0], &mbody[1], &mbody[2], &mbody[3]);
	eyeBox(e, eye);
	// eye._xscale = 40: a narrower sight than the Goomba's
	float cx = e->x + 0.1f;
	eye[0] = cx + (eye[0] - cx) * 0.4f;
	eye[2] = cx + (eye[2] - cx) * 0.4f;

	if (hasBody && boxes(eye, mbody) && m->action != ACT_SIGN && m->action != ACT_TALK) {
		if (!e->tumble) {
			if (!e->seeing)
				e->see = true;
			e->seeing = true;
		}
	} else {
		e->seeing = e->see = false;
	}

	if (hasBody && boxes(body, mbody) && m->action == ACT_DIVE && fabsf(m->xspeed) > 1) {
		e->tumble = true;
		e->yspeed -= fabsf((m->xspeed + 1) / 5);
		e->xspeed += m->xspeed - e->xspeed / 1.5f;
		e->y -= 3;
		if (fabsf(e->xspeed / 0.5f) > 17)
			e->powerhit = true;
	}
	// knocked over by Mario charging with the Turbo nozzle (Bomb omb Code: |xspeed| >= 7)
	if (hasBody && boxes(body, mbody) && marioTurboDash(m, 7)) {
		e->tumble = true;
		e->yspeed -= fabsf((m->xspeed + 1) / 5);
		e->xspeed += (m->xspeed - e->xspeed / 1.5f) * 0.8f;
		e->y -= 3;
		if (fabsf(e->xspeed / 0.5f) > 20)
			e->powerhit = true;
	}
	explosionHit(e, 10, 25);
	if (marioWaterHits(m, body)) {
		e->tumble = true;
		e->yspeed *= 0.9f;
		e->yspeed -= 1.5f;
		marioWaterPush(m, e->x, 1, &e->xspeed);
		if (fabsf(e->xspeed / 0.5f) > 9)
			e->powerhit = true;
		e->y -= 3;
	}

	// walking into it only pushes Mario away (MarioHit with no damage)
	if (hasBody && boxes(body, mbody) && !e->tumble && !(m->action == ACT_DIVE && fabsf(m->xspeed) > 0.3f) &&
	    !marioTurboDash(m, 7.01f)) {
		if (m->x > e->x) {
			if (marioHit(m, 0, 0, 0, 3, 0, HIT_QUIET, false))
				e->xspeed -= fmaxf(m->xspeed / 3, 0);
		} else {
			if (marioHit(m, 0, 0, 0, -3, 0, HIT_QUIET, false))
				e->xspeed -= fminf(m->xspeed / 3, 0);
		}
	}
	if (waterHit(e->x, e->y)) {
		e->hurt = true;
		e->tumblerot = 0;
	}

	if (!anyAt(e->x, e->y)) {
		e->y += e->yspeed;
		e->yspeed += 1;
		e->yspeed *= 0.98f;
		e->air = true;
	}
	if (anyAt(e->x, e->y)) {
		if (e->air)
			e->jump = false;
		e->air = false;
		if (!e->tumble) {
			e->yspeed = fminf(0, e->yspeed);
		} else {
			if (fabsf(e->yspeed) + fabsf(e->xspeed / 2) > 11) {
				e->tumble = false;
				if (e->powerhit) {
					e->tumblerot = 0;
					e->hurt = true;
				}
			}
			if (e->yspeed > 3) {
				e->yspeed = fminf(0, -e->yspeed + 2);
				e->xspeed = groundFrictionF(e->xspeed, 2, 1.2f);
			} else {
				e->xspeed = groundFrictionF(e->xspeed, 0.5f, 1.1f);
				e->yspeed = 0;
			}
			if (fabsf(e->xspeed) < 2) {
				e->tumble = false;
				if (e->powerhit) {
					e->tumblerot = 0;
					e->hurt = true;
				}
			}
		}
	}
	for (int n = 0; n < 100 && anyAt(e->x, e->y - 3); n++) {
		e->y--;
		if (e->powerhit && fabsf(e->xspeed) > 3) {
			e->hurt = true;
			e->tumblerot = 0;
		}
	}
	for (int n = 0; n < 100 && colSolid(e->x + 10, e->y - 12.5f); n++) {
		e->x--;
		e->moveDirection = -1;
		e->randomnum = 0;
		if (e->tumble) {
			if (e->xspeed < 7)
				e->xspeed = fmaxf(e->xspeed * 0.7f, -e->xspeed * 0.7f);
			else if (e->xspeed > 0 && e->powerhit) {
				e->hurt = true;
				e->tumblerot = -90;
			}
		}
	}
	for (int n = 0; n < 100 && colSolid(e->x - 10, e->y - 12.5f); n++) {
		e->x++;
		e->moveDirection = 1;
		e->randomnum = 0;
		if (e->tumble) {
			if (e->xspeed > 7)
				e->xspeed = fminf(e->xspeed * 0.7f, -e->xspeed * 0.7f);
			else if (e->xspeed < 0 && e->powerhit) {
				e->hurt = true;
				e->tumblerot = 90;
			}
		}
	}
	for (int n = 0; n < 100 && anyAt(e->x, e->y + 3) && !(colSolid(e->x, e->y - 1) || colSemi(e->x, e->y - 3)); n++)
		e->y++;
	for (int n = 0; n < 100 && (colSolid(e->x, e->y - 1) || colSemi(e->x, e->y - 3)); n++)
		e->y--;

	if (e->hurt) {
		bombExplode(e, 25, 0.35f, 0.5f);
		return;
	}

	if (e->seeing && !e->tumble) {
		if (m->x > e->x && fabsf(m->x - e->x) > 20)
			bombMove(e, 1);
		else if (m->x < e->x && fabsf(m->x - e->x) > 20)
			bombMove(e, -1);
	}
	if (!e->seeing && !e->tumble) {
		e->randomnum++;
		bombMove(e, e->moveDirection);
		if (e->randomnum > 100) {
			e->moveDirection = -e->moveDirection;
			e->randomnum = 0;
		}
	}
	if (e->see) {
		e->see = false;
		if (!e->exploding)
			sfxPlay(SFX_FUSE);
		e->exploding = true; // the fuse is lit
	}

	bool ground3 = anyAt(e->x, e->y + 3);
	if (!e->air && !e->tumble && fabsf(e->xspeed) > 0.3f && ground3)
		e->bframe = e->xspeed > 0 ? B_WALKRIGHT : B_WALKLEFT;
	if (((e->air && colSolid(e->x, e->y + 3)) || colSemi(e->x, e->y + 3)) &&
	    !e->tumble && fabsf(e->xspeed) > 0.3f && ground3)
		e->bframe = e->xspeed > 0 ? B_WALKRIGHT : B_WALKLEFT;
	if (e->tumble && !e->hurt) {
		e->tumblerot += e->xspeed * 3;
		e->bframe = B_TUMBLE;
	}
	if (e->yspeed > 7)
		e->yspeed *= 0.9f;
	// clip.frame._rotation goes back to 0 out of the tumble
	if (fabsf(e->tumblerot) > 0 && e->bframe != B_TUMBLE) {
		e->tumblerot *= 0.8f;
		if (fabsf(e->tumblerot) < 10)
			e->tumblerot = 0;
	}
	e->yspeed = fmaxf(fminf(e->yspeed, 9), -12);
	e->xspeed = fmaxf(fminf(e->xspeed, 10), -10);
	e->x += e->xspeed;
	if (!e->tumble)
		e->xspeed = groundFrictionF(e->xspeed, 0.3f, 1.1f);
	else
		e->xspeed = groundFrictionF(e->xspeed, 0.05f, 1.01f);
	if (!e->tumble && fabsf(e->tumblerot) > 0) {
		e->tumblerot = groundFrictionF(e->tumblerot, 5, 1.3f);
		e->bframe = B_TUMBLE;
	}
	if (e->bframe != B_TUMBLE)
		e->tumblerot = 0;

	if (e->exploding && ++e->explodetimer >= 96)
		bombExplode(e, 15, 0.3f, 0.3f);

	if (e->spawned) {
		// "Explode Bomb-omb Code": out of the lava, blowing up (sound, hurt box)
		bool lava = false;
		for (int n = 0; n < 100 && colLava(e->x, e->y); n++) {
			e->y--;
			lava = true;
		}
		if (lava && !exploded(e))
			bombExplode(e, 15, 0.3f, 0.3f);
	} else if (colLava(e->x, e->y) && !exploded(e)) {
		// "Bomb omb Code": frame = "explode" in the lava, with no sound and no
		// hurt box (the explosion's own box still hurts Mario)
		e->bframe = B_EXPLODE;
	}
}

// clip.gotoAndStop(frame), then the clips' own timelines
static void bombAnimate(Enemy *e)
{
	int speed = e->exploding ? 2 : 1;   // nextFrame() on top of play() once lit
	if (e->bframe != B_IDLE && e->bframe != e->bshown) {
		e->bshown = e->bframe;
		e->animFrame = 0;
		return;
	}
	switch (e->bshown) {
	case B_WALKLEFT:
	case B_WALKRIGHT:
		for (int i = 0; i < speed; i++) {
			e->animFrame++;
			if (e->animFrame == 19 || e->animFrame == 20)
				e->animFrame = 27;  // gotoAndPlay("end")
			if (e->animFrame >= 30)
				e->animFrame = 0;
		}
		break;
	case B_EXPLODE:
		if (e->animFrame < 12)
			e->animFrame++;
		break;
	case B_EXPLODE2:
		if (e->animFrame < 14)
			e->animFrame++;
		break;
	default:
		break;
	}
	e->winderFrame = (e->winderFrame + speed) % 20;
}

// "explode" in the explosion: a box that knocks Mario down for 2 HP
static void bombExplosionHit(Enemy *e, Mario *m)
{
	if (e->bshown != B_EXPLODE || e->animFrame > 5)
		return;
	float mbody[4];
	if (!marioBodyBox(m, &mbody[0], &mbody[1], &mbody[2], &mbody[3]))
		return;
	float box[4] = { e->x - 16.01f, e->y - 22.16f, e->x + 16.01f, e->y - 2.15f };
	if (e->animFrame >= 3) {
		box[1] = e->y - 43.87f;
		box[3] = e->y + 1.15f;
	}
	if (boxes(box, mbody))
		marioHit(m, 2, 90, -7, m->x > e->x ? 5 : -5, 10, SFX_SQUISH, true);
}

// the middle of the view (_root.currentCamX, currentCamY), for the steps' sound
static float viewX, viewY;

// "Goomba Walking" (and "left"), frame 4: a step, heard by how near the Goomba is
// to the middle of the view (its distancevolume: 100 - 0.15 a pixel), panned to
// its side; Goomba-Walk above 60, Goomba-Walk2 above 30
static void walkSound(const Enemy *e)
{
	float vol = 100 - fminf(100, hypotf(viewX - e->x, viewY - e->y) * 15 / 100);
	float pan = fmaxf(-100, fminf(100, -(viewX - e->x) / 2));
	if (vol > 60)
		sfxPlayAt(SFX_GOOMBA_WALK, vol / 100, pan / 100);
	else if (vol > 30)
		sfxPlayAt(SFX_M_GOOMBA_WALK_2, vol / 100, pan / 100);
}

// clip.gotoAndStop(frame): a new label starts its clip over
static void goombaAnimate(Enemy *e, Mario *m, const MarioInput *in)
{
	if (e->frame != e->shownFrame) {
		e->shownFrame = e->frame;
		e->animFrame = 0;
		if (e->frame == G_SQUISH)
			squishFrame(e, m, in);
		return;
	}
	switch (e->frame) {
	case G_WALKRIGHT:
	case G_WALKLEFT:
		e->animFrame = (e->animFrame + 1) % 8;
		if (e->animFrame == 3)
			walkSound(e);
		break;
	case G_JUMP:
		// stops on its third frame until the Goomba falls
		if (e->animFrame < 2)
			e->animFrame++;
		else if (e->animFrame == 2 && e->yspeed > 0)
			e->animFrame = 3;
		break;
	case G_SQUISH:
		squishUpdate(e, m, in);
		break;
	default:
		break;
	}
}

void enemiesUpdate(Mario *m, const MarioInput *in, float camX, float camY)
{
	viewX = camX;
	viewY = camY;
	updateHurtBoxes();
	for (int i = 0; i < enemyCount; i++) {
		Enemy *e = &enemies[i];
		if (e->removed)
			continue;
		bool near = fabsf(camX - e->x) < 600 && fabsf(camY - e->y) < 600;
		e->active = near;
		if (e->arena) {
			e->active = true;
			if (e->kind == ENT_BOBOMB) {
				bombUpdate(e, m);
				bombAnimate(e);
				bombExplosionHit(e, m);
				if (exploded(e) && ++e->deadcount >= 30)
					e->removed = true;
			} else {
				if (e->frame != G_SQUISH) {
					eyeUpdate(e);
					goombaUpdate(e, m, in);
				}
				goombaAnimate(e, m, in);
				// "Goomba Squished", its last frame: removeMovieClip
				if (e->frame == G_SQUISH && e->animFrame >= 12) {
					e->removed = true;
					arenaDefeated++;
				}
			}
			if (e->removed)
				e->active = false;
			continue;
		}
		if (e->spawned) {
			if (near) {
				bombUpdate(e, m);
				bombAnimate(e);
				bombExplosionHit(e, m);
			}
			if (exploded(e) && ++e->deadcount >= 30) {
				e->removed = true;
				e->active = false;
			}
			continue;
		}
		if (e->kind == ENT_BOBOMB) {
			if (near) {
				bombUpdate(e, m);
				bombAnimate(e);
				bombExplosionHit(e, m);
			}
			if (exploded(e))
				e->deadcount++;
			bool saveFar = fabsf(camX - e->saveX) > 600 || fabsf(camY - e->saveY) > 600;
			if ((e->deadcount >= 30 || !near) && saveFar) {
				// the clip keeps its label ("Idle" isn't one); start a new walk
				if (exploded(e)) {
					e->bshown = B_WALKLEFT;
					e->animFrame = 0;
				}
				goombaRestart(e);
			}
			continue;
		}
		if (!near) {
			if (e->frame == G_SQUISH)
				e->deadcount++;
			if (e->deadcount > 30 || fabsf(camX - e->saveX) > 600 || fabsf(camY - e->saveY) > 600)
				goombaRestart(e);
			continue;
		}
		if (e->frame != G_SQUISH) {
			eyeUpdate(e);
			goombaUpdate(e, m, in);
		}
		goombaAnimate(e, m, in);
	}
}

static void drawImageScaled(int idx, float x, float y, float angle, bool mirror, float sc, const C2D_ImageTint *tint)
{
	const ObjectFrame *of = &object_frames[idx];
	C2D_Image img = objectsImage(of->f.image);
	float w = of->w * sc, h = of->h * sc;
	// a negative width mirrors the texture; the pivot is then measured from the right
	C2D_DrawParams p = {
		{ x, y, mirror ? -w : w, h },
		{ mirror ? w + of->f.x * sc : -of->f.x * sc, -of->f.y * sc },
		0.5f,
		angle / DEG,
	};
	C2D_DrawImage(img, &p, tint);
}

static void drawImageEx(int idx, float x, float y, float angle, bool mirror, const C2D_ImageTint *tint)
{
	drawImageScaled(idx, x, y, angle, mirror, 1, tint);
}

static void drawImage(int idx, float x, float y, float angle)
{
	drawImageEx(idx, x, y, angle, false, NULL);
}

// the lit Bob-omb turns red: setTransform with the green and blue going down
static void bombTint(const Enemy *e, C2D_ImageTint *tint)
{
	float t = e->explodetimer;
	float blink = sinf(powf(t, 3) / 700 / DEG) * 25 + 25 + t / 6;
	float ga = -(t * t) / 100 + 100 + blink;
	float k = fminf(fmaxf(1 - ga / 100, 0), 1);
	C2D_PlainImageTint(tint, C2D_Color32(255, 0, 0, 255), k);
}

static void drawBomb(const Enemy *e, float x, float y)
{
	int f = e->animFrame;
	C2D_ImageTint tint;
	const C2D_ImageTint *t = NULL;
	if (e->exploding && e->explodetimer < 96 && !exploded(e)) {
		bombTint(e, &tint);
		t = &tint;
	}
	// the fuse burns down with explodetimer: gotoAndStop(Math.round(explodetimer/10))
	int fuse = (int)floorf(e->explodetimer / 10.0f + 0.5f) - 1;
	fuse = fuse < 0 ? 0 : fuse > 8 ? 8 : fuse;

	switch (e->bshown) {
	case B_WALKLEFT:
	case B_WALKRIGHT:
	case B_IDLE: {
		// "Bomb omb Walking" at (0, -6), mirrored to walk right
		bool right = e->bshown == B_WALKRIGHT;
		float s = right ? -1 : 1, wy = y - 6;
		const PartPlacement *w = &bomb_winder_at[f], *fu = &bomb_fuse_at[f];
		drawImageEx(obj_anim_bomb_walk[f], x, wy, 0, right, t);
		drawImageEx(obj_anim_bomb_winder[e->winderFrame], x + s * w->x, wy + w->y, 0, w->mirrored != right, t);
		drawImageEx(obj_anim_bomb_fuse[fuse], x + s * fu->x, wy + fu->y, 0, fu->mirrored != right, t);
		break;
	}
	case B_TUMBLE:
		drawImageEx(obj_anim_bomb_tumble[0], x, y - 4, e->tumblerot, false, t);
		break;
	case B_EXPLODE:
		drawImage(obj_anim_bomb_explode[f > 12 ? 12 : f], x, y - 10, 0);
		break;
	case B_EXPLODE2:
		drawImage(obj_anim_bomb_explode_air[f > 14 ? 14 : f], x, y, 0);
		break;
	}
}

void enemiesDraw(float camX, float camY)
{
	if (!sheet)
		return;
	for (int i = 0; i < enemyCount; i++) {
		const Enemy *e = &enemies[i];
		if (!e->active)
			continue;
		objectsSetTint(e->tint);
		float x = floorf(e->x + originX - camX), y = floorf(e->y + originY - camY);
		if (viewOutside(x, y, 60, 60, 60, 60))
			continue;
		if (e->kind == ENT_BOBOMB) {
			drawBomb(e, x, y);
			continue;
		}
		// "Goomba Frames" sits 8 pixels up; the clip is scaled by "scale"
		float sc = e->scale;
		y -= 8 * sc;
		int f = e->animFrame;
		switch (e->shownFrame) {
		case G_IDLE:      drawImageScaled(obj_anim_goomba_idle[0], x, y, 0, false, sc, NULL); break;
		case G_JUMP:      drawImageScaled(obj_anim_goomba_jump[f], x, y - sc, -e->tumblerot, false, sc, NULL); break;
		case G_WALKRIGHT: drawImageScaled(obj_anim_goomba_walk[f], x, y, -e->tumblerot, false, sc, NULL); break;
		case G_WALKLEFT:  drawImageScaled(obj_anim_goomba_walk_left[f], x, y, 0, false, sc, NULL); break;
		case G_SQUISH:    drawImageScaled(obj_anim_goomba_squish[f > 12 ? 12 : f], x + 0.35f * sc, y + 5.1f * sc, -e->tumblerot, false, sc, NULL); break;
		// "frame" shows its second frame, unless it was a hard hit
		case G_TUMBLE:    drawImageScaled(obj_anim_goomba_tumble[e->powerhit ? 0 : 1], x, y, -e->tumblerot, false, sc, NULL); break;
		}
	}
	objectsSetTint(0);
}
