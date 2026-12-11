// Cheep Cheeps, translated from "Cheep Cheep Code".
//
// They swim back and forth, turn around every few seconds, and chase Mario
// when he comes close (unless "hungry" is false). Out of the water they fall,
// and one that was chasing him jumps out. The spin, FLUDD's water and the dive
// knock them out; touching one hurts Mario.

#include <math.h>
#include <stdlib.h>
#include "cheeps.h"
#include "camera.h"
#include "collision.h"
#include "coins.h"
#include "enemies.h"
#include "game.h"
#include "objects.h"
#include "object_sprites.h"
#include "params.h"
#include "water.h"

#define MAX_CHEEPS 16
#define DEG (180 / (float)M_PI)

// labels of "Cheep Cheep Clip"
typedef enum { C_SWIM, C_CHASE, C_TURN, C_JUMP, C_SPIN, C_GONE } Frame;

typedef struct {
	int tint;          // port: its instance's filter (objectsSetTint)
	float saveX, saveY, x, y, xspeed, yspeed;
	float scale, idlespeed, chasespeed;
	int turncount;
	bool hungry, chase, lastframewater, coinDropped;
	float dir;            // sign of _xscale: 1 faces left
	float rot;            // _rotation
	float frameRot;       // clip.frame._rotation, while spinning
	float spinspeed;
	int count, stopchasing, spincount;
	Frame frame, shown;
	int animFrame;
} Cheep;

static Cheep cheeps[MAX_CHEEPS];
static int count;
static int originX, originY;

static float frand(void)
{
	return rand() / (RAND_MAX + 1.0f);
}

static void restartVars(Cheep *c)
{
	c->stopchasing = 0;
	c->chase = false;
	c->xspeed = c->yspeed = 0;
	c->count = rand() % 96 + 1;
	c->frame = c->shown = C_SWIM;
	c->animFrame = rand() % 19; // clip.frame.gotoAndPlay(random(19)+1)
	c->frameRot = 0;
}

bool cheepsInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	count = 0;
	for (int i = 0; i < room->entity_count && count < MAX_CHEEPS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_CHEEP)
			continue;
		Cheep *c = &cheeps[count++];
		*c = (Cheep){ 0 };
		const char *p = e->text;
		c->tint = objectsTintOf(p);
		c->turncount = (int)paramNum(p, "turncount", 96);
		c->idlespeed = paramNum(p, "idlespeed", 2);
		c->chasespeed = paramNum(p, "chasespeed", 0.5f);
		c->hungry = !paramIs(p, "hungry", "false", false);
		c->scale = paramNum(p, "scale", 1);
		c->dir = 1;
		c->x = c->saveX = e->x - originX;
		c->y = c->saveY = e->y - originY;
		restartVars(c);
	}
	return true;
}

// HitTest(ground, X, Y): the layer at (X, Y), or BPlatforms at the Cheep Cheep itself
static bool hitPlatforms(const Cheep *c, float x, float y)
{
	return colSolid(x, y) || colSemi(c->x, c->y);
}

static bool hitWater(const Cheep *c)
{
	return waterHit(c->x, c->y) || colSemi(c->x, c->y);
}

// "body": a Lineless Movieclip at (0, 7.4), 0.2654 x 0.2651, turned with the clip
static void bodyBox(const Cheep *c, float box[4])
{
	float x0 = -7.5f, x1 = 7.5f, y0 = 7.4f - 14.98f, y1 = 7.4f;
	float r = c->rot / DEG, cs = cosf(r), sn = sinf(r);
	float sx = c->dir * c->scale, sy = c->scale;
	box[0] = box[1] = 1e9f;
	box[2] = box[3] = -1e9f;
	for (int k = 0; k < 4; k++) {
		float px = (k & 1 ? x1 : x0) * sx, py = (k & 2 ? y1 : y0) * sy;
		float qx = c->x + px * cs - py * sn, qy = c->y + px * sn + py * cs;
		box[0] = fminf(box[0], qx);
		box[2] = fmaxf(box[2], qx);
		box[1] = fminf(box[1], qy);
		box[3] = fmaxf(box[3], qy);
	}
}

static bool boxes(const float a[4], const float b[4])
{
	return a[0] <= b[2] && a[2] >= b[0] && a[1] <= b[3] && a[3] >= b[1];
}

static void spin(Cheep *c, const Mario *m)
{
	c->frame = C_SPIN;
	c->spinspeed = fabsf(m->xspeed);
	c->spincount = 0;
}

static float wrap(float a)
{
	while (a > 180)
		a -= 360;
	while (a < -180)
		a += 360;
	return a;
}

static void live(Cheep *c, Mario *m)
{
	float sc = c->scale, wide = 9, tall = 8;
	float dx = m->x - c->x, dy = m->y - c->y;
	float distance = sqrtf(dx * dx + dy * dy);
	if (c->stopchasing > 0)
		c->stopchasing--;
	if (hitWater(c)) {
		if (!c->lastframewater)
			c->frame = C_SWIM;
		c->lastframewater = true;
		if (!c->chase) {
			c->rot *= 0.7f;
			if (++c->count > c->turncount) {
				c->count = 0;
				c->frame = C_TURN;
				c->dir = -c->dir;
			}
			if (c->dir < 0)
				c->xspeed += (c->idlespeed - c->xspeed) / 7;
			else
				c->xspeed += (-c->idlespeed - c->xspeed) / 7;
			if (distance < 80 * sc && c->hungry && c->stopchasing <= 0 && !game.playpause)
				c->chase = true;
		} else {
			c->frame = C_CHASE;
			float rot = atan2f(dy, dx) * DEG - 180;
			if (dx > 0) {
				if (c->dir > 0) {
					c->rot += 180;
					c->dir = -1;
				}
				rot += 180;
			} else if (c->dir < 0) {
				c->rot += 180;
				c->dir = 1;
			}
			rot = wrap(rot);
			// _rotation is kept between -180 and 180 by Flash
			c->rot = wrap(c->rot);
			c->rot = wrap(c->rot - (c->rot - rot) / 3);
			float r = c->rot / DEG;
			if (c->dir > 0) {
				c->xspeed -= cosf(r) * c->chasespeed;
				c->yspeed -= sinf(r) * c->chasespeed;
			} else {
				c->xspeed += cosf(r) * c->chasespeed;
				c->yspeed += sinf(r) * c->chasespeed;
			}
			if (distance > 100 * sc || game.playpause || c->stopchasing > 0) {
				c->chase = false;
				c->frame = C_SWIM;
			}
		}
		c->xspeed *= 0.7f;
		c->yspeed *= 0.7f;
	} else {
		// out of the water
		if (c->chase && c->lastframewater) {
			c->xspeed *= 2;
			c->rot = 0;
			c->yspeed = -11;
			c->frame = C_JUMP;
		}
		c->lastframewater = false;
		c->yspeed += marioGravity; // _root.gravity
	}

	float body[4], mbody[4];
	bodyBox(c, body);
	bool hasBody = marioBodyBox(m, &mbody[0], &mbody[1], &mbody[2], &mbody[3]);
	bool mariowater = marioWaterHits(m, body);
	// Turbo isn't there yet: only the dive
	bool invincible = m->action == ACT_DIVE && fabsf(m->xspeed) > 0.3f;
	if (hasBody && boxes(body, mbody) && invincible) {
		c->xspeed += m->xspeed;
		c->yspeed += m->yspeed - 5;
		spin(c, m);
	}
	// explosions and shells
	float hy = c->y - tall / 2;
	bool left = enemiesHurtAt(c->x - wide, hy), right = enemiesHurtAt(c->x + wide, hy);
	if (left && right) {
		c->yspeed -= 7 / 5.0f / sc;
		c->xspeed += (frand() * 4 - 2 - c->xspeed / 1.5f) / sc;
		spin(c, m);
		return;
	}
	if (left) {
		c->yspeed -= 7 / 5.0f / sc;
		c->xspeed += fmaxf((5 - c->xspeed / 1.5f) / sc, 0);
		spin(c, m);
	}
	if (right) {
		c->yspeed -= 7 / 5.0f / sc;
		c->xspeed += fminf((-5 - c->xspeed / 1.5f) / sc, 0);
		spin(c, m);
	}
	if (mariowater) {
		spin(c, m);
		c->yspeed -= 1.5f / sc;
		marioWaterPush(m, c->x, sc, &c->xspeed);
	}
	if (hasBody && boxes(body, mbody) && !invincible && c->frame != C_SPIN && c->frame != C_GONE) {
		c->stopchasing = 32;
		marioHit(m, 1, 90, -5, m->x > c->x ? 7 : -7, 7, HIT_VOICE, false);
	}
}

static void collide(Cheep *c)
{
	float sc = c->scale, wide = 9 * sc, tall = 8 * sc;
	if (hitPlatforms(c, c->x, c->y + tall)) {
		for (int n = 0; n < 200 && hitPlatforms(c, c->x, c->y + tall - 1); n++)
			c->y--;
		if (!c->lastframewater) {
			c->yspeed = -4;
			c->xspeed *= -0.5f;
			c->xspeed += frand() * 4 - 2;
			if (c->frame != C_GONE && c->frame != C_SPIN)
				c->frame = C_SWIM;
			if (c->xspeed < 0 && c->dir < 0)
				c->dir = 1;
			if (c->xspeed > 0 && c->dir > 0)
				c->dir = -1;
		} else {
			c->yspeed = -c->yspeed * 0.7f;
		}
	}
	if (hitPlatforms(c, c->x, c->y - tall)) {
		for (int n = 0; n < 200 && hitPlatforms(c, c->x, c->y - tall); n++)
			c->y++;
		c->yspeed = -c->yspeed * 0.7f;
	}
	if (hitPlatforms(c, c->x + wide, c->y)) {
		for (int n = 0; n < 200 && hitPlatforms(c, c->x + wide, c->y); n++)
			c->x--;
		c->xspeed = -c->xspeed * 0.7f;
	}
	if (hitPlatforms(c, c->x - wide, c->y)) {
		for (int n = 0; n < 200 && hitPlatforms(c, c->x - wide, c->y); n++)
			c->x++;
		c->xspeed = -c->xspeed * 0.7f;
	}
	c->x += c->xspeed;
	c->y += c->yspeed;
}

// clip.gotoAndStop(frame): a new label starts its clip over; each clip plays by itself
static void animate(Cheep *c)
{
	if (c->frame != c->shown) {
		c->shown = c->frame;
		c->animFrame = 0;
		return;
	}
	switch (c->shown) {
	case C_SWIM:  c->animFrame = (c->animFrame + 1) % 19; break;
	case C_CHASE: c->animFrame = (c->animFrame + 1) % 11; break;
	case C_TURN:
		if (c->animFrame < 3)
			c->animFrame++;
		if (c->animFrame == 3)
			c->frame = C_SWIM; // its frame 3: _parent._parent.frame = "swim"
		break;
	case C_JUMP:
		// frame 23: prevFrame(), and it stops
		if (c->animFrame < 22)
			c->animFrame++;
		break;
	case C_GONE:
		if (c->animFrame < 7) {
			c->animFrame++;
			// frame 4: a coin, the first time only
			if (c->animFrame == 4 && !c->coinDropped) {
				c->coinDropped = true;
				coinsDrop(c->x, c->y - 4);
			}
		}
		break;
	default:
		break;
	}
}

static bool far(float camX, float camY, float x, float y)
{
	return fabsf(camX - x) > 600 || fabsf(camY - y) > 600;
}

void cheepsUpdate(Mario *m, float camX, float camY)
{
	for (int i = 0; i < count; i++) {
		Cheep *c = &cheeps[i];
		bool near = !game.paused && !far(camX, camY, c->x, c->y);
		if (!near) {
			if (c->frame == C_GONE && far(camX, camY, c->x, c->y) && far(camX, camY, c->saveX, c->saveY)) {
				c->x = c->saveX;
				c->y = c->saveY;
				restartVars(c);
			}
			continue;
		}
		if (c->frame != C_SPIN && c->frame != C_GONE) {
			live(c, m);
		} else if (c->frame == C_SPIN) {
			c->xspeed *= 0.85f;
			c->yspeed *= 0.85f;
			c->spincount++;
			c->frameRot += c->spinspeed * 6;
			if (c->spincount > 16)
				c->frame = C_GONE;
		} else if (far(camX, camY, c->x, c->y) && far(camX, camY, c->saveX, c->saveY)) {
			c->x = c->saveX;
			c->y = c->saveY;
			restartVars(c);
		}
		collide(c);
		animate(c);
	}
}

void cheepsDraw(float camX, float camY)
{
	for (int i = 0; i < count; i++) {
		const Cheep *c = &cheeps[i];
		objectsSetTint(c->tint);
		float x = c->x + originX - camX, y = c->y + originY - camY;
		if (viewOutside(x, y, 40, 40, 40, 40))
			continue;
		float sx = c->dir * c->scale, sy = c->scale;
		float r = c->rot / DEG, cs = cosf(r), sn = sinf(r);
		float ox = 0, oy = 0, angle = c->rot;
		int idx;
		int f = c->animFrame;
		switch (c->shown) {
		case C_CHASE: idx = obj_anim_cheep_chase[f]; break;
		case C_TURN:  idx = obj_anim_cheep_turn[f]; break;
		case C_JUMP:  idx = obj_anim_cheep_jump[f]; break;
		case C_SPIN:
			idx = obj_anim_cheep_tumble[0];
			ox = -2, oy = 2;
			// the clip's own turn, inside a mirrored clip
			angle += c->dir < 0 ? -c->frameRot : c->frameRot;
			break;
		case C_GONE:
			idx = obj_anim_cheep_gone[f];
			ox = 2, oy = -2;
			break;
		default:      idx = obj_anim_cheep_swim[f]; break;
		}
		ox *= sx;
		oy *= sy;
		objectsDrawSpriteEx(idx, floorf(x + ox * cs - oy * sn), floorf(y + ox * sn + oy * cs), sx, sy, angle, NULL);
	}
	objectsSetTint(0);
}
