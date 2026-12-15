// Mario's movement, translated from _root.UnpausedCharEngine in the original game,
// plus the code of each animation clip (dive, spin, ground pound...), which in Flash
// drives a good part of the moves. Everything runs at the original 32 ticks per second.
// FLUDD only has the hover nozzle so far. Ice and puddles aren't in yet.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "mario.h"
#include "bowser.h"
#include "sfx.h"
#include "collision.h"
#include "mario_sprites.h"
#include "luigi_sprites.h"
#include "luigi_extra.h"
#include "game.h"
#include "world.h"
#include "idle_sprites.h"
#include "luigi_idle_sprites.h"
#include "mario_wings.h"
#include "mario_sling.h"
#include "mario_talk.h"
#include "camera.h"
#include "powerups.h"
#include "water.h"
#include "readahead.h"
#include "music.h"
#include "mario_swim.h"
#include "mario_lava.h"
#include "mario_nozzles.h"
#include "luigi_nozzles.h"
#include "faint_sprites.h"
#include "steps.h"
#include "readahead.h"


// _root.gravity: 1, made smaller by some wind zones of Tall Tall Mountain (zones.c)
float marioGravity = 1.0f;
#define GRAVITY marioGravity
#define BOUNCE 0.5f
#define WALK_SPEED 1.2f
#define ICE_ACCEL 5     // _root.IceAccel
#define PUDDLE_ACCEL 2.2f // _root.PuddleAccel
// _root.jumpspeed: Mariojumpspeed 10, Luigijumpspeed 11 (CharCode, every frame)
#define JUMP_SPEED (game.luigi ? 11.0f : 10.0f)
#define AIR_WALK_SPEED 5.0f
#define AIR_MAX_WALK_SPEED 20.0f
#define DIVE_SPEED 35.0f
#define RISE_SPEED 0.1f
#define HOVER_SPEED 0.92f
#define TURBO_SPEED 75.0f  // _root.turbospeed
#define ROCKET_BLAST 25.0f // _root.RocketBlast
#define WATER_DROWN_SPEED (32 * 2.5f) // _root.WaterDrownSpeed: ticks for each air point under water
#define WATER_HEAL_SPEED 8            // _root.WaterHealSpeed: and to get one back

// _root.Controll: false while stunned out of water, or held by a cutscene or a message
static bool controll;

#define DEG (180 / (float)M_PI)

static float groundFriction(float a, float b, float c)
{
	float d = a > 0 ? 1 : -1;
	a = fabsf(a) - b;
	if (a < 0)
		a = 0;
	return a / c * d;
}

static float asRound(float a)
{
	return floorf(a + 0.5f);
}

// steering in the air, divided by how much a move allows it
static void airControl(Mario *m, const MarioInput *in, float div)
{
	if (in->right)
		m->xspeed -= fminf((m->xspeed - AIR_WALK_SPEED) / (AIR_MAX_WALK_SPEED / 3), 0) / div;
	if (in->left)
		m->xspeed -= fmaxf((m->xspeed + AIR_WALK_SPEED) / (AIR_MAX_WALK_SPEED / 3), 0) / div;
}

// _root.KeySPACE() && _root.Power>0 && _root.WaterAmount>0 && _root.Fluddpow == "H"
// Not in the original (asked for): with the wing cap, FLUDD works, but not
// while Mario flies with the wings
static const Mario *sprayer;
static bool fluddHeld; // the last input's FLUDD button
static bool spraying(const MarioInput *in)
{
	return in->fludd && !(game.wingCap && sprayer && sprayer->action == ACT_FLY);
}

static bool hovering(const Mario *m, const MarioInput *in)
{
	return spraying(in) && m->power > 0 && m->water > 0 && m->fludd == FLUDD_HOVER;
}

// the Rocket and Turbo nozzles need a full Power gauge
static bool nozzleOn(const Mario *m, const MarioInput *in, Fludd f)
{
	return spraying(in) && m->power >= 100 && m->water > 0 && m->fludd == f;
}

// "Rocket WaterBlast": holding the button charges the jet (frames 1-9, going back
// down once it's let go), then it can't be stopped: 5 frames slowing the fall, and
// the blast on frame 16, pushing Mario up for 8 more frames.
// "ChargeLine"s the charge attaches to "Rocket WaterBlast", one a frame: each
// one turned at random and started at a random frame from 0 to 9; frames 10
// to 14 tween a line (from 27.5-53.5 to 7.5-18.5 above the clip's origin)
// from transparent to black, and frame 15 removes it
#define MAX_CHARGE_LINES 16
static struct { float rot; int frame; } chargeLines[MAX_CHARGE_LINES];
static int chargeLineCount;

static void chargeLinesUpdate(const Mario *m)
{
	if (m->action != ACT_NONE || m->fludd != FLUDD_ROCKET) {
		chargeLineCount = 0; // Mario Main left R1-R4: the clip is gone
		return;
	}
	int n = 0;
	for (int i = 0; i < chargeLineCount; i++)
		if (++chargeLines[i].frame < 15)
			chargeLines[n++] = chargeLines[i];
	chargeLineCount = n;
}

static void addChargeLine(void)
{
	if (chargeLineCount >= MAX_CHARGE_LINES)
		return;
	chargeLines[chargeLineCount].rot = rand() % 360;
	chargeLines[chargeLineCount].frame = rand() % 10;
	chargeLineCount++;
}

static void rocketUpdate(Mario *m, const MarioInput *in)
{
	chargeLinesUpdate(m);
	int f = m->rocketFrame;
	if (f < 1)
		f = 1;
	// the jet is only on the frames "R1" to "R4" and the swimming ones
	if (m->action != ACT_NONE || m->fludd != FLUDD_ROCKET) {
		if (f >= 16)
			f = 1;
		m->rocketFrame = f;
		return;
	}
	if (game.playpause)
		return;
	if (f <= 9) {
		bool on = nozzleOn(m, in, FLUDD_ROCKET);
		f = on ? f + 1 : (f > 1 ? f - 1 : 1);
		if (on)
			addChargeLine();
	} else if (f < 16) {
		f++;
		m->yspeed *= 0.97f;
		if (f == 15)
			m->power = 1;
		if (f == 16) {
			m->water -= 500;
			m->power = 0;
			m->yspeed = fminf(-ROCKET_BLAST + fmaxf(m->yspeed / 3, 0), m->yspeed);
		}
	} else {
		m->power = 0;
		m->yspeed -= ROCKET_BLAST / 50;
		if (m->inWater)
			m->yspeed -= ROCKET_BLAST / 45;
		m->lockon = false;
		if (in->right) {
			m->xspeed += 0.7f;
			m->rotation += 5;
		}
		if (in->left) {
			m->xspeed -= 0.7f;
			m->rotation -= 5;
		}
		if (++f >= 24)
			f = 1;
	}
	m->rocketFrame = f;
}

// the Turbo nozzle: pushes Mario forward, swims up or down with Up and Down,
// and runs on water
static void turboUpdate(Mario *m, const MarioInput *in)
{
	if (!nozzleOn(m, in, FLUDD_TURBO))
		return;
	m->water -= 5;
	float speed = !m->air && !m->ice ? TURBO_SPEED : TURBO_SPEED / 2;
	m->xspeed -= (m->xspeed + m->facing * speed) / 30;
	if (m->inWater && !game.playpause) {
		m->yspeed -= GRAVITY / 3;
		if (in->up) {
			m->rotation += m->facing * 10;
			m->yspeed -= GRAVITY / 1.5f;
		}
		if (in->down) {
			m->rotation -= m->facing * 10;
			m->yspeed += GRAVITY / 1.5f;
		}
	}
	if (!m->inWater && waterHit(m->x, m->y + 5)) {
		m->fallCount = 0;
		if (waterHit(m->x, m->y) && !game.playpause) {
			m->yspeed -= GRAVITY / 5;
			m->y--;
		}
		m->water += 50;
		m->yspeed = fminf(0, m->yspeed);
		if (!in->right && !in->left)
			m->xspeed = groundFriction(m->xspeed, 0.1f, 1.05f);
		m->xspeed -= (m->xspeed + m->facing * TURBO_SPEED / 2) / 30;
		m->frame = 2;
		if (in->up) {
			m->lockon = false;
			m->yspeed = fminf(m->yspeed, -JUMP_SPEED / 1.5f);
			m->frame = 3;
		}
	}
}

static void startDive(Mario *m)
{
	if (m->facing < 0)
		m->xspeed -= (m->xspeed - DIVE_SPEED) / 5;
	else
		m->xspeed -= (m->xspeed + DIVE_SPEED) / 5;
	// with the wing cap, attackFrame = "Flying" and yspeed *= 0.5, without a sound
	if (game.wingCap) {
		m->action = ACT_FLY;
		m->yspeed *= 0.5f;
		return;
	}
	sfxPlay(SFX_DIVE);
	m->action = ACT_DIVE;
	m->yspeed += 3;
}

static int nozzleFailed = -1; // the nozzle atlases (a kind of nozzleKinds) that didn't load in this room

void marioInit(Mario *m, float x, float y)
{
	nozzleFailed = -1;
	*m = (Mario){0};
	m->x = m->prevX = x;
	m->y = m->prevY = y;
	m->facing = 1;
	m->air = true;
	m->lockon = true;
	m->frame = 1;
	m->diveWait = 7;
	m->walkFrame = 1;
	m->stillNaN = true;
	m->idleClip = -1;
	m->shownFrame = -1;
	m->yscale = 100;
	m->tall = 34;
	m->wide = 10;
	m->water = TOTAL_WATER;
	m->power = TOTAL_POWER;
	m->jetFrame = 1;
	m->jetKey = -1;
}

static void rotationCode(Mario *m)
{
	const float distance = 5;
	float r = m->rotation / DEG;
	float pts[2][2];

	for (int side = 0; side < 2; side++) {
		float dir = side == 0 ? -1 : 1;
		float px = m->x + dir * cosf(r) * distance;
		float py = m->y - sinf(r) * distance + 15;
		bool hit = false;

		for (int i = 0; i < 9; i++) {
			if (!hit)
				py -= 5;
			for (int n = 0; n < 50 && !colAny(px, py) && colAny(px, py + 7); n++) {
				py++;
				hit = true;
			}
			for (int n = 0; n < 50 && colAny(px, py); n++) {
				py--;
				hit = true;
			}
			if (hit)
				break;
			if (i >= 8) {
				px = m->x + dir * cosf(r) * distance;
				py = m->y - sinf(r) * distance;
			}
		}
		pts[side][0] = px;
		pts[side][1] = py;
	}

	float ground = atan2f(pts[1][1] - pts[0][1], pts[1][0] - pts[0][0]) * DEG;
	// ice: pushed down the slope, and a dive down a steep one
	if (m->ice)
		m->xspeed += fmaxf(fminf(sinf(ground / DEG), 0.5f), -0.5f) * 0.3f;
	m->rotation += (ground / 2 - m->rotation) / 2;
	if (fabsf(ground) > 25 && m->ice) {
		// port: not while he holds a Shine ("Star"): the original's CharRotationCode
		// doesn't look, and the dive ended the pose (7-6: hit by a Koopa during it)
		if (m->iceDive && m->action != ACT_STAR)
			m->action = ACT_DIVE;
		m->iceDive = true;
	} else {
		m->iceDive = false;
	}
}

// _root.HitWall: running into a wall too fast squashes Mario against it
static void hitWall(Mario *m)
{
	if (m->action == ACT_HURT2)
		return;
	m->hitWall = true;
	m->action = ACT_HURT2;
	m->facing = m->xspeed > 0 ? -1 : 1;
	m->xspeed = m->yspeed = 0;
}

void marioHitWall(Mario *m)
{
	hitWall(m);
}

void marioFindNozzles(Mario *m)
{
	// ChangeFludd: FluddArray[Playinglevel][n] or SaveFluddH (R, T); level 0's
	// bit is never set (saves of older versions may have it: left aside)
	int level = worldNozzleLevel();
	m->hasHover = (level && game.fluddLevels >> level & 1) || game.saveFludd & 1;
	m->hasRocket = (level && game.rocketLevels >> level & 1) || game.saveFludd & 2;
	m->hasTurbo = (level && game.turboLevels >> level & 1) || game.saveFludd & 4;
}

// _root.ChangeFludd (SHIFT): the next nozzle found. The original goes from none
// to hover, rocket, turbo and back to none; the port (asked for, v1.1) goes as
// the pause menu shows them: none, hover (blue), turbo (grey), rocket (red)
static Fludd nextNozzle(const Mario *m)
{
	static const Fludd order[] = { FLUDD_NONE, FLUDD_HOVER, FLUDD_TURBO, FLUDD_ROCKET };
	bool has[] = { true, m->hasHover, m->hasRocket, m->hasTurbo };
	int i = 0;
	while (order[i] != m->fludd)
		i++;
	do
		i = (i + 1) % 4;
	while (!has[order[i]]);
	return order[i];
}

static void changeFludd(Mario *m)
{
	Fludd f = nextNozzle(m);
	if (f != m->fludd)
		sfxPlay(SFX_FLUDD_SWITCH);
	m->fludd = f;
}

static void land(Mario *m, const MarioInput *in)
{
	m->air = false;
	if (m->yspeed < 16) {
		m->landTime = asRound(m->fallCount / 8.0f) - 2;
		if (in->jump) {
			m->landTime -= 3;
			if ((in->right || in->left) && m->landTime >= 1)
				m->landTime = fmaxf(m->landTime - 2, 1);
		}
		m->landTime -= fminf(fabsf(m->xspeed / 1.5f), 3);
		if (m->yspeed > 3 && m->landTime > 0 && m->action == ACT_NONE) {
			m->landTime = fminf(fmaxf(m->landTime, 1), 3);
			m->action = ACT_LAND;
		}
		if (m->yspeed > 3 && m->landTime < 1 && m->action == ACT_NONE && in->jump) {
			m->landTime = 1;
			m->action = ACT_LAND;
		}
	}
	m->fallCount = 0;
	m->yspeed = fminf(0, m->yspeed);
}

static void step(Mario *m, const MarioInput *in, int repeats)
{
	bool diving = m->action == ACT_DIVE;

	// in the water once a quarter of him is
	if (waterHit(m->x, m->y - m->tall / 4.0f)) {
		if (!m->inWater) {
			if (m->yspeed > 7) {
				m->yspeed *= 0.7f;
				sfxPlay(SFX_SPLASH);
				waterSplash(m->x, m->y); // "Med-Splash"
			}
			m->yspeed *= 0.9f;
		}
		m->inWater = true;
		m->doublejump = 0;
	} else {
		m->inWater = false;
	}

	if (colAny(m->x, m->y))
		land(m, in);
	else
		m->air = true;

	// standing inside the ground: push up
	bool flat = m->squish && (m->yscale < 70 || m->action == ACT_SQUISH);
	while (!flat && (colSolid(m->x, m->y - 3) || (colSemi(m->x, m->y - 3) && m->yspeed >= -3))) {
		m->y--;
		m->xspeed *= diving ? 0.997f : 0.98f;
		m->yspeed = fminf(0, m->yspeed);
	}

	// stick to the ground when going down slopes
	if (m->lockon) {
		while (colSolid(m->x, m->y + 5) && !colSolid(m->x, m->y - 1)) {
			m->y++;
			m->xspeed *= diving ? 0.998f : 0.98f;
			m->frame = 2;
		}
		while (colSemi(m->x, m->y + 5) && !colSemi(m->x, m->y - 1) && m->yspeed >= -3) {
			m->y++;
			m->xspeed *= diving ? 0.998f : 0.98f;
			m->frame = 2;
		}
	}

	// walls
	float mid = m->y - m->tall * m->yscale / 200.0f;
	while (!flat && colSolid(m->x + m->wide - 1, mid))
		m->x--;
	while (!flat && colSolid(m->x - m->wide + 1, mid))
		m->x++;

	for (int side = 1; side >= -1; side -= 2) {
		if (!colSolid(m->x + side * m->wide, mid))
			continue;
		// HitWall: also "Flying", like "Run" (and above 3 on the ground)
		bool running = m->action == ACT_RUN || m->action == ACT_FLY;
		if ((fabsf(m->xspeed) > 11 && (m->action == ACT_NONE || running)) || (running && fabsf(m->xspeed) > 5) ||
		    (m->action == ACT_FLY && fabsf(m->xspeed) > 3 && !m->air)) {
			hitWall(m);
		} else if (side > 0 ? in->right : in->left) {
			// the original uses min on both sides
			m->xspeed = fminf(m->xspeed, -m->xspeed * BOUNCE);
			m->xspeed = groundFriction(m->xspeed, 3, 1);
		} else if (side > 0) {
			m->xspeed = fminf(m->xspeed - 1, -m->xspeed * BOUNCE);
		} else {
			m->xspeed = fmaxf(m->xspeed + 1, -m->xspeed * BOUNCE);
		}
	}

	// ceiling
	if (colSolid(m->x, m->y - m->tall + 1))
		m->yspeed = fmaxf(m->yspeed, -3);
	while ((!m->squish || m->yspeed < -1) && colSolid(m->x, m->y - m->tall * m->yscale / 100) && m->yscale > 0)
		m->y++;

	m->x += m->xspeed / repeats;
	m->y += m->yspeed / repeats;
}

// spin: X, or wiggling left and right (also how Bowser is swung: charClip.speed)
static void wiggle(Mario *m, const MarioInput *in)
{
	if (--m->spinAttackCount <= 0) {
		m->spinAttackCount = 0;
		m->spinDir = 0;
		m->spinAttackCounter = 0;
	}
	if (in->right && !in->left) {
		if (m->spinDir != 1 && (m->spinAttackCounter < 1 || m->spinAttackCount > 0)) {
			m->spinAttackCounter++;
			m->spinAttackCount = 15 - m->spinAttackCounter * 3;
		}
		m->spinDir = 1;
	}
	if (in->left && !in->right) {
		if (m->spinDir != -1 && (m->spinAttackCounter < 1 || m->spinAttackCount > 0)) {
			m->spinAttackCounter++;
			m->spinAttackCount = 11 - m->spinAttackCounter;
		}
		m->spinDir = -1;
	}
	if ((in->spin || m->spinAttackCounter >= 4) && m->action == ACT_NONE && m->yspeed > -3) {
		m->action = ACT_SPIN;
		m->spinAttackCount = m->spinDir = m->spinAttackCounter = 0;
	}
	if (m->spinAttackCounter >= 3 && (m->action == ACT_SPIN || m->action == ACT_SLING || m->action == ACT_DIVESPIN)) {
		m->spinSpeed = m->spinSpeed * 0.8f + 15;
		m->spinAttackCount = m->spinDir = m->spinAttackCounter = 0;
	}
}

static void engine(Mario *m, const MarioInput *in)
{
	m->lockon = m->yspeed > -3;

	// change nozzles on a fresh press, but not in the middle of a move
	bool change = false;
	if (!in->switchFludd)
		m->canChangeFludd = true;
	if (in->switchFludd && m->canChangeFludd) {
		change = true;
		m->canChangeFludd = false;
	}
	if (m->action == ACT_NONE && change && game.canSwitchFludd)
		changeFludd(m);

	if (!m->lastJump && in->jump)
		m->jumpPress = 7;
	else
		m->jumpPress--;
	m->lastJump = in->jump;

	if (m->air) {
		if (m->inWater) {
			// a third of the gravity, once his middle is under the surface
			// (half of it with the metal cap: he sinks)
			if (waterHit(m->x, m->y - m->tall / 2.0f))
				m->yspeed += game.metal && m->action != ACT_STAR ? GRAVITY / 2 : GRAVITY / 3;
			m->yspeed = groundFriction(m->yspeed, 0.05f, 1.01f);
		} else {
			m->yspeed += GRAVITY;
			// the wing cap slows the fall
			if (game.powerTimer && game.wingCap && m->yspeed > 3)
				m->yspeed -= GRAVITY / 6;
			if (m->yspeed > 0) {
				if (m->action == ACT_NONE && m->yspeed > 7) {
					m->fallCount++;
					if (hovering(m, in))
						m->fallCount = 0;
				} else
					m->fallCount = (int)asRound(m->fallCount / 2.0f);
				m->yspeed = groundFriction(m->yspeed, GRAVITY / 5, 1.05f);
			} else {
				m->fallCount = 0;
			}
		}
		m->yspeed = groundFriction(m->yspeed, 0, 1.001f);
		m->xspeed = groundFriction(m->xspeed, 0, 1.001f);

		if (m->action == ACT_NONE) {
			if (!m->inWater)
				m->frame = m->yspeed > 2 ? 4 : 3;
			if (!in->down && !in->pound)
				m->diveWait -= 3;
			m->diveWait -= 1;
			// no ground pound or dive under water, but with the metal cap
			if (in->pound && (!m->inWater || game.metal) && m->diveWait <= 0 && !colSolid(m->x, m->y + 5) && !colSemi(m->x, m->y + 5)) {
				m->xspeed = m->yspeed = 0;
				m->action = ACT_GROUND;
			}
			if (in->down && (!m->inWater || game.metal) && m->diveWait <= 0)
				startDive(m);
			// hovering also tilts Mario and steers twice as hard
			if (in->right) {
				m->xspeed -= fminf((m->xspeed - AIR_WALK_SPEED) / (AIR_MAX_WALK_SPEED / 3), 0);
				m->facing = -1;
				if (hovering(m, in)) {
					m->rotation += 5;
					m->xspeed -= fminf((m->xspeed - AIR_WALK_SPEED) / AIR_MAX_WALK_SPEED, 0);
				}
			}
			if (in->left) {
				m->xspeed -= fmaxf((m->xspeed + AIR_WALK_SPEED) / (AIR_MAX_WALK_SPEED / 3), 0);
				m->facing = 1;
				if (hovering(m, in)) {
					m->rotation -= 5;
					m->xspeed -= fmaxf((m->xspeed + AIR_WALK_SPEED) / AIR_MAX_WALK_SPEED, 0);
				}
			}
		}
		// jumping out of the water: the feet in it, a bit above them not
		if (in->jump && !waterHit(m->x, m->y - 12) && waterHit(m->x, m->y + 5) && m->yspeed < 1 && m->yspeed > -5 && controll) {
			m->lockon = false;
			m->yspeed *= 0.7f;
			m->yspeed -= JUMP_SPEED / 1.5f;
			sfxPlay(SFX_SPLASH);
			waterSplash(m->x, m->y); // "Med-Splash"
			m->frame = 3;
		}
		m->runCount = 0;
		m->runTap = TAP_NONE;
	} else {
		if (--m->doublejumpCount <= 0) {
			m->doublejumpCount = 0;
			m->doublejump = 0;
		}
		if (m->frame == 3 || m->frame == 4)
			m->frame = 1;
		m->ice = colIce(m->x, m->y + 3);
		m->puddle = colPuddle(m->x, m->y + 3);
		m->yspeed = fminf(0, m->yspeed);
		// half the friction while stunned; much less on ice, less on a puddle
		float k = m->stunTime == 0 ? 1 : 0.5f;
		bool dive = m->action == ACT_DIVE;
		if (!m->ice && !m->puddle && !dive)
			m->xspeed = groundFriction(m->xspeed, 0.3f * k, 1 + 0.15f * k);
		if (dive && !m->ice && !m->puddle)
			m->xspeed = groundFriction(m->xspeed, 0.2f * k, 1 + 0.05f * k);
		if (dive && !m->ice && m->puddle && m->stunTime == 0)
			m->xspeed = groundFriction(m->xspeed, 0.1f, 1.015f);
		if (!dive && m->puddle)
			m->xspeed = groundFriction(m->xspeed, 0.15f * k, 1 + 0.07f * k);
		if (dive && m->ice)
			m->xspeed = groundFriction(m->xspeed, 0.04f * k, 1 + 0.007f * k);
		if (!dive && m->ice)
			m->xspeed = groundFriction(m->xspeed, 0.05f * k, 1 + 0.01f * k);
		if (m->puddle)
			m->water = fminf(m->water + 250, TOTAL_WATER); // _root.WaterAmount += 250
		m->power = TOTAL_POWER;

		// tapping a direction twice starts running
		if (--m->runCount <= 0) {
			m->runCount = 0;
			m->runTap = TAP_NONE;
		}
		if (m->action == ACT_NONE && m->spinAttackCounter <= 1) {
			if (m->runTap == TAP_NONE) {
				if (in->right) { m->runCount = 9; m->runTap = TAP_R; }
				if (in->left)  { m->runCount = 9; m->runTap = TAP_L; }
			} else {
				if (!in->right && m->runTap == TAP_R) m->runTap = TAP_RIGHT;
				if (!in->left && m->runTap == TAP_L)  m->runTap = TAP_LEFT;
				if ((in->right && m->runTap == TAP_RIGHT) || (in->left && m->runTap == TAP_LEFT))
					m->action = ACT_RUN;
			}
		}

		if (m->action == ACT_NONE) {
			float walk = m->ice ? WALK_SPEED / ICE_ACCEL : m->puddle ? WALK_SPEED / PUDDLE_ACCEL : WALK_SPEED;
			if (in->right) {
				m->frame = 2;
				m->xspeed += walk;
				m->facing = -1;
			}
			if (in->left) {
				m->frame = 2;
				m->xspeed -= walk;
				m->facing = 1;
			}
			if (in->down)
				m->action = ACT_DIVE;
		}
		// the original compares against "Land" here, so any action resets the combo
		if (m->action != ACT_NONE)
			m->doublejump = 0;

		// Metal Underwater Jump
		if (m->action == ACT_NONE && game.metal && in->jump && m->jumpPress > 0 && controll && !m->squish &&
		    m->yspeed >= -3 && m->inWater) {
			m->frame = 3;
			m->lockon = false;
			m->yspeed = fminf(-JUMP_SPEED * 1.25f, m->yspeed);
		}
		if (m->action == ACT_NONE && in->jump && m->jumpPress > 0 && !m->squish && m->yspeed >= -3 && !m->inWater) {
			m->lockon = false;
			if (m->doublejump == 0) {
				m->yspeed = fminf(-JUMP_SPEED, m->yspeed);
				m->doublejumpCount = 9;
				sfxPlay(rand() % 2 ? SFX_JUMP1 : SFX_JUMP1B);
			} else if (m->doublejump == 1) {
				m->yspeed = fminf(-JUMP_SPEED - 2.5f, m->yspeed);
				m->doublejumpCount = 9;
				sfxPlay(SFX_JUMP2);
			} else if (fabsf(m->xspeed) > 3) {
				sfxPlay(SFX_JUMP3);
				m->action = ACT_FRONTFLIP;
				m->yspeed = fminf(-JUMP_SPEED - 5, m->yspeed);
				if (m->facing < 0)
					m->xspeed -= (m->xspeed - 15) / 5;
				else
					m->xspeed -= (m->xspeed + 15) / 5;
				m->doublejumpCount = 0;
				m->doublejump = -1;
			}
			if (m->doublejump >= 3)
				m->doublejump = 0;
			m->doublejump++;
			m->frame = 3;
		}
	}

	wiggle(m, in);

	// swimming: "swim1" floating, "swim2" for a while after each stroke
	if (m->inWater && m->air && !game.metal) {
		m->fallCount = 0;
		m->frame = 5;
	}
	if (m->inWater && m->air && game.metal) // he doesn't swim: jumping or falling
		m->frame = m->yspeed < 0 ? 3 : 4;
	if (m->swimUp && m->action == ACT_NONE && !game.metal && controll) {
		m->swimUpCount++;
		m->frame = 6;
		if (!in->jump && m->swimUpCount > 5)
			m->swimUp = false;
	}
	if (m->action == ACT_NONE && controll && !game.playpause) {
		if (in->jump && (m->air || m->inWater)) {
			m->yspeed -= RISE_SPEED;
			if (m->inWater) {
				m->yspeed += RISE_SPEED;
				if (m->swimUp)
					m->yspeed -= RISE_SPEED * 2;
				if (!m->swimUp && !game.metal) {
					// a stroke
					sfxPlay(SFX_SWIM);
					m->swimUpCount = 0;
					m->yspeed -= in->down ? 4 : 6;
					if (in->right)
						m->xspeed += 2;
					// to the left, the original changes "xpseed" (a typo): nothing
				}
				m->swimUp = true;
			}
		}
		if (in->down) {
			m->yspeed += RISE_SPEED;
			if (m->inWater)
				m->yspeed += RISE_SPEED * 2;
		}
		if (hovering(m, in)) {
			m->lockon = false;
			m->yspeed *= 0.8f;
			m->yspeed -= ((HOVER_SPEED * 10 - m->yspeed) / 10) * (m->power / 175 + 0.75f);
			m->water -= 7;
			m->power -= 1.5f;
			m->xspeed = groundFriction(m->xspeed, 0.05f, 1.03f);
		}
		turboUpdate(m, in);
	}

	if ((m->frame == 5 || m->frame == 6) && !m->inWater)
		m->frame = m->air ? 4 : 1;
	// air: one point lost every 2.5 seconds with the head under water, one back
	// every 8 ticks out of it (_root.WaterHP)
	if (m->action != ACT_STAR && waterHit(m->x, m->y)) {
		if (waterHit(m->x, m->y - m->tall) && !game.playpause) {
			if (++m->underWaterCount > WATER_DROWN_SPEED && !game.metal) {
				waterBubble(m->x, m->y - m->tall * 0.75f); // "WaterBubble"
				sfxPlay(SFX_DRAIN);
				game.waterHP--;
				if (game.waterHP <= 0 && m->action != ACT_DROWN)
					m->action = ACT_DROWN;
				if (game.waterHP < 0)
					game.waterHP = 0;
				m->underWaterCount = 0;
			}
		} else if (!game.playpause && ++m->aboveWaterCount > WATER_HEAL_SPEED) {
			m->aboveWaterCount = 0;
			if (game.waterHP < MAX_HP)
				game.waterHP++;
		}
	}
	if (m->inWater) {
		// FLUDD fills up, and the water slows Mario down
		m->water = fminf(m->water + 500, TOTAL_WATER);
		m->power = fminf(m->power + 3, TOTAL_POWER);
		m->yspeed = groundFriction(m->yspeed, 0.05f, 1.1f);
		m->xspeed = groundFriction(m->xspeed, 0.05f, 1.05f);
	} else {
		m->underWaterCount = 0;
		if (++m->aboveWaterCount > WATER_HEAL_SPEED) {
			m->aboveWaterCount = 0;
			if (game.waterHP < MAX_HP)
				game.waterHP++;
		}
	}

	// the nozzle pushes along the dive or the spinning frontflip
	if ((m->action == ACT_DIVE || m->action == ACT_FRONTFLIP) && hovering(m, in)) {
		float r = m->fluddRot / DEG;
		m->water -= 7;
		m->power -= 1.5f;
		m->yspeed *= 0.98f;
		m->xspeed *= 0.97f;
		if (m->air) {
			m->yspeed -= sinf(r) * HOVER_SPEED;
			m->xspeed -= m->facing * cosf(r) * HOVER_SPEED / 2;
		} else {
			m->xspeed -= m->facing * cosf(r) * HOVER_SPEED;
		}
	}
	if ((m->action == ACT_DIVE || m->action == ACT_FRONTFLIP) && nozzleOn(m, in, FLUDD_TURBO)) {
		float r = (m->fluddRot - 90) / DEG;
		m->water -= 10;
		m->yspeed -= sinf(r) / 2;
		m->xspeed -= m->facing * cosf(r) / 2;
	}
	rocketUpdate(m, in);
	if (game.playpause && m->inWater)
		m->yspeed = 0;
	if (!in->fludd && m->fludd != FLUDD_HOVER)
		m->power += 1;

	// Lava Code: Char's point in the room's "Lava" layer
	if (colLava(m->x, m->y) && game.hp >= 0 && !m->dead && m->action != ACT_DROWN && m->action != ACT_WARP &&
	    m->action != ACT_PIPE && m->action != ACT_SQUISH && !game.metal && !game.invincible && !game.playpause &&
	    m->yspeed > -3) {
		m->blink = 0;
		marioHit(m, 3, 20, 0, 0, 20, HIT_QUIET, false);
		// with no HP left the next frame makes him faint (CharHP <= 0: "Faint"); here
		// the hurt clip marioHit started does it
		if (game.hp > 0) {
			m->yspeed = fminf(-16, m->yspeed);
			m->action = ACT_LAVA;
		}
		for (int i = 0; i < 500 && colLava(m->x, m->y + 1); i++)
			m->y--;
	}

	// Squish Code: on the ground with his head in it too (a block coming down),
	// he shrinks until his head is out; under 70% he loses 2 HP and is flattened.
	// Both points in Platforms: on a BPlatforms ground (7-1's carpets) the
	// ceiling pushes him down through it instead
	if (colSolid(m->x, m->y - m->tall) && colSolid(m->x, m->y) && !m->air && !m->dead &&
	    m->action != ACT_DROWN && !game.playpause) {
		// (the original has no floor here; Flash would hang where there is no gap)
		while (colSolid(m->x, m->y - m->tall * m->yscale / 100) && m->yscale > -100)
			m->yscale--;
		if (m->yscale < 70 && game.hp >= 1 && m->action != ACT_SQUISH) {
			game.hp -= 2;
			game.hpCoinCount = 0;
			m->xspeed = m->yspeed = 0;
			m->action = ACT_SQUISH;
			m->clipFrame = 0;
			m->squishCount = 0;
			sfxPlay(SFX_SQUISH); // the clip's frame 1
		}
		if (m->action == ACT_SQUISH)
			m->yscale = 100;
		m->squish = true;
	} else if (!colSolid(m->x, m->y - m->tall)) {
		m->squish = false;
		m->yscale = fminf(m->yscale + 5, 100);
	}

	int repeats = (int)ceilf((fabsf(m->yspeed) + fabsf(m->xspeed)) / 5);
	if (repeats > 50) repeats = 50;
	if (repeats < 1) repeats = 1;
	for (int i = 0; i < repeats; i++)
		step(m, in, repeats);

	// a Sling Star sets Char._rotation itself
	if (!m->air)
		rotationCode(m);
	else if (m->action != ACT_SLING)
		m->rotation = groundFriction(m->rotation, 3, 1.3f);
	if (m->action != ACT_SLING)
		m->rotation = fmaxf(fminf(m->rotation, 30), -30);
}

// ---- animation clips ----

static void diveProbe(Mario *m, float *px, float *py)
{
	while (!colAny(*px, *py) && (colSolid(*px, *py + 25) || colSemi(*px, *py + 15))) {
		*py += 0.5f;
		if (++m->diveCount > 50)
			break;
	}
	while (colAny(*px, *py)) {
		*py -= 0.5f;
		if (++m->diveCount > 50)
			break;
	}
}

static void diveClip(Mario *m, const MarioInput *in)
{
	float rot2 = 0;
	if (m->air)
		rot2 = -atan2f(m->yspeed, -m->xspeed) * DEG + 10;
	if (m->facing < 0)
		rot2 = -atan2f(m->yspeed, m->xspeed) * DEG - 10;

	if (!colSolid(m->x, m->y + 5) && !colSemi(m->x, m->y + 3)) {
		if (m->diveAir == 0) {
			m->diveAir = 1;
			if (m->groundRot < 0)
				m->yspeed -= sinf(m->groundRot) * m->xspeed * 0.75f; // degrees fed to sin, as in the original
			m->rotation = m->diveRotation = m->groundRot * m->facing;
		}
		if (m->diveRotSet && m->diveRot > 0) {
			m->diveRot = rot2;
			if (m->diveRot < -90)
				m->diveRotation -= 360;
		} else {
			m->diveRot = rot2;
			if (m->diveRot > 90)
				m->diveRotation += 360;
		}
		m->diveRotSet = true;
		m->diveRotSpeed = (m->diveRot - m->diveRotation) / 10;
		if (m->diveRotation > 520)
			m->diveRotation -= 360;
		if (m->diveRotation < -520)
			m->diveRotation += 360;
		m->diveRotSpeed = groundFriction(m->diveRotSpeed, 0.1f, 1.15f);
		m->diveRotSpeed = fmaxf(fminf(m->diveRotSpeed, 15), -15);
		m->diveRotation += m->diveRotSpeed;
		m->rotation = m->diveRotation;
		m->diveAir = 1;
	} else {
		if (m->diveAir != 0) {
			m->diveRotation = m->rotation = 0;
			m->diveAir = 0;
		}
		const float distance = 5;
		m->diveRotation = m->rotation * m->facing;
		float r = m->diveRotation / DEG;
		float fx = m->x - cosf(r) * distance, fy = m->y - sinf(r) * distance;
		float bx = m->x + cosf(r) * distance, by = m->y - sinf(r) * distance;
		diveProbe(m, &fx, &fy);
		diveProbe(m, &bx, &by);
		m->diveRotation = atan2f(by - fy, bx - fx) * DEG;
		m->groundRot = m->diveRotation;
		m->rotation = m->diveRotation * m->facing * 0.9f;
		m->xspeed += fmaxf(fminf(sinf(m->diveRotation / DEG), 1), -1);
	}
	m->fluddRot = m->rotation;

	airControl(m, in, 8);

	if (in->jump && !m->air && fabsf(m->xspeed) < 5 && ((m->facing > 0 && in->right) || (m->facing < 0 && in->left))) {
		m->action = ACT_BACKFLIP;
		m->xspeed *= 0.75f;
		if (m->facing < 0)
			m->xspeed -= (m->xspeed + 30) / 5;
		else
			m->xspeed -= (m->xspeed - 30) / 5;
		m->yspeed = fminf(-JUMP_SPEED - 2, m->yspeed);
	}
	// no dive flip while Down is held: on the keyboard of the original, the
	// direction stays held with Down through a dive (no flip); on the Circle
	// Pad, pushing down lets go of the direction, which allowed one
	if (m->clipFrame >= 2 && in->jump && !m->air && fabsf(m->xspeed) > 3 && fabsf(m->diveRotation) < 25 &&
	    !in->down && ((m->facing > 0 && !in->right) || (m->facing < 0 && !in->left)) &&
	    !(fabsf(m->diveRotation) > 15 && m->ice)) {
		m->action = ACT_DIVEFLIP;
		if (m->facing < 0)
			m->xspeed -= (m->xspeed - 15) / 5;
		else
			m->xspeed -= (m->xspeed + 15) / 5;
		m->yspeed = fminf(-JUMP_SPEED / 1.5f, m->yspeed);
	}
	// get back up
	if (fabsf(m->diveRotation) <= 15) {
		if (in->jump && !m->air && fabsf(m->xspeed) < 3)
			m->clipPlaying = true;
		if (!m->air && fabsf(m->xspeed) < 1 && !in->down)
			m->clipPlaying = true;
	}
	if (m->inWater && m->air)
		m->clipPlaying = true;
	m->diveCount++;
	// with the wing cap, a fast dive that still goes up (the cannon's shot)
	// becomes a flight after 20 ticks
	if (m->diveCount == 3 && m->air && fabsf(m->yspeed) + fabsf(m->xspeed) > 7 && m->yspeed < 0 &&
	    !m->inWater && game.wingCap)
		m->diveFlying = true;
	if (m->diveCount > 20 && m->air && m->diveFlying && game.wingCap)
		m->action = ACT_FLY;
}

static void spinClip(Mario *m, const MarioInput *in)
{
	m->spinFrame += (int)fminf(asRound(fmaxf(m->spinSpeed, 5)), 10);
	while (m->spinFrame >= 41)
		m->spinFrame -= 40;
	m->clipFrame = (m->spinSpeed > 10 ? m->spinFrame : m->spinFrame + 40) - 1;
	if (m->clipFrame > 78) // gotoAndStop past the end stays on the last frame
		m->clipFrame = 78;

	if (in->down && !m->inWater && m->air) {
		m->spinSpeed = fmaxf(10, m->spinSpeed + 1);
		m->yspeed += sqrtf((m->spinSpeed + 1) / 50) / 5;
	}
	if (m->spinSpeed > 7)
		m->spinSpeed = groundFriction(m->spinSpeed, 0.5f, 1.1f);
	else
		m->spinSpeed = groundFriction(m->spinSpeed, 0.1f, 1.03f);
	if (m->inWater)
		m->spinSpeed = groundFriction(m->spinSpeed, 0.3f, 1.1f);
	m->spinSpeed = fmaxf(m->spinSpeed, 1);

	if ((m->spinSpeed <= 5 && !m->air) || (m->spinSpeed <= 3 && m->air))
		m->action = ACT_NONE;

	if (m->air) {
		if (!in->down) {
			if (m->spinSpeed > 7)
				m->yspeed = groundFriction(m->yspeed, 0.3f, 1.05f);
			else
				m->yspeed = groundFriction(m->yspeed, 0.1f, 1.03f);
			m->yspeed -= sqrtf((m->spinSpeed + 1) / 30) / 3;
		}
		// spinning lifts him up in the water
		if (m->inWater)
			m->yspeed -= sqrtf((m->spinSpeed + 1) / 20) / 2;
	}
	airControl(m, in, 1.5f);
}

static void runClip(Mario *m, const MarioInput *in)
{
	// the first 6 frames are the dash start, the running loop takes over after that
	if (m->clipFrame < 6) {
		if (++m->clipFrame == 6)
			m->runFrame = 1;
		return;
	}

	if (!m->air) {
		if (in->right && m->facing < 0)
			m->xspeed += WALK_SPEED * 1.5f;
		if (in->left && m->facing > 0)
			m->xspeed -= WALK_SPEED * 1.5f;
		if ((in->right && m->facing > 0) || (in->left && m->facing < 0) || (!in->right && m->facing < 0) ||
		    (!in->left && m->facing > 0) || in->jump || in->down)
			m->action = ACT_NONE;
	}
	float old = m->runFrame;
	if (m->air) {
		m->runFrame += asRound(m->xspeed / m->runCount2) - 1.5f * m->facing;
		m->runCount2 += 0.2f;
		if (m->runCount2 > 3)
			m->action = ACT_NONE;
	} else {
		m->runFrame += asRound(m->xspeed * 0.7f) - 1.5f * m->facing;
		m->runCount2 = 1;
	}
	// "Mario Running" plays _root.StepSound on its frames 11 and 51, like the walk
	float f1 = m->runFrame;
	if ((f1 > 10 && f1 <= 20 && !(old > 10 && old <= 20)) || (f1 > 50 && f1 <= 60 && !(old > 50 && old <= 60)))
		sfxPlay(stepsSound(m)); // _root.StepSound (steps.c)
	if (m->runFrame >= 80)
		m->runFrame = 1;
	if (m->runFrame <= 0)
		m->runFrame = 80;
	int f = (int)asRound(m->runFrame) + 6;
	m->clipFrame = f < 6 ? 6 : f > 86 ? 86 : f;
}

// gotoAndPlay inside the ground pound clip: jump and run the frame's own script
static void groundEnterFrame(Mario *m)
{
	if (m->clipFrame == 12)
		m->yspeed = 8;
	if (m->clipFrame == 26)
		m->clipPlaying = false;
	if (m->clipFrame == 42)
		m->action = ACT_NONE;
}

static void groundClip(Mario *m, const MarioInput *in)
{
	int f = m->clipFrame;
	bool jumped = false;

	if (f < 12) {
		m->yspeed = -GRAVITY;
		m->xspeed = 0;
	} else if (f <= 26) {
		m->yspeed += GRAVITY / 2;
		if (m->yspeed < 3)
			m->yspeed += GRAVITY / 2;
		m->xspeed *= 0.95f;
		if (in->right)
			m->xspeed -= fminf((m->xspeed - AIR_WALK_SPEED) / AIR_MAX_WALK_SPEED, 0);
		if (in->left)
			m->xspeed -= fmaxf((m->xspeed + AIR_WALK_SPEED) / AIR_MAX_WALK_SPEED, 0);
		if (m->inWater || m->yspeed < 1) {
			m->clipFrame = 35;
			jumped = true;
		}
		if (!m->air) {
			m->clipFrame = 27;
			jumped = true;
		}
		if (jumped)
			m->clipPlaying = true;
	} else if (f < 35) {
		m->xspeed *= 0.8f;
	}

	if (jumped) {
		groundEnterFrame(m);
	} else if (m->clipPlaying) {
		// no stop() on the last frame: when Mario pounds again on the next
		// frame (attack is true again before charClip changes frame), the
		// clip keeps playing and loops back to its first frame
		m->clipFrame = m->clipFrame < 42 ? m->clipFrame + 1 : 0;
		groundEnterFrame(m);
	}
}

static void flipClip(Mario *m, const MarioInput *in, int last, int checksFrom)
{
	// "Luigi (none) frontflip" floats: yspeed -= gravity/5 on its first two frames,
	// then (gravity/5)/count with count from 1, + 0.1 a frame
	if (game.luigi && m->action == ACT_FRONTFLIP && m->shownFludd == FLUDD_NONE)
		m->yspeed -= m->clipFrame < 2 ? GRAVITY / 5 : GRAVITY / 5 / (1 + 0.1f * (m->clipFrame - 2));
	// _root.DiveRot = frame._rotation+90;
	if (m->shownAction == ACT_FRONTFLIP && m->shownFludd != FLUDD_NONE)
		m->fluddRot = (game.luigi ? luigi_rot_h_frontflip : mario_rot_h_frontflip)[m->clipFrame] + 90;
	if (m->clipFrame >= checksFrom) {
		if (in->down && !m->inWater) {
			m->doublejump = 0;
			startDive(m);
		}
		if (!m->air && m->yspeed > -3)
			m->action = ACT_NONE;
		if (in->pound && !m->inWater) {
			m->action = ACT_GROUND;
			m->xspeed = m->yspeed = 0;
		}
	}
	if (m->clipFrame >= (m->action == ACT_FRONTFLIP ? 2 : 3))
		airControl(m, in, 1.5f);

	if (m->clipFrame < last && ++m->clipFrame == last && (m->action == ACT_FRONTFLIP || m->action == ACT_BACKFLIP))
		m->action = ACT_NONE;
}

// the hurt clips stop until Mario lands; out of HP in the lava, the Lava Code
// keeps lifting him to its top, so he never would: the lava under him counts
// as the ground, and he faints there (the life is lost)
static bool airborne(const Mario *m)
{
	return m->air && !(game.hp <= 0 && colLava(m->x, m->y + 1));
}

// "Mario Hurt 2": stuck to the wall, bounced off, lying down until Mario lands,
// then getting up once a button is pressed. Knocked down by an explosion, it
// starts at "afterwall". Without HP left, Mario faints instead of getting up.
static void hurt2Clip(Mario *m, const MarioInput *in)
{
	int f = m->clipFrame;

	// hitwall: onEnterFrame holds him against the wall until frame 10
	// (xspeed = 0; yspeed = -_root.gravity)
	if (m->hitWall && f < 10) {
		m->xspeed = 0;
		m->yspeed = -GRAVITY;
	}
	if (f == 14 && airborne(m) && !m->inWater)
		return; // stop() until the ground (or the water) is reached
	if (f == 22) {
		if (game.hp <= 0) {
			m->clipFrame = 32; // gotoAndPlay("end")
			return;
		}
		// stop(); waits for KeyUP, KeyRIGHT, KeyLEFT, KeyDOWN or KeySPACE
		if (!(in->jump || in->right || in->left || in->down || in->fludd))
			return;
	}
	if (f >= 80)
		return;
	m->clipFrame = ++f;
	if (f == 40)
		sfxPlay(SFX_MOAN); // "Mario - Mamamiamoan"
	if (f == 1 && !m->hitWall) {
		m->clipFrame = 12; // gotoAndPlay("afterwall")
	}
	if (f == 10) {
		m->hitWall = false;
		// tellTarget (_root.Course.Char) { yspeed = -4; xspeed = _xscale>0 ? 5 : -5; }
		m->yspeed = -4;
		m->xspeed = m->facing > 0 ? 5 : -5;
	}
	if (f == 31)
		m->action = ACT_NONE;
	if (f == 80)
		m->dead = true;
}

// "Mario Hurt 3": knocked down backwards, the same way as above
static void hurt3Clip(Mario *m, const MarioInput *in)
{
	int f = m->clipFrame;

	if (f == 3 && airborne(m) && !m->inWater)
		return;
	if (f == 15) {
		if (game.hp <= 0) {
			m->clipFrame = 23; // gotoAndPlay("end")
			return;
		}
		if (!(in->jump || in->right || in->left || in->down || in->fludd))
			return;
	}
	if (f >= 69)
		return;
	m->clipFrame = ++f;
	if (f == 29)
		sfxPlay(SFX_MOAN); // "Mario - Mamamiamoan"
	if (f == 22)
		m->action = ACT_NONE;
	if (f == 69)
		m->dead = true;
}

// "Mario hurt - 1": the knockback is given on frame 4, and control comes back
// on frame 9. Without HP left, Mario falls instead ("falling"), lands, and the
// clip ends with _root.LifeLost().
static void hurt1Clip(Mario *m)
{
	int f = m->clipFrame;

	if (f == 53 && airborne(m))
		return; // stop() until the ground is reached
	if (f >= 106)
		return;
	if (f >= 9 && f < 53 && !airborne(m)) {
		m->clipFrame = 54; // gotoAndPlay("land")
		return;
	}
	m->clipFrame = ++f;
	if (f == 66)
		sfxPlay(SFX_MOAN); // "Mario - Mamamiamoan"
	if (f == 3) {
		if (game.hp > 0) {
			m->yspeed += m->setYspeed;
			m->xspeed += m->setXspeed;
		} else {
			m->yspeed += m->setYspeed - 3;
			m->xspeed += m->setXspeed * 0.8f;
			m->clipFrame = 9; // gotoAndPlay("falling")
		}
	}
	if (f == 8 && game.hp > 0)
		m->action = ACT_NONE;
	if (f == 106)
		m->dead = true;
}

// "Mario Enemy Jump Animation", while the enemy's clip holds Mario on top of it.
// landTime is 1 when jump was held on the bounce, 2 when it was pressed during it.
static void ejumpClip(Mario *m)
{
	int f = m->clipFrame;

	if (f < 8 && m->landTime == 2) {
		m->clipFrame = 11; // gotoAndPlay("midjump")
		return;
	}
	if (f >= 20)
		return;
	m->clipFrame = ++f;
	if (f == 10)
		m->clipFrame = 13; // gotoAndPlay("aftermid")
	if (f == 7 || f == 20)
		m->action = ACT_NONE;
}

static bool fainting(const Mario *m)
{
	return m->dead || m->action == ACT_DROWN || m->action == ACT_FAINT ||
	       (game.hp <= 0 && (m->action == ACT_HURT1 || m->action == ACT_HURT2 || m->action == ACT_HURT3));
}

bool marioHit(Mario *m, int damage, int blink, float vy, float vx, int stun, int noise, bool knockDown)
{
	// _root.Invisible: the vanish cap; nothing hurts him while the game holds
	// still (_root.playpause: a Shine appearing, a message...). Port: nor just
	// after a Shine appeared (game.hitGrace): the enemies go on walking while it
	// appears, as in the original, and one standing on Mario hurt him right away
	if (m->blink > 0 || game.hitGrace > 0 || game.invisible || game.invincible || game.hp < 1 || fainting(m) || game.playpause || m->action == ACT_SIGN ||
	    m->action == ACT_TALK || m->action == ACT_STAR || m->action == ACT_CINEMA)
		return false;
	m->action = ACT_NONE; // attack = false
	m->blink = blink;
	game.hp -= damage;
	game.hpCoinCount = 0;
	if (damage > 0) {
		m->yspeed *= 0.5f;
		m->xspeed *= 0.5f;
		m->diveWait = 7;
		if (knockDown) {
			m->yspeed += vy;
			m->xspeed += vx;
			m->hitWall = false;
			m->action = m->xspeed * m->facing < 0 ? ACT_HURT3 : ACT_HURT2;
		} else {
			m->action = ACT_HURT1;
			m->setYspeed = vy;
			m->setXspeed = vx;
		}
	} else {
		m->yspeed += vy;
		m->xspeed += vx;
	}
	if (stun > 0)
		m->stunTime = stun;
	if (damage > 0 && game.hp <= 0)
		sfxPlay(SFX_OHHHH);
	else if (noise == HIT_VOICE && game.hp > 0)
		sfxPlay(rand() % 2 ? SFX_DOH : SFX_UH);
	else if (noise >= 0 && game.hp > 0)
		sfxPlay((Sfx)noise);
	return true;
}

float marioBlackout(const Mario *m)
{
	// the frame each hurt clip calls _root.Blackout(), 12 frames before LifeLost
	int start = m->shownAction == ACT_HURT1 ? 94 : m->shownAction == ACT_HURT2 ? 68 :
	            m->shownAction == ACT_HURT3 ? 57 : m->shownAction == ACT_DROWN ? 75 :
	            m->shownAction == ACT_FAINT ? (game.luigi ? 95 : 47) : -1;
	if (start < 0 || m->clipFrame < start)
		return 0;
	return fminf((m->clipFrame - start) / 12.0f, 1);
}

// last frame of the dive clip, where it sets attack to false
static int diveEnd(const Mario *m)
{
	return m->shownFludd != FLUDD_NONE && !game.luigi ? 7 : 9; // "Luigi (Hover) Diving": 9
}

// Runs the clip that was already on screen, like its onEnterFrame in Flash
// "Mario (None) Walk": count++ while |xspeed| < 1, else count = 0; from 92 (or
// while count is still NaN) it shows "Idle", or "Idle2" on 3 HP or less, whose
// clip starts over each time the walk clip goes there. Mario with FLUDD has none.
static void idleClipCode(Mario *m)
{
	if (fabsf(m->xspeed) < 1) {
		if (!m->stillNaN)
			m->stillCount++;
	} else {
		m->stillCount = 0;
		m->stillNaN = false;
	}
	int clip = -1;
	if (m->shownFludd == FLUDD_NONE && (m->stillNaN || m->stillCount >= 92))
		clip = game.hp <= 3 ? 1 : 0;
	if (clip != m->idleClip) {
		m->idleClip = clip;
		m->idleFrame = 0;
	} else if (clip >= 0) {
		m->idleFrame++;
	}
	if (clip == 1) {
		m->idleFrame %= game.luigi ? LIDLE_TIRED_FRAMES : IDLE_TIRED_FRAMES;
	} else if (clip == 0 && game.luigi) {
		// "Luigi Idle Animation": no voices, "Sleep" on its last frame
		if (m->idleFrame == LIDLE_IDLE_FRAMES - 1) {
			m->action = ACT_SLEEP;
			m->idleClip = -1;
		}
	} else if (clip == 0) {
		switch (m->idleFrame) {
		case 384: sfxPlay(SFX_LETSGO); break;
		case 527: sfxPlay(SFX_MMMM); break;
		case 634: sfxPlay(SFX_HMM); break;
		case 832: sfxPlay(SFX_IMTIRED); break;
		case 907: sfxPlay(SFX_YAWN); break;
		case IDLE_IDLE_FRAMES - 1:
			m->action = ACT_SLEEP; // attackFrame = "Sleep"
			m->idleClip = -1;
			break;
		}
	}
}

// "Mario Sleep": falls asleep (frames 1-11), snores, and wakes up (to frame 31)
// once a key is pressed
static void sleepClip(Mario *m, const MarioInput *in)
{
	if (m->clipFrame < 10) {
		m->clipFrame++;
		return;
	}
	if (m->clipFrame == 10) {
		if (++m->sleepCount == 32)
			sfxPlay(SFX_SNORE1);
		if (m->sleepCount >= 32 * 1.7f) {
			sfxPlay(SFX_SNORE2);
			m->sleepCount = 0;
		}
		if (in->jump || in->left || in->right || in->down || in->fludd)
			m->clipFrame++;
		return;
	}
	int last = (game.luigi ? LIDLE_SLEEP_FRAMES : IDLE_SLEEP_FRAMES) - 1; // "Luigi Sleep": 31
	if (m->clipFrame < last)
		m->clipFrame++;
	if (m->clipFrame >= last)
		m->action = ACT_NONE; // attack = false
}

// the angle of "Mario Flying" (rot): 0 nose up, PI/2 level, PI nose down
static void flyAngle(Mario *m)
{
	if (m->facing < 0)
		m->flyRot = atan2f(m->flyY, m->flyX) + (float)M_PI / 2;
	else
		m->flyRot = atan2f(m->flyY, -m->flyX) + (float)M_PI / 2;
}

// "Mario Flying", onEnterFrame (while the game isn't paused or held still)
// "Mario SlingStar" (Mario Main frame 69). Its frame scripts, from 0:
//   0: go = true; onEnterFrame: play() while the game isn't paused
//   4: stop(); count = 0; onEnterFrame (while not paused):
//          if (KeySPACE() || KeySPIN()) { _parent.speed += 15; _parent.speed *= 0.8; }
//          Char.yspeed = -gravity; Char.xspeed = 0;
//          if (KeyDOWN()) count += 2;
//          if (++count > 32) { go = false; play(); }
//   5: onEnterFrame: play(), and while go, yspeed = -gravity, xspeed = 0
//   10: if (go == false) Char.attack = false;  else onEnterFrame: play()
//   11 ("spin"): onEnterFrame: yspeed = -gravity; xspeed = 0; play()
//   19: stop(); onEnterFrame = null;
//   20 ("fling"): onEnterFrame: yspeed -= gravity/2; play()
//   28: only with followpath (a star with a path, none in the first course)
//   29: stop(); onEnterFrame: once yspeed > -7, play() if |Char._rotation| > 3,
//       else attack = false and back to frame 0
//   30: onEnterFrame: Char._rotation *= 0.8; play()
//   45: attack = false; gotoAndPlay(1);
// The Sling Star (sling.c) moves it to "start" (7), "spin" (11) and "fling" (20).
// KeySPACE is FLUDD (R) and KeySPIN the spin (X).
enum { SL_NONE, SL_PLAY, SL_HOLD, SL_PLAY_GO, SL_SPIN, SL_FLING, SL_WAIT, SL_TURN, SL_FOLLOW };

static void slingScript(Mario *m, int f)
{
	switch (f) {
	case 0:
		m->slingGo = true;
		m->slingHandler = SL_PLAY;
		break;
	case 4:
		m->clipPlaying = false;
		m->slingCount = 0;
		m->slingHandler = SL_HOLD;
		break;
	case 5:
		m->slingHandler = SL_PLAY_GO;
		break;
	case 10:
		if (!m->slingGo)
			m->action = ACT_NONE;
		else
			m->slingHandler = SL_PLAY;
		break;
	case 11:
		m->slingHandler = SL_SPIN;
		break;
	case 19:
		m->clipPlaying = false;
		m->slingHandler = SL_NONE;
		break;
	case 20:
		m->slingHandler = SL_FLING;
		break;
	case 28:
		// a path carries him: he stays on this frame, without gravity, while
		// the path sets followpath each tick
		if (m->followPath) {
			m->clipPlaying = false;
			m->slingHandler = SL_FOLLOW;
		}
		break;
	case 29:
		m->clipPlaying = false;
		m->slingHandler = SL_WAIT;
		break;
	case 30:
		m->slingHandler = SL_TURN;
		break;
	case 45:
		m->action = ACT_NONE;
		m->slingHandler = SL_NONE;
		m->clipFrame = 0;
		m->clipPlaying = true;
		slingScript(m, 0);
		break;
	}
}

static void slingClip(Mario *m, const MarioInput *in)
{
	bool run = !game.paused;
	switch (m->slingHandler) {
	case SL_PLAY:
		m->clipPlaying = run;
		break;
	case SL_HOLD:
		if (!run)
			break;
		if (in->fludd || in->spin) {
			m->spinSpeed += 15;
			m->spinSpeed *= 0.8f;
		}
		m->yspeed = -GRAVITY;
		m->xspeed = 0;
		if (in->down)
			m->slingCount += 2;
		if (++m->slingCount > 32) {
			m->slingGo = false;
			m->clipPlaying = true;
		}
		break;
	case SL_PLAY_GO:
		m->clipPlaying = run;
		if (run && m->slingGo) {
			m->yspeed = -GRAVITY;
			m->xspeed = 0;
		}
		break;
	case SL_SPIN:
		m->clipPlaying = run;
		if (run) {
			m->yspeed = -GRAVITY;
			m->xspeed = 0;
		}
		break;
	case SL_FLING:
		m->clipPlaying = run;
		if (run)
			m->yspeed -= GRAVITY / 2;
		break;
	case SL_WAIT:
		if (run && m->yspeed > -7) {
			if (fabsf(m->rotation) > 3) {
				m->clipPlaying = true;
			} else {
				m->action = ACT_NONE;
				m->slingHandler = SL_NONE;
				m->clipFrame = 0;
				m->clipPlaying = true;
				slingScript(m, 0);
				return;
			}
		}
		break;
	case SL_TURN:
		m->clipPlaying = run;
		if (run)
			m->rotation *= 0.8f;
		break;
	case SL_FOLLOW:
		if (run) {
			m->yspeed -= GRAVITY;
			m->clipPlaying = !m->followPath;
			m->followPath = false;
		} else {
			m->clipPlaying = false;
		}
		break;
	}
	if (m->clipPlaying && m->action == ACT_SLING) {
		m->clipFrame = (m->clipFrame + 1) % SLING_CLIP_FRAMES;
		slingScript(m, m->clipFrame);
	}
}

// "Mario Talk": plays while the game isn't paused; frame 2 goes back to 1
// (standing), the ends of "talk", "no", "yes" and "noo" loop back to them
static void talkClip(Mario *m)
{
	if (game.paused)
		return;
	int f = m->clipFrame + 1;
	if (f == 2)
		f = 1;
	else if (f == 19)
		f = 3;
	else if (f == 36)
		f = 20;
	else if (f == 51)
		f = 37;
	else if (f == 58)
		f = 52;
	else if (f >= 123)
		f = 1; // frame 122: gotoAndPlay(1)
	m->clipFrame = f;
	// "returnstar" (59-122): Mario gives the first Shine to the castle's orb (orb.c)
	if (f == 59) {
		m->facing = 1; // _root.Course.Char._xscale = 100
	} else if (f == 96) {
		game.castleStar = true;
	} else if (f == 116) {
		// Star[39] = true, CalculateStars(), SaveFile(), Restartcoins()
		game.castleStar = true;
		game.shines = gameShineCount();
		game.saveNow = true;
		gameRestartCoins();
	} else if (f == 122) {
		m->facing = -1;
	}
}

void marioStartTalk(Mario *m)
{
	m->action = ACT_TALK;
	m->xspeed = m->yspeed = 0;
}

void marioTalkGoto(Mario *m, int frame)
{
	if (m->action == ACT_TALK && m->shownAction == ACT_TALK)
		m->clipFrame = frame;
}

static void flyClip(Mario *m, const MarioInput *in)
{
	const float pi = (float)M_PI;
	if (m->flyFrame == 4 && ++m->flyTurn >= 6) // "Mario Flying Turn", frame 7: _parent.frame = 1
		m->flyFrame = 1;
	if (game.paused || game.playpause)
		return;
	if (cameraZoomTarget() > 75)
		cameraSetZoom(cameraZoomTarget() - 5);
	float turnspeed = fminf(fmaxf(1 / (m->flySpeed / 1.5f), 0.001f), 1);
	flyAngle(m);
	float rot = m->flyRot;
	if (in->up)
		rot += fmaxf(rot * 0.92f - rot, -turnspeed);
	if (in->down)
		rot += fminf(((rot - pi) * 0.92f + pi) - rot, turnspeed);
	if (m->flyFrame <= 3) {
		m->flyFrame = 1;
		if (rot < pi / 3)
			m->flyFrame = 2;
		if (rot > pi / 1.5f)
			m->flyFrame = 3;
	}
	float c = cosf(rot - pi / 2) * m->flySpeed;
	m->flyX = m->facing < 0 ? c : -c;
	m->flyY = sinf(rot - pi / 2) * m->flySpeed;
	if ((rot < pi / 7 || rot > pi * 0.9f) && ((in->left && m->facing < 0) || (in->right && m->facing > 0))) {
		m->flyX *= -0.9f;
		m->facing = -m->facing;
		m->flyFrame = 4;
		m->flyTurn = 0;
	}
	m->flyY += 0.2f;
	m->flyX *= 0.999f;
	m->flyY *= 0.999f;
	m->flySpeed = fmaxf(sqrtf(m->flyX * m->flyX + m->flyY * m->flyY), 0.3f);
	m->flyRot = rot;
	// Char's speed is the clip's, every frame
	m->xspeed = m->flyX;
	m->yspeed = m->flyY;
	if (!m->air || !game.wingCap)
		m->action = ACT_DIVE;
	if (m->air && in->pound) {
		m->action = ACT_GROUND;
		m->xspeed = m->yspeed = 0;
	}
	if (m->inWater) // attack = false: swimming
		m->action = ACT_NONE;
}

// "Mario Lava Animation": frames 0-7, back to "repeat" (4) from 7; its
// onEnterFrame steers him in the air and bounces him twice on the ground
static void lavaClip(Mario *m, const MarioInput *in)
{
	if (game.paused)
		return; // stop()
	if (++m->clipFrame >= LAVA_CLIP_FRAMES - 1)
		m->clipFrame = 4;
	if (m->facing < 0)
		m->xspeed -= fminf((m->xspeed - 2.5f) / 15, 0) / 2;
	else
		m->xspeed -= fmaxf((m->xspeed + 2.5f) / 15, 0) / 2;
	if (in->right && controll) {
		m->xspeed -= fminf((m->xspeed - AIR_WALK_SPEED) / AIR_MAX_WALK_SPEED, 0);
		m->facing = -1;
	}
	if (in->left && controll) {
		m->xspeed -= fmaxf((m->xspeed + AIR_WALK_SPEED) / AIR_MAX_WALK_SPEED, 0);
		m->facing = 1;
	}
	if (m->yspeed < 0 && m->lavaGround <= 0)
		m->yspeed -= GRAVITY / 2;
	else if (m->lavaGround < 2 && m->yspeed < 0)
		m->yspeed -= GRAVITY / 3;
	if (!m->air && m->yspeed > -3) {
		m->lavaGround++;
		if (m->facing < 0)
			m->xspeed -= fminf((m->xspeed - AIR_WALK_SPEED) / 90, 0) * 4;
		else
			m->xspeed -= fmaxf((m->xspeed + AIR_WALK_SPEED) / 90, 0) * 4;
		m->yspeed /= 3;
		m->yspeed -= 7 - m->lavaGround * 1.5f;
	}
	if (m->lavaCount++ > 300 || (m->lavaGround >= 2 && m->yspeed > -3) || m->inWater)
		m->action = ACT_NONE;
}

// "Luigi Lava Animation" (22 frames, "repeat" on 5, back to it from 21): he
// isn't bounced but runs on the ground, crying, and can jump; its code stops the
// clip on frame 4 (3 from 0) going up and 5 coming down. lavaGround: playing.
static void luigiLavaClip(Mario *m, const MarioInput *in)
{
	if (game.paused)
		return; // stop()
	if (m->lavaGround)
		m->clipFrame = m->clipFrame >= LUIGI_LAVA_CLIP_FRAMES - 1 ? 5 : m->clipFrame + 1;
	if (m->facing < 0)
		m->xspeed -= fminf((m->xspeed - 2.5f) / 15, 0) / 2;
	else
		m->xspeed -= fmaxf((m->xspeed + 2.5f) / 15, 0) / 2;
	if (m->air) {
		if (in->right && controll) {
			m->xspeed -= fminf((m->xspeed - AIR_WALK_SPEED) / AIR_MAX_WALK_SPEED, 0);
			m->facing = -1;
		}
		if (in->left && controll) {
			m->xspeed -= fmaxf((m->xspeed + AIR_WALK_SPEED) / AIR_MAX_WALK_SPEED, 0);
			m->facing = 1;
		}
	}
	if (m->yspeed < 0 && m->air) {
		if (m->clipFrame > 3) {
			m->clipFrame = 3; // gotoAndStop(4)
			m->lavaGround = 0;
		}
		m->yspeed -= GRAVITY / 2;
	} else if (m->clipFrame > 3 && m->air) {
		m->clipFrame = 4; // gotoAndStop(5)
		m->lavaGround = 0;
	}
	if (m->clipFrame < 3)
		m->lavaGround = 1; // play()
	if (!m->air && m->yspeed > -3) {
		if (m->clipFrame < 5)
			m->clipFrame = 5; // gotoAndPlay(6)
		m->lavaGround = 1;
		if (in->right && controll)
			m->facing = -1;
		if (in->left && controll)
			m->facing = 1;
		if (in->jump && controll) {
			m->yspeed /= 2;
			m->yspeed -= JUMP_SPEED / 1.5f;
		}
		// tellTarget(Char): xspeed += walkspeed * 1.2 (/ slowdowncount, except facing
		// right on plain ground: the original's own lines)
		m->lavaSlow += 0.05f;
		float push = WALK_SPEED * 1.2f;
		if (m->facing < 0)
			m->xspeed += m->ice ? push / m->lavaSlow / ICE_ACCEL : m->puddle ? push / m->lavaSlow / PUDDLE_ACCEL : push;
		else
			m->xspeed -= m->ice ? push / m->lavaSlow / ICE_ACCEL : m->puddle ? push / m->lavaSlow / PUDDLE_ACCEL
			                    : push / m->lavaSlow;
	}
	if (m->lavaCount++ > 32 * 3.5f || m->inWater || m->puddle)
		m->action = ACT_NONE;
}

static void runClipCode(Mario *m, const MarioInput *in)
{
	switch (m->shownAction) {
	case ACT_LAND:
		if (m->landCount++ > m->landTime || m->air)
			m->action = ACT_NONE;
		if (m->clipFrame < 4)
			m->clipFrame++;
		break;
	case ACT_FRONTFLIP:
		// Luigi's: attack = false on frame 41 ("Luigi Fludd Frontflip": 26 for each nozzle)
		flipClip(m, in, m->shownFludd != FLUDD_NONE ? 26 : game.luigi ? 41 : 29, 2);
		break;
	case ACT_BACKFLIP:
		// "Luigi Backflip": its checks from frame 12, attack = false on 27
		flipClip(m, in, game.luigi ? 27 : 21, game.luigi ? 12 : 14);
		break;
	case ACT_DIVEFLIP:
		if (m->clipFrame < 8 && ++m->clipFrame == 8)
			m->action = ACT_NONE;
		break;
	case ACT_DIVE:
		// Got up and dove again at once (down still held): the action never
		// changed, so the clip was not restarted. In Flash it loops back to
		// its first frame, whose script resets the rotation and the counter.
		if (m->clipPlaying && m->clipFrame >= diveEnd(m)) {
			m->clipFrame = 0;
			m->clipPlaying = false;
			m->diveRotation = m->diveRotSpeed = 0;
			m->diveCount = 0;
			m->diveFlying = false;
		}
		diveClip(m, in);
		if (m->clipFrame < 2)
			m->clipFrame++;
		else if (m->clipPlaying && m->clipFrame < diveEnd(m) && ++m->clipFrame == diveEnd(m) && m->action == ACT_DIVE)
			m->action = ACT_NONE;
		break;
	case ACT_SPIN:
		spinClip(m, in);
		break;
	case ACT_RUN:
		runClip(m, in);
		break;
	case ACT_GROUND:
		groundClip(m, in);
		break;
	case ACT_HURT2:
		hurt2Clip(m, in);
		break;
	case ACT_HURT1:
		hurt1Clip(m);
		break;
	case ACT_HURT3:
		hurt3Clip(m, in);
		break;
	case ACT_EJUMP:
		ejumpClip(m);
		break;
	case ACT_SIGN:
		break; // a single frame, the sign does the rest
	case ACT_WARP:
	case ACT_STAR:
	case ACT_PIPE:
		break;
	case ACT_NONE:
		// "Mario Floating" and "Mario Swimming Up" pick their frame from
		// _parent.yspeed, but their parent is charClip, where it's undefined:
		// always their second frame after the first tick
		if (m->shownFrame == 5 || m->shownFrame == 6)
			m->clipFrame = 1;
		if (m->shownFrame == 1 || m->shownFrame == 2) {
			// a step on frames 11 and 51 of the walk
			float old = m->walkFrame;
			m->walkFrame += game.luigi ? m->xspeed * 1.5f : m->xspeed; // "Luigi (None) Walk": xspeed*1.5
			bool in1 = m->walkFrame > 10 && m->walkFrame <= 20, was1 = old > 10 && old <= 20;
			bool in2 = m->walkFrame > 50 && m->walkFrame <= 60, was2 = old > 50 && old <= 60;
			if (m->shownFrame == 2 && ((in1 && !was1) || (in2 && !was2)))
				sfxPlay(stepsSound(m));
			int f = (int)asRound(m->walkFrame);
			if (f >= 1 && f <= 80)
				m->clipFrame = f - 1;
			if (m->walkFrame >= 80)
				m->walkFrame = 1;
			if (m->walkFrame <= 0)
				m->walkFrame = 80;
			idleClipCode(m);
		}
		break;
	case ACT_SLEEP:
		sleepClip(m, in);
		break;
	case ACT_LAVA:
		if (game.luigi)
			luigiLavaClip(m, in);
		else
			lavaClip(m, in);
		break;
	case ACT_SQUISH:
		// "Mario Squish Animation", frame 14: attack = false
		// frame 3: while Squish (and count++ < 48), gotoAndPlay(_currentframe - 1)
		if (++m->clipFrame == 3 && m->squish && m->squishCount++ < 48)
			m->clipFrame = 2;
		if (m->clipFrame >= 13)
			m->action = ACT_NONE;
		break;
	case ACT_FLY:
		flyClip(m, in);
		break;
	case ACT_SLING:
		slingClip(m, in);
		break;
	case ACT_TALK:
		talkClip(m);
		break;
	case ACT_DIVESPIN:
	case ACT_JUMPSPIN:
	case ACT_CINEMA:
	case ACT_FAINT: // faintClip(), in update()
		break;
	case ACT_DROWN:
		// "Mario Drown": the music stops, a moan, the screen goes black, LifeLost()
		if (m->clipFrame >= 87)
			break;
		m->clipFrame++;
		if (m->clipFrame == 33)
			musicStop();
		if (m->clipFrame == 47)
			sfxPlay(SFX_MOAN);
		if (m->clipFrame == 87)
			m->dead = true;
		break;
	}
}

// gotoAndStop on Mario's main clip: a new clip starts with its first frame's script
static void enterClip(Mario *m)
{
	m->shownAction = m->action;
	m->shownFrame = m->frame;
	m->shownFludd = m->fludd;
	m->clipFrame = 0;
	m->clipPlaying = true;

	switch (m->action) {
	case ACT_LAND:
		m->landCount = -1;
		break;
	case ACT_FLY:
		// Mario Flying, first frame: it takes Char's speed
		m->flyX = m->xspeed;
		m->flyY = m->yspeed;
		m->flySpeed = sqrtf(m->flyX * m->flyX + m->flyY * m->flyY);
		m->flyFrame = 1;
		m->flyTurn = 0;
		flyAngle(m);
		break;
	case ACT_DIVE:
		m->diveAir = -1;
		m->diveRotSet = false;
		m->diveRot = m->diveRotation = m->diveRotSpeed = 0;
		m->diveCount = 0;
		m->diveFlying = false;
		m->clipPlaying = false;
		break;
	case ACT_SPIN:
		m->spinSpeed = 15;
		if (m->air && m->yspeed > -3) {
			m->yspeed *= 0.5f;
			m->yspeed -= 5;
		}
		m->spinFrame = 1;
		break;
	case ACT_RUN:
		m->runCount2 = 1;
		break;
	case ACT_EJUMP:
		if (m->landTime == 1)
			m->clipFrame = 8; // gotoAndPlay("jump")
		break;
	case ACT_NONE:
		m->walkFrame = 1;
		m->stillNaN = true; // "count" isn't set by the walk clip: undefined, then NaN
		m->idleClip = -1;
		break;
	case ACT_SLEEP:
		m->sleepCount = 0;
		break;
	case ACT_SLING:
		m->slingCount = -1; // a new clip: "count" is undefined until its frame 5
		slingScript(m, 0);
		break;
	case ACT_DROWN:
		sfxPlay(SFX_DROWN); // "mario-drown"
		break;
	case ACT_LAVA:
		sfxPlay(SFX_FIRE); // "mario-fire" ("Luigi - Cry")
		m->lavaCount = 0;
		m->lavaGround = game.luigi; // Luigi's: the clip plays
		m->lavaSlow = 1;
		break;
	default:
		break;
	}
}

// Mario Main shows Fluddpow+frame or Fluddpow+attackFrame; land, run and ground pound
// keep the same clip and only show FLUDD on Mario's back
static bool fluddClip(MarioAction a)
{
	return a != ACT_LAND && a != ACT_RUN && a != ACT_GROUND && a != ACT_HURT2 && a != ACT_HURT1 && a != ACT_HURT3 && a != ACT_EJUMP && a != ACT_SIGN &&
	       a != ACT_FLY && a != ACT_SLING && a != ACT_TALK && a != ACT_DROWN && a != ACT_LAVA;
}

// clips holding "Mario Wait WaterBlast" jets; the key changes whenever Flash would
// make new jet instances (another Mario Main frame)
static int jetKey(const Mario *m)
{
	if (m->shownFludd == FLUDD_NONE)
		return -1;
	if (m->shownAction == ACT_NONE)
		return m->shownFrame;
	if (m->shownAction == ACT_DIVE || m->shownAction == ACT_FRONTFLIP)
		return 10 + m->shownAction;
	return -1;
}

static void updateJets(Mario *m, const MarioInput *in)
{
	int key = jetKey(m);
	bool created = key != m->jetKey;

	m->jetKey = key;
	if (key < 0)
		return;
	if (created) {
		// stop(); if (_root.Fluddaniout !== undefined && _root.KeySPACE()) gotoAndStop(_root.Fluddaniout);
		m->jetFrame = spraying(in) && m->fluddAniOut ? m->fluddAniOut : 1;
		m->jetFlip = false;
		return;
	}
	m->jetFlip = !m->jetFlip;
	if (spraying(in) && m->power > 0 && m->water > 0) {
		if (m->jetFrame < 5)
			m->jetFrame++;
	} else if (m->jetFrame > 1) {
		m->jetFrame--;
	}
	m->fluddAniOut = m->jetFrame;
}

static void animate(Mario *m, const MarioInput *in)
{
	bool walking = m->frame == 1 || m->frame == 2;
	bool wasWalking = m->shownFrame == 1 || m->shownFrame == 2;
	bool same = m->action == m->shownAction &&
	            (m->action != ACT_NONE || m->frame == m->shownFrame || (walking && wasWalking)) &&
	            (m->fludd == m->shownFludd || !fluddClip(m->action));

	if (!same) {
		enterClip(m);
	} else {
		m->shownFrame = m->frame;
		runClipCode(m, in);
	}
	updateJets(m, in);
	// "Wing Clip" waits on its first frame until Mario flies, or falls (yspeed > 3)
	// with Up held, then flaps (6 frames) while the game isn't paused
	bool flap = m->action == ACT_FLY || (m->yspeed > 3 && in->up);
	if (game.wingCap && !game.paused && (m->wingFrame != 0 || flap))
		m->wingFrame = (m->wingFrame + 1) % 6;
}

void marioStartWarp(Mario *m)
{
	m->action = m->shownAction = ACT_WARP;
	m->xspeed = m->yspeed = 0;
	m->jetFrame = 1;
}

void marioStopWarp(Mario *m)
{
	m->action = m->shownAction = ACT_NONE;
	m->clipFrame = 0;
	m->followPath = false;
}

void marioThrown(Mario *m, float xspeed, float yspeed, int facing)
{
	m->action = ACT_DIVE;
	m->xspeed = xspeed;
	m->yspeed = yspeed;
	m->facing = facing;
}

void marioStartSling(Mario *m)
{
	m->spinSpeed = 0; // charClip.speed
	if (m->action == ACT_SLING && m->shownAction == ACT_SLING) {
		// charClip.frame.gotoAndPlay(1): the same clip, its count kept
		m->clipFrame = 0;
		m->clipPlaying = true;
		slingScript(m, 0);
	}
	m->action = ACT_SLING;
}

void marioSlingGoto(Mario *m, int frame)
{
	if (m->shownAction != ACT_SLING)
		return;
	m->clipFrame = frame;
	m->clipPlaying = true;
	slingScript(m, frame);
}

void marioStartDiveSpin(Mario *m)
{
	m->action = m->shownAction = ACT_DIVESPIN;
	m->xspeed = m->yspeed = 0;
	m->spinSpeed = 10;
	m->rotation = 0;
}

void marioStartJumpSpin(Mario *m)
{
	m->action = m->shownAction = ACT_JUMPSPIN;
	m->xspeed = 0;
	m->yspeed = -17; // "Mario Jump Spin" frame 1
	m->rotation = 0;
}

void marioStartSquish(Mario *m)
{
	m->action = ACT_SQUISH;
	m->clipFrame = 0;
	m->squishCount = 0;
	m->xspeed = m->yspeed = 0;
}

void marioStartStar(Mario *m, float x, float y)
{
	m->action = m->shownAction = ACT_STAR;
	m->xspeed = 0;
	m->yspeed /= 2;
	m->x = x;
	m->y = y;
	m->rotation = 0;
	m->jetFrame = 1;
}

void marioEnterRoom(Mario *m, float x, float y)
{
	Mario old = *m;
	marioInit(m, x, y);
	m->facing = old.facing; // _xscale = _root.CharXscale
	m->fludd = old.fludd;
	m->hasHover = old.hasHover;
	m->hasRocket = old.hasRocket;
	m->hasTurbo = old.hasTurbo;
	m->water = old.water;
	m->power = old.power;
}

static void update(Mario *m, const MarioInput *in);

// with the vanish cap, Mario's own tests go through Platforms.invisground
void marioUpdate(Mario *m, const MarioInput *in)
{
	sprayer = m;
	fluddHeld = in->fludd;
	colPassInvisible(game.invisible);
	update(m, in);
	colPassInvisible(false);
	// the nozzle that changeFludd would put on next
	marioWantNozzle(nextNozzle(m));
}

// CharCode: CharHP <= 0 outside "Fall", "Respawn", "Faint", "Drown", "Pause", "none"
// and the hurt clips (which end the life themselves): attackFrame = "Faint". "Mario
// (none) Faint" goes straight to "nes": the music stops, "Mario-Fall", Mario is no
// longer drawn and "MarioDeathGFX" is left where he was
static void startFaint(Mario *m)
{
	m->action = m->shownAction = ACT_FAINT;
	m->clipFrame = 0;
	m->faintX = m->x;
	m->faintY = m->y;
	m->faintDy = m->faintRot = 0;
	m->faintSpeed = -13;
	m->xspeed = m->yspeed = 0;
	m->yscale = 100;
	if (game.luigi)
		return; // "Luigi Faint": no sound, the music goes on
	musicStop();
	sfxPlay(SFX_FALL);
}

// "Mario Fiant GFX Clip": surprised for 16 frames, then thrown up (yspeed -13, +0.7
// a frame, turning on the way down); Blackout() at 47, LifeLost() at 59
// "Luigi Faint" (108 frames): he spins and lies down where he is; Blackout() at 95,
// LifeLost() at 107
static void faintClip(Mario *m)
{
	if (game.luigi) {
		if (m->clipFrame < LUIGI_FAINT_CLIP_FRAMES - 1 && ++m->clipFrame == LUIGI_FAINT_CLIP_FRAMES - 1)
			m->dead = true;
		return;
	}
	if (m->clipFrame >= 59)
		return;
	int f = ++m->clipFrame;
	if (f > 16) {
		if (m->faintSpeed > 0)
			m->faintRot += 15;
		m->faintDy += m->faintSpeed += 0.7f;
	}
	if (f == 59)
		m->dead = true;
}

static void update(Mario *m, const MarioInput *in)
{
	m->prevX = m->x;
	m->prevY = m->y;
	m->prevRotation = m->rotation;
	if (m->action == ACT_WARP)
		return;
	if (m->action == ACT_PIPE) {
		m->xspeed = m->yspeed = 0;
		return;
	}

	// from CharCode, before the engine runs
	m->power = fmaxf(fminf(m->power, TOTAL_POWER), 0);
	m->water = fmaxf(fminf(m->water, TOTAL_WATER), 0);
	// Luigi: tall 36 (43 with FLUDD), 23 diving, wide 9
	m->tall = m->fludd == FLUDD_NONE ? (game.luigi ? 36 : 34) : (game.luigi ? 43 : 40);
	m->wide = game.luigi ? 9 : 10;
	if (m->action == ACT_DIVE) {
		m->tall = game.luigi ? 23 : 25;
		m->wide = 8;
	}

	// StunTime takes control away (_root.Controll = false), but not in the water,
	// where it runs out 4 times faster
	MarioInput none = {0};
	controll = !game.playpause;
	if (m->stunTime > 0) {
		m->stunTime--;
		if (m->inWater) {
			m->stunTime = m->stunTime > 3 ? m->stunTime - 3 : 0;
		} else {
			in = &none;
			controll = false;
		}
	}
	if (m->blink > 0)
		m->blink--;
	if (game.hitGrace > 0)
		game.hitGrace--;

	if (game.hp <= 0 && !game.playpause && !m->dead && m->action != ACT_FAINT && m->action != ACT_DROWN && m->action != ACT_HURT1 &&
	    m->action != ACT_HURT2 && m->action != ACT_HURT3 && m->action != ACT_STAR)
		startFaint(m);
	if (m->action == ACT_FAINT) {
		m->xspeed = m->yspeed = 0;
		faintClip(m);
		m->shownAction = ACT_FAINT;
		return;
	}

	// "Star": he falls down with it and stays there
	if (m->action == ACT_STAR) {
		MarioInput none = {0};
		engine(m, &none);
		if (m->yspeed > 7)
			m->yspeed *= 0.95f;
		m->shownAction = ACT_STAR;
		return;
	}

	// "DiveSpin": held where Bowser's tail is (xspeed = yspeed = 0 each frame),
	// wiggling left and right speeds the swing up (charClip.speed)
	if (m->action == ACT_DIVESPIN) {
		m->xspeed = m->yspeed = 0;
		wiggle(m, in);
		m->shownAction = ACT_DIVESPIN;
		return;
	}
	// "JumpSpin": the engine moves him (xspeed is 0), bowser.c changes his speed
	// and place as "Mario Jump Spin" does
	if (m->action == ACT_JUMPSPIN) {
		MarioInput none = {0};
		m->xspeed = 0;
		engine(m, &none);
		m->shownAction = ACT_JUMPSPIN;
		return;
	}
	// "bosscinema": Bowser talks, Mario stands still
	if (m->action == ACT_CINEMA) {
		MarioInput none = {0};
		m->xspeed = 0;
		engine(m, &none);
		// "Mario Boss Cinema": bowser.c draws it in Bowser's fights, mariocinema.c elsewhere
		m->shownAction = ACT_CINEMA;
		m->shownFrame = 1;
		return;
	}

	// asleep: attack is on, so the keys only wake him up
	if (m->action == ACT_SLEEP) {
		MarioInput none = {0};
		engine(m, &none);
		animate(m, in);
		return;
	}

	// "Drown": the engine still runs, then he's held still (just sinking slowly
	// in the water, as gravity there comes before this)
	if (m->action == ACT_DROWN) {
		engine(m, &none);
		m->xspeed = 0;
		m->yspeed = m->inWater ? 0 : -GRAVITY;
		animate(m, &none);
		return;
	}

	// "Squish": attack is on, the engine still moves him, no control
	if (m->action == ACT_SQUISH) {
		MarioInput none = {0};
		engine(m, &none);
		animate(m, &none);
		return;
	}

	// a sign holds Mario still while he reads it (and _root.playpause is on), a Toad too
	if (m->action == ACT_SIGN || m->action == ACT_TALK) {
		m->xspeed = m->yspeed = 0;
		animate(m, in);
		return;
	}

	engine(m, in);
	animate(m, in);
}

// A hover animation's image, or the same with the Rocket or Turbo nozzle: an image
// of its own atlas (mario_nozzles.h) plus NOZZLE_R or NOZZLE_T, or Luigi's
// (luigi_nozzles.h) plus NOZZLE_LR or NOZZLE_LT
#define NOZZLE_R 4096
#define NOZZLE_T 8192
#define NOZZLE_LR 20480
#define NOZZLE_LT 24576
#define NOZZLE_END 28672
// Luigi's images ("Luigi Main", luigi_sprites.h) come from his own atlas: LUIGI_IMG plus
// the index. His FLUDD clips are the same for every nozzle ("Luigi Fludd Walk"...)
#define LUIGI_IMG 16384
#define IMG(name, i) (game.luigi ? LUIGI_IMG + luigi_anim_##name[i] : mario_anim_##name[i])
#define NZL(fl, name, i) ((fl) == FLUDD_ROCKET ? NOZZLE_LR + luigi_r_anim_##name[i] : NOZZLE_LT + luigi_t_anim_##name[i])
#define HIMG(fl, name, i) ((fl) == FLUDD_ROCKET || (fl) == FLUDD_TURBO ? \
                           (game.luigi ? NZL(fl, name, i) : \
                            (fl) == FLUDD_ROCKET ? NOZZLE_R + mario_r_anim_##name[i] : NOZZLE_T + mario_t_anim_##name[i]) : \
                           IMG(h_##name, i))
// Luigi's own clips with a nozzle or none (h: luigi_anim_h_..., without: luigi_anim_...)
#define LIMG(fl, name, i) ((fl) == FLUDD_ROCKET || (fl) == FLUDD_TURBO ? NZL(fl, name, i) : \
                           LUIGI_IMG + ((fl) != FLUDD_NONE ? luigi_anim_h_##name : luigi_anim_##name)[i])
// drowning, which only Mario's atlases have ("Luigi Main" shows "Mario Drown")
#define HIMGM(fl, name, i) ((fl) == FLUDD_ROCKET ? NOZZLE_R + mario_r_anim_##name[i] : \
                            (fl) == FLUDD_TURBO ? NOZZLE_T + mario_t_anim_##name[i] : mario_anim_h_##name[i])

static int currentImage(const Mario *m)
{
	int f = m->clipFrame;

	if (game.luigi) { // his own clips (luigi_extra.h, luigi_nozzles.h)
		bool h = m->fludd != FLUDD_NONE;
		switch (m->shownAction) {
		case ACT_FLY:
			if (m->flyFrame == 4)
				return LIMG(m->fludd, fly_turn, m->flyTurn);
			return LIMG(m->fludd, fly, m->flyFrame - 1);
		case ACT_LAVA:  return LIMG(m->fludd, lava, f);
		case ACT_FAINT: return LUIGI_IMG + luigi_anim_faint[f < LUIGI_FAINT_CLIP_FRAMES ? f : LUIGI_FAINT_CLIP_FRAMES - 1];
		case ACT_TALK:  return LUIGI_IMG + (h ? luigi_anim_h_talk : luigi_anim_talk)[f];
		case ACT_SLING: return LUIGI_IMG + (h ? luigi_anim_h_sling : luigi_anim_sling)[f];
		default:
			break;
		}
	}

	if (m->shownAction == ACT_FLY) {
		bool h = m->fludd != FLUDD_NONE; // the same clip shows FLUDD or not
		if (m->flyFrame == 4)
			return h ? HIMGM(m->fludd, fly_turn, m->flyTurn) : mario_anim_fly_turn[m->flyTurn];
		return h ? HIMGM(m->fludd, fly, m->flyFrame - 1) : mario_anim_fly[m->flyFrame - 1];
	}

	if (m->shownAction == ACT_DROWN) // the same clip, FLUDD shown or not
		return m->fludd != FLUDD_NONE ? HIMGM(m->fludd, drown, f) : mario_anim_drown[f];

	if (m->shownAction == ACT_LAVA) // the same clip, FLUDD shown or not
		return m->fludd != FLUDD_NONE ? HIMGM(m->fludd, lava, f) : mario_anim_lava[f];

	if (m->shownAction == ACT_TALK) // the same clip, FLUDD shown or not
		return m->fludd != FLUDD_NONE ? mario_anim_h_talk[f] : mario_anim_talk[f];

	if (m->shownAction == ACT_SLING) // the same clip, FLUDD shown or not
		return m->fludd != FLUDD_NONE ? mario_anim_h_sling[f] : mario_anim_sling[f];

	if (m->shownFludd != FLUDD_NONE && m->shownAction != ACT_SQUISH) {
		Fludd fl = m->shownFludd;
		switch (m->shownAction) {
		case ACT_LAND:      return HIMG(fl, land, f);
		case ACT_FRONTFLIP: return HIMG(fl, frontflip, f);
		case ACT_DIVE:      return HIMG(fl, dive, f);
		case ACT_DIVEFLIP:  return HIMG(fl, diveflip, f);
		case ACT_BACKFLIP:  return HIMG(fl, backflip, f);
		case ACT_SPIN:      return HIMG(fl, spin, f);
		case ACT_RUN:       return HIMG(fl, run, f);
		case ACT_GROUND:    return HIMG(fl, ground, f);
		case ACT_HURT2:     return HIMG(fl, hurt2, f);
		case ACT_HURT1:     return HIMG(fl, hurt1, f);
		case ACT_HURT3:     return HIMG(fl, hurt3, f);
		case ACT_SIGN:      return HIMG(fl, sign, 0);
		case ACT_EJUMP:     return HIMG(fl, ejump, f);
		default:
			break;
		}
		if (m->shownFrame == 3)
			return HIMG(fl, air_up, 0);
		if (m->shownFrame == 4)
			return HIMG(fl, air_down, 0);
		if (m->shownFrame == 5)
			return game.luigi ? LIMG(fl, swim1, f) : HIMGM(fl, swim1, f);
		if (m->shownFrame == 6)
			return game.luigi ? LIMG(fl, swim2, f) : HIMGM(fl, swim2, f);
		return HIMG(fl, walk, f);
	}

	switch (m->shownAction) {
	case ACT_LAND:      return IMG(land, f);
	case ACT_FRONTFLIP: return IMG(frontflip, f);
	case ACT_DIVE:      return IMG(dive, f);
	case ACT_DIVEFLIP:  return IMG(diveflip, f);
	case ACT_BACKFLIP:  return IMG(backflip, f);
	case ACT_SPIN:      return IMG(spin, f);
	case ACT_RUN:       return IMG(run, f);
	case ACT_GROUND:    return IMG(ground, f);
	case ACT_HURT2:     return IMG(hurt2, f);
	case ACT_HURT1:     return IMG(hurt1, f);
	case ACT_HURT3:     return IMG(hurt3, f);
	case ACT_SIGN:      return IMG(sign, 0);
	case ACT_EJUMP:     return IMG(ejump, f);
	case ACT_SQUISH:    return IMG(walk, 0); // "Mario (none) Standing Clips"
	default:
		break;
	}
	if (m->shownFrame == 3)
		return IMG(air_up, 0);
	if (m->shownFrame == 4)
		return IMG(air_down, 0);
	if (m->shownFrame == 5)
		return game.luigi ? LUIGI_IMG + luigi_anim_swim1[f] : mario_anim_swim1[f];
	if (m->shownFrame == 6)
		return game.luigi ? LUIGI_IMG + luigi_anim_swim2[f] : mario_anim_swim2[f];
	return IMG(walk, f);
}

#define JETAT(n, f) (game.luigi ? &luigi_jets_##n[f] : &mario_jets_##n[f])
static const JetFrame *currentJets(const Mario *m)
{
	if (m->jetKey < 0 || m->jetFrame <= 1 || m->shownFludd == FLUDD_ROCKET)
		return NULL;
#define TJETAT(n, f) (game.luigi ? &luigi_jets_t_##n[f] : &mario_jets_t_##n[f])
	if (m->shownFludd == FLUDD_TURBO) {
		switch (m->shownAction) {
		case ACT_DIVE:      return TJETAT(dive, m->clipFrame);
		case ACT_FRONTFLIP: return TJETAT(frontflip, m->clipFrame);
		case ACT_NONE:
			if (m->shownFrame == 3)
				return TJETAT(air_up, 0);
			if (m->shownFrame == 4)
				return TJETAT(air_down, 0);
			if (m->shownFrame == 5)
				return TJETAT(swim1, m->clipFrame);
			if (m->shownFrame == 6)
				return TJETAT(swim2, m->clipFrame);
			return TJETAT(walk, m->clipFrame);
		default:
			return NULL;
		}
	}
	switch (m->shownAction) {
	case ACT_DIVE:      return JETAT(h_dive, m->clipFrame);
	case ACT_FRONTFLIP: return JETAT(h_frontflip, m->clipFrame);
	case ACT_NONE:
		if (m->shownFrame == 3)
			return JETAT(h_air_up, 0);
		if (m->shownFrame == 4)
			return JETAT(h_air_down, 0);
		if (m->shownFrame == 5)
			return JETAT(h_swim1, m->clipFrame);
		if (m->shownFrame == 6)
			return JETAT(h_swim2, m->clipFrame);
		return JETAT(h_walk, m->clipFrame);
	default:
		return NULL;
	}
}

// Jets can be turned and squashed by their clips, so they're drawn through a full
// 2D matrix: Mario's position and rotation, his facing, then the jet's placement.
static void drawJets(const Mario *m, C2D_SpriteSheet sheet, bool front, float x, float y, float rot)
{
	const JetFrame *jf = currentJets(m);
	if (!jf)
		return;

	const SpriteFrame *sf = &mario_frames[mario_anim_jet[m->jetFrame - 2]];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, sf->image);
	float cr = cosf(rot / DEG), sr = sinf(rot / DEG);
	float flip = m->facing > 0 ? 1 : -1;
	C3D_Mtx view; // the course's zoom (camera.c)
	C2D_ViewSave(&view);

	for (int i = 0; i < jf->count; i++) {
		const JetPlacement *j = &jf->jets[i];
		if (j->front != front)
			continue;
		// R * F * J * (flip upside down on odd ticks)
		float fy = m->jetFlip ? -1 : 1;
		float a = flip * j->a, b = j->b, c = flip * j->c * fy, d = j->d * fy;
		float tx = flip * j->tx, ty = j->ty;
		C3D_Mtx mt;
		Mtx_Identity(&mt);
		mt.r[0].x = cr * a - sr * b;
		mt.r[0].y = cr * c - sr * d;
		mt.r[0].w = cr * tx - sr * ty + x;
		mt.r[1].x = sr * a + cr * b;
		mt.r[1].y = sr * c + cr * d;
		mt.r[1].w = sr * tx + cr * ty + y;
		C3D_Mtx full;
		Mtx_Multiply(&full, &view, &mt);
		C2D_ViewRestore(&full);
		C2D_DrawImageAt(img, sf->x, sf->y, 0.5f, NULL, 1.0f, 1.0f);
	}
	C2D_ViewRestore(&view);
}

// "Wing Code" in the clip that's showing, for this frame
// Luigi's clips can be longer than Mario's: the wings stay on Mario's last frame
#define WAT(arr, f) (&arr[(f) < (int)(sizeof(arr) / sizeof(arr[0])) ? (f) : (int)(sizeof(arr) / sizeof(arr[0])) - 1])
// Luigi's clips (luigi_extra.h): no "Wing Code" in those that have no table
static const JetFrame *luigiWings(const Mario *m)
{
	int f = m->clipFrame;
	bool h = m->fludd != FLUDD_NONE;
	if (m->shownAction == ACT_FLY) {
		if (m->flyFrame == 4)
			return h ? WAT(luigi_wings_h_fly_turn, m->flyTurn) : WAT(luigi_wings_fly_turn, m->flyTurn);
		return h ? WAT(luigi_wings_h_fly, m->flyFrame - 1) : WAT(luigi_wings_fly, m->flyFrame - 1);
	}
	if (m->shownAction == ACT_SLING)
		return h ? WAT(luigi_wings_h_sling, f) : WAT(luigi_wings_sling, f);
	if (m->shownFludd != FLUDD_NONE) {
		switch (m->shownAction) {
		case ACT_FRONTFLIP: return WAT(luigi_wings_h_frontflip, f);
		case ACT_DIVEFLIP:  return WAT(luigi_wings_h_diveflip, f);
		case ACT_NONE:
			if (m->shownFrame == 3)
				return WAT(luigi_wings_h_air_up, 0);
			if (m->shownFrame == 4)
				return WAT(luigi_wings_h_air_down, 0);
			if (m->shownFrame == 5)
				return WAT(luigi_wings_h_swim1, f);
			if (m->shownFrame == 6)
				return WAT(luigi_wings_h_swim2, f);
			return WAT(luigi_wings_h_walk, f);
		default:
			return NULL;
		}
	}
	switch (m->shownAction) {
	case ACT_FRONTFLIP: return WAT(luigi_wings_frontflip, f);
	case ACT_DIVE:      return WAT(luigi_wings_dive, f);
	case ACT_DIVEFLIP:  return WAT(luigi_wings_diveflip, f);
	case ACT_NONE:
		if (m->shownFrame == 3)
			return WAT(luigi_wings_air_up, 0);
		if (m->shownFrame == 4)
			return WAT(luigi_wings_air_down, 0);
		if (m->shownFrame == 5)
			return WAT(luigi_wings_swim1, f);
		if (m->shownFrame == 6)
			return WAT(luigi_wings_swim2, f);
		return WAT(luigi_wings_walk, f);
	default:
		return NULL;
	}
}

static const JetFrame *currentWings(const Mario *m)
{
	if (game.luigi)
		return luigiWings(m);
	int f = m->clipFrame;
	if (m->shownAction == ACT_FLY) {
		bool h = m->fludd != FLUDD_NONE;
		if (m->flyFrame == 4)
			return h ? WAT(mario_wings_h_fly_turn, m->flyTurn) : WAT(mario_wings_fly_turn, m->flyTurn);
		return h ? WAT(mario_wings_h_fly, m->flyFrame - 1) : WAT(mario_wings_fly, m->flyFrame - 1);
	}
	if (m->shownAction == ACT_SLING)
		return m->fludd != FLUDD_NONE ? WAT(mario_wings_h_sling, f) : WAT(mario_wings_sling, f);
	if (m->shownFludd != FLUDD_NONE) {
		switch (m->shownAction) {
		case ACT_LAND:      return WAT(mario_wings_h_land, f);
		case ACT_FRONTFLIP: return WAT(mario_wings_h_frontflip, f);
		case ACT_DIVE:      return WAT(mario_wings_h_dive, f);
		case ACT_SPIN:      return WAT(mario_wings_h_spin, f);
		case ACT_HURT2:     return WAT(mario_wings_h_hurt2, f);
		case ACT_NONE:
			if (m->shownFrame == 3)
				return WAT(mario_wings_h_air_up, 0);
			if (m->shownFrame == 4)
				return WAT(mario_wings_h_air_down, 0);
			if (m->shownFrame == 5)
				return WAT(mario_wings_h_swim1, f);
			if (m->shownFrame == 6)
				return WAT(mario_wings_h_swim2, f);
			return WAT(mario_wings_h_walk, f);
		default:
			return NULL;
		}
	}
	switch (m->shownAction) {
	case ACT_LAND:      return WAT(mario_wings_land, f);
	case ACT_FRONTFLIP: return WAT(mario_wings_frontflip, f);
	case ACT_DIVE:      return WAT(mario_wings_dive, f);
	case ACT_DIVEFLIP:  return WAT(mario_wings_diveflip, f);
	case ACT_BACKFLIP:  return WAT(mario_wings_backflip, f);
	case ACT_SPIN:      return WAT(mario_wings_spin, f);
	case ACT_HURT2:     return WAT(mario_wings_hurt2, f);
	case ACT_NONE:
		if (m->shownFrame == 3)
			return WAT(mario_wings_air_up, 0);
		if (m->shownFrame == 4)
			return WAT(mario_wings_air_down, 0);
		if (m->shownFrame == 5)
			return WAT(mario_wings_swim1, f);
		if (m->shownFrame == 6)
			return WAT(mario_wings_swim2, f);
		return WAT(mario_wings_walk, f);
	default:
		return NULL;
	}
}

// the wing cap's wings, placed like the jets
static void drawWings(const Mario *m, C2D_SpriteSheet sheet, bool front, float x, float y, float rot)
{
	const JetFrame *wf = powerupsWingsVisible() ? currentWings(m) : NULL;
	if (!wf)
		return;
	int idx = mario_anim_wing[m->wingFrame < 3 ? 0 : 1];
	const SpriteFrame *sf = &wing_frames[idx - WING_FIRST];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, sf->image);
	float cr = cosf(rot / DEG), sr = sinf(rot / DEG);
	float flip = m->facing > 0 ? 1 : -1;
	C3D_Mtx view;
	C2D_ViewSave(&view);
	for (int i = 0; i < wf->count; i++) {
		const JetPlacement *j = &wf->jets[i];
		if (j->front != front)
			continue;
		float a = flip * j->a, b = j->b, c = flip * j->c, d = j->d;
		float tx = flip * j->tx, ty = j->ty;
		C3D_Mtx mt, full;
		Mtx_Identity(&mt);
		mt.r[0].x = cr * a - sr * b;
		mt.r[0].y = cr * c - sr * d;
		mt.r[0].w = cr * tx - sr * ty + x;
		mt.r[1].x = sr * a + cr * b;
		mt.r[1].y = sr * c + cr * d;
		mt.r[1].w = sr * tx + cr * ty + y;
		Mtx_Multiply(&full, &view, &mt);
		C2D_ViewRestore(&full);
		C2D_DrawImageAt(img, sf->x, sf->y, 0.5f, NULL, 1.0f, 1.0f);
	}
	C2D_ViewRestore(&view);
}

static C2D_SpriteSheet idleSheet, lidleSheet;
static C2D_SpriteSheet luigiSheet; // "Luigi Main" (luigi_sprites.h), loaded when he plays
// Mario or Luigi with the Rocket or Turbo nozzle (mario_nozzles.h, luigi_nozzles.h): the
// atlases of the one worn (1 MB at most each), loaded when shown. A kind: 0 Mario's Rocket,
// 1 Mario's Turbo, 2 Luigi's Rocket, 3 Luigi's Turbo
#define MAX2(a, b) ((a) > (b) ? (a) : (b))
#define NOZZLE_SHEETS MAX2(MAX2(MARIO_R_SHEETS, MARIO_T_SHEETS), MAX2(LUIGI_R_SHEETS, LUIGI_T_SHEETS))
static C2D_SpriteSheet nozzleSheets[NOZZLE_SHEETS];
static int nozzleSheetKind = -1;
static const struct {
	const char *name;
	int sheets;
	const u16 *first;
	const SpriteFrame *frames;
	int base; // its images in currentImage()
} nozzleKinds[4] = {
	{ "mario_r", MARIO_R_SHEETS, mario_r_sheet_first, mario_r_frames, NOZZLE_R },
	{ "mario_t", MARIO_T_SHEETS, mario_t_sheet_first, mario_t_frames, NOZZLE_T },
	{ "luigi_r", LUIGI_R_SHEETS, luigi_r_sheet_first, luigi_r_frames, NOZZLE_LR },
	{ "luigi_t", LUIGI_T_SHEETS, luigi_t_sheet_first, luigi_t_frames, NOZZLE_LT },
};

// the kind of an image of currentImage(), or -1
static int nozzleKindOf(int image)
{
	if (image >= NOZZLE_LT && image < NOZZLE_END)
		return 3;
	if (image >= NOZZLE_LR && image < NOZZLE_LT)
		return 2;
	if (image >= NOZZLE_T && image < LUIGI_IMG)
		return 1;
	if (image >= NOZZLE_R && image < NOZZLE_T)
		return 0;
	return -1;
}

static void freeNozzleSheets(void)
{
	for (int i = 0; i < NOZZLE_SHEETS; i++) {
		if (nozzleSheets[i])
			C2D_SpriteSheetFree(nozzleSheets[i]);
		nozzleSheets[i] = NULL;
	}
	nozzleSheetKind = -1;
}

void marioExit(void)
{
	if (idleSheet)
		C2D_SpriteSheetFree(idleSheet);
	if (lidleSheet)
		C2D_SpriteSheetFree(lidleSheet);
	idleSheet = lidleSheet = NULL;
	if (luigiSheet)
		C2D_SpriteSheetFree(luigiSheet);
	luigiSheet = NULL;
	freeNozzleSheets();
	nozzleFailed = -1;
}

// v1.0.0: the player's atlases are loaded while a room starts (the screen still
// covered), not on the first frame that draws them: Luigi's is 4 MB, too big
// to be read ahead (readahead.c)
void marioLoadPlayer(void)
{
	if (game.luigi && !luigiSheet)
		luigiSheet = C2D_SpriteSheetLoad("romfs:/gfx/luigi.t3x");
	if (game.luigi && !lidleSheet)
		lidleSheet = C2D_SpriteSheetLoad("romfs:/gfx/lidle.t3x");
	if (!game.luigi && !idleSheet)
		idleSheet = C2D_SpriteSheetLoad("romfs:/gfx/idle.t3x");
	sfxLoadLuigi();
}

// the last time a nozzle's atlases were loaded (the bottom screen): how long it
// took, and how many of them had been read ahead
static int nozzleMs, nozzleReady, nozzleCount;

// When the memory is short, a failed load isn't tried again on every frame
// (that read the romfs 60 times a second, in Sinking Sand Land with the Turbo)
static bool loadNozzleSheets(int kind)
{
	if (nozzleSheetKind == kind)
		return true;
	if (nozzleFailed == kind)
		return false;
	u64 t0 = osGetTime();
	freeNozzleSheets();
	nozzleReady = 0;
	nozzleCount = nozzleKinds[kind].sheets;
	for (int i = 0; i < nozzleKinds[kind].sheets; i++) {
		char path[32];
		snprintf(path, sizeof(path), "romfs:/gfx/%s%d.t3x", nozzleKinds[kind].name, i);
		nozzleReady += aheadReady(path);
		nozzleSheets[i] = C2D_SpriteSheetLoad(path);
		if (!nozzleSheets[i]) {
			freeNozzleSheets();
			nozzleFailed = kind;
			nozzleMs = (int)(osGetTime() - t0);
			return false;
		}
	}
	nozzleSheetKind = kind;
	nozzleMs = (int)(osGetTime() - t0);
	return true;
}

void marioNozzleLoadStats(int *ms, int *ready, int *count)
{
	*ms = nozzleMs;
	*ready = nozzleReady;
	*count = nozzleCount;
}

// v1.0.0: the Rocket's or the Turbo's atlases (3 of 1 MB) are read ahead while
// they may soon be worn, so that putting the nozzle on doesn't stop the game to
// read them: f is a nozzle (FLUDD_ROCKET or FLUDD_TURBO; the others need none)
void marioWantNozzle(int f)
{
	if (f != FLUDD_ROCKET && f != FLUDD_TURBO)
		return;
	int kind = (game.luigi ? 2 : 0) + (f == FLUDD_TURBO);
	if (kind == nozzleSheetKind || kind == nozzleFailed)
		return;
	for (int i = 0; i < nozzleKinds[kind].sheets; i++) {
		char path[32];
		snprintf(path, sizeof(path), "romfs:/gfx/%s%d.t3x", nozzleKinds[kind].name, i);
		if (!aheadLive(path))
			aheadWant(path, LOAD_IDLE);
	}
}

// image i of the kind's frames (mario_r_frames...), once loaded
static C2D_Image nozzleImage(int kind, int i)
{
	const u16 *first = nozzleKinds[kind].first;
	int k = 0;
	while (i >= first[k + 1])
		k++;
	return C2D_SpriteSheetGetImage(nozzleSheets[k], i - first[k]);
}

// "Rocket WaterBlast", which Mario Main puts in front of Mario on R1 to R4 and the swimming frames
static void drawRocketJet(const Mario *m, float x, float y, float rot)
{
	if (m->shownFludd != FLUDD_ROCKET || m->shownAction != ACT_NONE || m->rocketFrame < 1 || m->rocketFrame > 24)
		return;
	static const float movedM[7][2] = { {0, 0}, {0, 0}, {0, 0}, {ROCKET_JET_AIR_UP}, {ROCKET_JET_AIR_DOWN},
	                                    {ROCKET_JET_SWIM1}, {ROCKET_JET_SWIM2} };
	static const float movedL[7][2] = { {0, 0}, {0, 0}, {0, 0}, {LUIGI_ROCKET_JET_AIR_UP}, {LUIGI_ROCKET_JET_AIR_DOWN},
	                                    {LUIGI_ROCKET_JET_SWIM1}, {LUIGI_ROCKET_JET_SWIM2} };
	const float (*moved)[2] = game.luigi ? movedL : movedM;
	int fr = m->shownFrame >= 1 && m->shownFrame <= 6 ? m->shownFrame : 0;
	// the charge's lines, over the clip's (empty) frames
	static const float originM[2] = {ROCKET_JET_ORIGIN}, originL[2] = {LUIGI_ROCKET_JET_ORIGIN};
	const float *origin = game.luigi ? originL : originM;
	float cr = cosf(rot / DEG), sr = sinf(rot / DEG);
	for (int i = 0; i < chargeLineCount; i++) {
		if (chargeLines[i].frame < 10)
			continue;
		float t = (chargeLines[i].frame - 10) / 4.0f;
		float a = chargeLines[i].rot / DEG, ca = cosf(a), sa = sinf(a);
		float p[2][2];
		for (int k = 0; k < 2; k++) {
			float ly = k ? -53.5f + 35 * t : -27.5f + 20 * t;
			// turned in the clip, placed in Mario Main, mirrored, turned with Mario
			float px = origin[0] + moved[fr][0] - ly * sa, py = origin[1] + moved[fr][1] + ly * ca;
			if (m->facing < 0)
				px = -px;
			p[k][0] = x + px * cr - py * sr;
			p[k][1] = y + px * sr + py * cr;
		}
		u32 c = C2D_Color32(1, 1, 1, (u8)(t * 255));
		C2D_DrawLine(p[0][0], p[0][1], c, p[1][0], p[1][1], c, 1, 0.5f);
	}
	int kind = game.luigi ? 2 : 0;
	int image = (game.luigi ? luigi_rocket_jet : mario_rocket_jet)[m->rocketFrame - 1];
	if (image < 0 || !loadNozzleSheets(kind))
		return;
	const SpriteFrame *sf = &nozzleKinds[kind].frames[image];
	C2D_Image img = nozzleImage(kind, sf->image);
	float w = img.subtex->width, h = img.subtex->height;
	float ox = sf->x + moved[fr][0], oy = sf->y + moved[fr][1];
	C2D_DrawParams p = {
		{ x, y, m->facing > 0 ? w : -w, h },
		{ m->facing > 0 ? -ox : ox + w, -oy },
		0.5f,
		rot / DEG,
	};
	C2D_DrawImage(img, &p, NULL);
}

#define IDLE_LUIGI 1024
// a frame of the idle atlas (or of Luigi's, from IDLE_LUIGI), or -1
static int idleImage(const Mario *m)
{
	if (game.luigi) { // his own atlas (luigi_idle_sprites.h): IDLE_LUIGI plus the image
		if (m->shownAction == ACT_SLEEP)
			return IDLE_LUIGI + lidle_anim_sleep[m->clipFrame < LIDLE_SLEEP_FRAMES ? m->clipFrame : LIDLE_SLEEP_FRAMES - 1];
		if (m->shownAction != ACT_NONE || m->shownFludd != FLUDD_NONE || m->idleClip < 0 ||
		    !(m->shownFrame == 1 || m->shownFrame == 2))
			return -1;
		return IDLE_LUIGI + (m->idleClip == 1 ? lidle_anim_tired[m->idleFrame] : lidle_anim_idle[m->idleFrame]);
	}
	if (m->shownAction == ACT_SLEEP)
		return idle_anim_sleep[m->clipFrame < IDLE_SLEEP_FRAMES ? m->clipFrame : IDLE_SLEEP_FRAMES - 1];
	if (m->shownAction != ACT_NONE || m->shownFludd != FLUDD_NONE || m->idleClip < 0 ||
	    !(m->shownFrame == 1 || m->shownFrame == 2))
		return -1;
	return m->idleClip == 1 ? idle_anim_tired[m->idleFrame] : idle_anim_idle[m->idleFrame];
}

static float drawFade = 1;

void marioSetFade(float fade)
{
	drawFade = fade;
}

void marioDrawPose(C2D_SpriteSheet sheet, bool air, float x, float y, int facing, float scale, float alpha)
{
	if (!sheet)
		return;
	// "Mario (none) Standing Clips", or "Overworld - Mario Jump - 5" (the first air image);
	// Luigi's from his own atlas (CurrentPlayer: his Respawn and his star select)
	const SpriteFrame *sf = &mario_frames[air ? mario_anim_air_up[0] : mario_anim_walk[0]];
	if (game.luigi) {
		if (!luigiSheet)
			luigiSheet = C2D_SpriteSheetLoad("romfs:/gfx/luigi.t3x");
		if (luigiSheet) {
			sheet = luigiSheet;
			sf = &luigi_frames[air ? luigi_anim_air_up[0] : luigi_anim_walk[0]];
		}
	}
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, sf->image);
	float w = img.subtex->width * scale, h = img.subtex->height * scale;
	C2D_DrawParams p = {
		{ floorf(x), floorf(y), facing > 0 ? w : -w, h },
		{ facing > 0 ? -sf->x * scale : sf->x * scale + w, -sf->y * scale },
		0.5f, 0
	};
	if (alpha >= 1) {
		C2D_DrawImage(img, &p, NULL);
	} else if (alpha > 0) {
		C2D_ImageTint t;
		C2D_AlphaImageTint(&t, alpha);
		C2D_DrawImage(img, &p, &t);
	}
}

static C2D_SpriteSheet faintSheet;

static void drawFaint(const Mario *m, float camX, float camY)
{
	if (!faintSheet)
		faintSheet = C2D_SpriteSheetLoad("romfs:/gfx/faint.t3x");
	if (!faintSheet)
		return;
	int f = m->clipFrame;
	float x = floorf(m->faintX - camX), y = floorf(m->faintY - camY);
	if (f < 16) {
		const FaintFrame *ff = &faint_frames[f];
		C2D_DrawImageAt(C2D_SpriteSheetGetImage(faintSheet, ff->image), x + ff->x, y + ff->y, 0.5f, NULL, 1, 1);
		return;
	}
	// "Mario Surprized Animation": 3 frames of each picture, turning around its place
	const FaintFrame *ff = &faint_thrown[((f - 16) / 3) % 2];
	C2D_Image img = C2D_SpriteSheetGetImage(faintSheet, ff->image);
	C2D_DrawParams p = {
		{ x + FAINT_THROWN_X, y + FAINT_THROWN_Y + m->faintDy, img.subtex->width, img.subtex->height },
		{ FAINT_THROWN_X - ff->x, FAINT_THROWN_Y - ff->y },
		0.5f,
		m->faintRot / DEG,
	};
	C2D_DrawImage(img, &p, NULL);
}

// "Luigi (none) Star" frame f (0-2), or "Luigi Got Key" frame f - 3 (3-4), with his feet
// at (x, y) on the screen; flip -1: facing right
void marioDrawLuigiStar(int f, float x, float y, float flip)
{
	if (!luigiSheet)
		luigiSheet = C2D_SpriteSheetLoad("romfs:/gfx/luigi.t3x");
	if (!luigiSheet || f < 0 || f > 4)
		return;
	const SpriteFrame *sf = &luigi_x_frames[(f < 3 ? luigi_anim_star[f] : luigi_anim_gotkey[f - 3]) - LUIGI_X_FIRST];
	C2D_Image img = C2D_SpriteSheetGetImage(luigiSheet, sf->image);
	float w = img.subtex->width, h = img.subtex->height;
	C2D_DrawParams p = { { x, y, flip > 0 ? w : -w, h }, { flip > 0 ? -sf->x : sf->x + w, -sf->y }, 0.5f, 0 };
	C2D_DrawImage(img, &p, NULL);
}

// Metal Mario's BevelFilter (distance 2, angle 45, blur 1, white light and black
// shadow, inside): the screen's alpha is made the mask "Mario here but not 2 px
// up-left" (then "not down-right"), and a white rectangle is added through it
// (then a black one multiplied). Like 5-1's water arches (lavaland.c).
static void drawBevel(C2D_Image img, const C2D_DrawParams *p)
{
	const float d = 1.41f; // 2 px at 45 degrees
	float r = hypotf(p->pos.w, p->pos.h) + 4;
	C2D_ImageTint solid;
	C2D_PlainImageTint(&solid, C2D_Color32(255, 255, 255, 255), 0);
	for (int k = 0; k < 2; k++) {
		C2D_Flush();
		C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALPHA);
		// dstA = 1, then times (1 - Mario), then + Mario moved away from the edge lit
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ZERO, GPU_ONE, GPU_ONE, GPU_ZERO);
		C2D_DrawRectSolid(p->pos.x - r, p->pos.y - r, 0.5f, 2 * r, 2 * r, C2D_Color32(0, 0, 0, 255));
		C2D_Flush();
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ZERO, GPU_ONE, GPU_ZERO, GPU_ONE_MINUS_SRC_ALPHA);
		C2D_DrawImage(img, p, &solid);
		C2D_Flush();
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ZERO, GPU_ONE, GPU_ONE, GPU_ONE);
		C2D_DrawParams q = *p;
		q.pos.x += k ? -d : d;
		q.pos.y += k ? -d : d;
		C2D_DrawImage(img, &q, &solid);
		C2D_Flush();
		C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_RED | GPU_WRITE_GREEN | GPU_WRITE_BLUE);
		if (k == 0) // the light: + white where dstA is 0
			C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE_MINUS_DST_ALPHA, GPU_ONE, GPU_ZERO, GPU_ONE);
		else        // the shadow: the screen times dstA
			C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ZERO, GPU_DST_ALPHA, GPU_ZERO, GPU_ONE);
		C2D_DrawRectSolid(p->pos.x - r, p->pos.y - r, 0.5f, 2 * r, 2 * r, C2D_Color32(255, 255, 255, 255));
		C2D_Flush();
	}
	// citro2d's own state back
	C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
}

void marioDraw(const Mario *m, C2D_SpriteSheet sheet, float alpha, float camX, float camY)
{
	if (m->shownAction == ACT_FAINT && !game.luigi) {
		drawFaint(m, camX, camY);
		return;
	}
	if (m->shownAction == ACT_WARP || m->shownAction == ACT_PIPE || m->shownAction == ACT_STAR || m->shownAction == ACT_DIVESPIN ||
	    m->shownAction == ACT_CINEMA || m->shownAction == ACT_JUMPSPIN)
		return; // the "none" frame is empty; stars.c draws the Star clip
	// the wing cap's frames come after those of mario_sprites.h in the atlas, then the Sling Star's and the Toads' talk
	int image = currentImage(m);
	C2D_SpriteSheet body = sheet; // the jets and the wings stay in Mario's own atlas
	int nozzle = -1;              // or drawn from the Rocket's or the Turbo's atlases (a kind)
	const SpriteFrame *sf = NULL;
	int kind = nozzleKindOf(image);
	if (kind >= 0) {
		if (loadNozzleSheets(kind)) {
			sf = &nozzleKinds[kind].frames[image - nozzleKinds[kind].base];
			nozzle = kind;
		} else {
			image = IMG(h_walk, 0);
		}
	}
	if (!sf && image >= LUIGI_IMG) {
		if (!luigiSheet)
			luigiSheet = C2D_SpriteSheetLoad("romfs:/gfx/luigi.t3x");
		if (luigiSheet) {
			int i = image - LUIGI_IMG;
			sf = i >= LUIGI_X_FIRST ? &luigi_x_frames[i - LUIGI_X_FIRST] : &luigi_frames[i];
			body = luigiSheet;
		} else {
			image = mario_anim_walk[0];
		}
	}
	if (!sf)
		sf = image >= LAVA_FIRST ? &lava_frames[image - LAVA_FIRST] :
		     image >= SWIM_FIRST ? &swim_frames[image - SWIM_FIRST] :
		     image >= TALK_FIRST ? &talk_frames[image - TALK_FIRST] :
		     image >= SLING_FIRST ? &sling_frames[image - SLING_FIRST] :
		     image >= WING_FIRST ? &wing_frames[image - WING_FIRST] : &mario_frames[image];
	int idle = idleImage(m);
	if (idle >= IDLE_LUIGI) {
		if (!lidleSheet)
			lidleSheet = C2D_SpriteSheetLoad("romfs:/gfx/lidle.t3x");
		if (lidleSheet) {
			sf = &lidle_frames[idle - IDLE_LUIGI];
			body = lidleSheet;
			nozzle = -1;
		} else {
			idle = -1;
		}
	} else {
		if (idle >= 0 && !idleSheet)
			idleSheet = C2D_SpriteSheetLoad("romfs:/gfx/idle.t3x");
		if (idle >= 0 && idleSheet) {
			sf = &idle_frames[idle];
			body = idleSheet;
			nozzle = -1;
		}
	}

	C2D_Image img = nozzle >= 0 ? nozzleImage(nozzle, sf->image) : C2D_SpriteSheetGetImage(body, sf->image);
	float w = img.subtex->width, h = img.subtex->height;
	float x = floorf(m->prevX + (m->x - m->prevX) * alpha - camX);
	float y = floorf(m->prevY + (m->y - m->prevY) * alpha - camY);

	// don't interpolate through a full turn when a dive wraps its angle
	float rot = m->rotation;
	if (fabsf(m->rotation - m->prevRotation) < 90)
		rot = m->prevRotation + (m->rotation - m->prevRotation) * alpha;

	// "Mario Flying" turns around its own origin, not Mario's feet
	if (m->shownAction == ACT_FLY) {
		float pivX = game.luigi ? LUIGI_FLY_PIVOT_X : MARIO_FLY_PIVOT_X;
		float px = m->facing > 0 ? pivX : -pivX, py = game.luigi ? LUIGI_FLY_PIVOT_Y : MARIO_FLY_PIVOT_Y;
		float cr = cosf(rot / DEG), sr = sinf(rot / DEG);
		x += cr * px - sr * py;
		y += sr * px + cr * py;
		rot += (m->facing > 0 ? -m->flyRot : m->flyRot) * DEG; // _rotation = -radiansToAngle(rot)
	}
	bool wings = idle < 0;
	if (wings)
		drawWings(m, sheet, false, x, y, rot);
	drawJets(m, sheet, false, x, y, rot);

	// citro2d mirrors the texture for a negative width but keeps the quad in place,
	// so the pivot moves to the other side when facing right
	C2D_DrawParams p = {
		{ x, y, m->facing > 0 ? w : -w, h },
		{ m->facing > 0 ? -sf->x : sf->x + w, -sf->y },
		0.5f,
		rot / DEG,
	};
	if (m->shownAction == ACT_SQUISH) {
		// "Mario Squish Animation": the standing clip at (-3, ty) with _yscale d,
		// against (-3, 12) at 100% when standing
		static const float d[14] = { 0.643f, 0.512f, 0.381f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f,
		                             0.25f, 0.4375f, 0.625f, 0.8125f, 1.0f, 1.0f };
		static const float ty[14] = { 14, 14.33f, 14.67f, 15, 15, 15, 15, 15, 15, 14.25f, 13.5f, 12.75f, 12, 12 };
		int f = m->clipFrame < 14 ? m->clipFrame : 13;
		p.pos.y = y + ty[f] - 12 * d[f];
		p.pos.h = h * d[f];
		p.center.y = -sf->y * d[f];
	} else if (m->yscale < 100) {
		// Char._yscale (Squish Code), from his feet
		float ys = fmaxf(m->yscale, 0) / 100;
		p.pos.h *= ys;
		p.center.y *= ys;
	}
	// blinking after a hit: charClip.frame._alpha is 20 every third tick, 70 otherwise
	// and Char._alpha 50 with the vanish cap
	C2D_ImageTint tint;
	float a = m->blink > 0 ? (m->blink % 3 == 0 ? 0.2f : 0.7f) : 1;
	if (powerupsInvisibleShown())
		a *= 0.5f;
	a *= drawFade;
	int glow = powerupsGlow();
	if (glow) {
		// the GlowFilter (blur 3, strength 3): the frame in its color, a little
		// to each side, under him
		C2D_ImageTint g;
		C2D_PlainImageTint(&g, glow == 1 ? C2D_Color32(0, 0, 255, (u8)(200 * a)) : C2D_Color32(255, 255, 255, (u8)(220 * a)), 1);
		static const float d[8][2] = { {-2, 0}, {2, 0}, {0, -2}, {0, 2}, {-1.5f, -1.5f}, {1.5f, -1.5f}, {-1.5f, 1.5f}, {1.5f, 1.5f} };
		for (int k = 0; k < 8; k++) {
			C2D_DrawParams q = p;
			q.pos.x += d[k][0];
			q.pos.y += d[k][1];
			C2D_DrawImage(img, &q, &g);
		}
	}
	if (powerupsMetalShown()) {
		// Char frame 2: charClip's AdjustColorFilter (brightness 40, contrast -51,
		// saturation -100) is grey = 0.49 * luma + 52 (out of 255): the luma times
		// 157, then white at 52/255 over it (0.796 * 157 = 125 = 0.49 * 255), then
		// its BevelFilter (distance 2, blur 1)
		C2D_PlainImageTint(&tint, C2D_Color32(157, 157, 157, (u8)(255 * a)), 1);
		C2D_SetTintMode(C2D_TintLuma);
		C2D_DrawImage(img, &p, &tint);
		C2D_SetTintMode(C2D_TintSolid);
		C2D_PlainImageTint(&tint, C2D_Color32(255, 255, 255, (u8)(52 * a)), 1);
		C2D_DrawImage(img, &p, &tint);
		if (a > 0.99f)
			drawBevel(img, &p);
	} else {
		if (a < 1)
			C2D_AlphaImageTint(&tint, a);
		C2D_DrawImage(img, &p, a < 1 ? &tint : NULL);
	}

	drawRocketJet(m, x, y, rot);
	drawJets(m, sheet, true, x, y, rot);
	if (wings)
		drawWings(m, sheet, true, x, y, rot);
}

// The frame of Mario Main that's showing, as an index from 0 ("H1" is 21...)
static int mainFrame(const Mario *m)
{
	bool h = m->shownFludd != FLUDD_NONE;
	switch (m->shownAction) {
	case ACT_NONE:
		if (m->shownFrame >= 5) // "swim1", "swim2"
			return (h ? 26 : 4) + m->shownFrame;
		return m->shownFrame < 1 ? 0 : (h ? 20 : -1) + m->shownFrame;
	case ACT_DROWN:     return 90;
	case ACT_LAVA:      return 68;
	case ACT_DIVE:      return h ? 25 : 4;
	case ACT_DIVEFLIP:  return h ? 26 : 5;
	case ACT_BACKFLIP:  return h ? 27 : 6;
	case ACT_FRONTFLIP: return h ? 28 : 7;
	case ACT_SPIN:      return h ? 30 : 8;
	case ACT_HURT1:     return 60;
	case ACT_HURT2:     return 61;
	case ACT_HURT3:     return 62;
	case ACT_LAND:      return 63;
	case ACT_EJUMP:     return 64;
	case ACT_SIGN:      return 72;
	case ACT_TALK:      return 73;
	case ACT_SLEEP:     return 65;
	case ACT_SQUISH:    return 81;
	case ACT_WARP:      return 93;
	case ACT_PIPE:      return 93;
	case ACT_STAR:      return 93; // no body, feet or head to touch anything
	case ACT_DIVESPIN:  return 93;
	case ACT_JUMPSPIN:  return 93; // "Mario Jump Spin" has no body
	case ACT_FAINT:     return 93; // "Faint", from "nes": empty
	case ACT_CINEMA:    return 72;
	case ACT_RUN:       return 66;
	case ACT_GROUND:    return 67;
	case ACT_FLY:       return 71; // "Flying": a small body box, no feet
	case ACT_SLING:     return 69;
	}
	return 0;
}

// An instance of "Lineless Movieclip" (56.5 pixels square, origin at the middle
// of its bottom edge) in Mario Main, through the charClip matrix (1, 1.00116, ty -3;
// Luigi Main's is at ty 0) and Char's _xscale and _rotation, as a bounding box
static void linelessBox(const Mario *m, float a, float d, float tx, float ty, bool rotate,
                        float *x0, float *y0, float *x1, float *y1)
{
	float bx0 = tx - 28.25f * a, bx1 = tx + 28.25f * a;
	float up = game.luigi ? 0 : 3;
	float by0 = (ty - 56.5f * d) * 1.00116f - up, by1 = ty * 1.00116f - up;

	float rot = rotate ? m->rotation / DEG : 0;
	float c = cosf(rot), s = sinf(rot);
	float cx[4] = { bx0, bx1, bx1, bx0 }, cy[4] = { by0, by0, by1, by1 };
	*x0 = *y0 = 1e9f;
	*x1 = *y1 = -1e9f;
	for (int i = 0; i < 4; i++) {
		float px = cx[i] * (m->facing > 0 ? 1 : -1), py = cy[i];
		float rx = px * c - py * s + m->x, ry = px * s + py * c + m->y;
		*x0 = fminf(*x0, rx); *x1 = fmaxf(*x1, rx);
		*y0 = fminf(*y0, ry); *y1 = fmaxf(*y1, ry);
	}
}

// "body" in Mario Main: a different size while diving or hurt, missing on some
// frames (EJump among them)
bool marioBodyBox(const Mario *m, float *x0, float *y0, float *x1, float *y1)
{
	int f = mainFrame(m);
	// the dive's angle belongs to its clip, not to Char
	if (f == 4 || f == 25 || f == 38 || f == 51) {
		linelessBox(m, 0.4831f, 0.2655f, 3.4f, -1.2f, false, x0, y0, x1, y1);
		return true;
	}
	if (f == 61 || f == 62 || f == 65) {
		linelessBox(m, 0.6242f, 0.3346f, -3.65f, -0.2f, true, x0, y0, x1, y1);
		return true;
	}
	// "Flying": a small one, turned with him (Luigi Main has none there)
	if (f == 71 && !game.luigi) {
		linelessBox(m, 0.354f, 0.354f, 1.4f, 1.3f, true, x0, y0, x1, y1);
		return true;
	}
	if (f == 11 || f == 12 || f == 20 || f == 33 || f == 46 || f == 59 || f == 64 || f > 69) {
		*x0 = *y0 = 1e9f;
		*x1 = *y1 = -1e9f;
		return false;
	}
	linelessBox(m, 0.4831f, 0.6159f, 3.35f, 6.75f, true, x0, y0, x1, y1);
	return true;
}

bool marioFeetBox(const Mario *m, float *x0, float *y0, float *x1, float *y1)
{
	int f = mainFrame(m);
	if (f == 61 || f == 62 || f == 65) {
		linelessBox(m, 0.5892f, 0.2336f, -2.65f, 3.55f, true, x0, y0, x1, y1);
		return true;
	}
	if (f == 11 || f == 12 || f == 20 || f == 33 || f == 46 || f == 59 || f > 69) {
		*x0 = *y0 = 1e9f;
		*x1 = *y1 = -1e9f;
		return false;
	}
	linelessBox(m, 0.4831f, 0.2619f, 1.35f, 3.35f, true, x0, y0, x1, y1);
	return true;
}

// "head": on top of him, lower in the hurt clips that knock him down
bool marioHeadBox(const Mario *m, float *x0, float *y0, float *x1, float *y1)
{
	int f = mainFrame(m);
	if (f == 11 || f == 12 || f == 20 || f == 33 || f == 46 || f == 59 || f > 69) {
		*x0 = *y0 = 1e9f;
		*x1 = *y1 = -1e9f;
		return false;
	}
	bool low = f == 61 || f == 62 || f == 65;
	float ty = low ? -14.1f : -24.1f;
	if (game.luigi) // Luigi Main's head is 5 higher
		ty -= 5;
	linelessBox(m, 0.3539f, 0.2123f, low ? -6.6f : 1.4f, ty, true, x0, y0, x1, y1);
	return true;
}

bool marioFeet2Box(const Mario *m, float *x0, float *y0, float *x1, float *y1)
{
	int f = mainFrame(m);
	if (f == 11 || f == 12 || f == 20 || f == 33 || f == 46 || f == 59 || f > 69) {
		*x0 = *y0 = 1e9f;
		*x1 = *y1 = -1e9f;
		return false;
	}
	float a = f <= 10 ? 0.0938f : 0.2001f;
	float ty = f == 61 || f == 62 || f == 65 ? 1.4f : 3.4f;
	linelessBox(m, a, 0.1909f, 1.25f, ty, true, x0, y0, x1, y1);
	return true;
}

// "Mario Wait WaterBlast" frames 2-5: the size of each jet image (frame 1 is empty,
// and an empty clip touches nothing)
static const JetFrame *currentJets(const Mario *m);
static const float jetWidth[4] = { 14, 21, 33, 43 }, jetHeight = 20;

int marioWaterBoxes(const Mario *m, float box[][4])
{
	int n = 0;
	float s[4];
	if (marioSpinBox(m, &s[0], &s[1], &s[2], &s[3])) {
		for (int i = 0; i < 4; i++)
			box[n][i] = s[i];
		n++;
	}
	const JetFrame *jf = currentJets(m);
	if (!jf)
		return n;
	const SpriteFrame *sf = &mario_frames[mario_anim_jet[m->jetFrame - 2]];
	float w = jetWidth[m->jetFrame - 2];
	float cr = cosf(m->rotation / DEG), sr = sinf(m->rotation / DEG);
	float flip = m->facing > 0 ? 1 : -1;
	for (int i = 0; i < jf->count && n < MAX_WATER_BOXES; i++) {
		// the same matrix as drawJets, to the room
		const JetPlacement *j = &jf->jets[i];
		float a = flip * j->a, b = j->b, c = flip * j->c, d = j->d;
		float tx = flip * j->tx, ty = j->ty;
		float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
		for (int k = 0; k < 4; k++) {
			float px = sf->x + (k & 1 ? w : 0), py = sf->y + (k & 2 ? jetHeight : 0);
			float jx = a * px + c * py + tx, jy = b * px + d * py + ty;
			float x = cr * jx - sr * jy + m->x, y = sr * jx + cr * jy + m->y;
			x0 = fminf(x0, x); x1 = fmaxf(x1, x);
			y0 = fminf(y0, y); y1 = fmaxf(y1, y);
		}
		box[n][0] = x0; box[n][1] = y0; box[n][2] = x1; box[n][3] = y1;
		n++;
	}
	return n;
}

bool marioWaterHits(const Mario *m, const float box[4])
{
	float w[MAX_WATER_BOXES][4];
	int n = marioWaterBoxes(m, w);
	for (int i = 0; i < n; i++)
		if (box[0] <= w[i][2] && box[2] >= w[i][0] && box[1] <= w[i][3] && box[3] >= w[i][1])
			return true;
	return false;
}

void marioWaterPush(const Mario *m, float ex, float scale, float *xspeed)
{
	if (m->action == ACT_SPIN) {
		*xspeed *= 0.7f;
		*xspeed += (m->x > ex ? -20 : 20) / scale;
		return;
	}
	// Fluddpow == "T" || (Fluddpow == "H" && Dive): pushed by 6 the way his back is
	// turned (the Turbo's jet, the hover's in a dive); otherwise by 3 the other way
	bool away = m->fludd == FLUDD_TURBO || (m->fludd == FLUDD_HOVER && m->action == ACT_DIVE);
	*xspeed *= 0.9f;
	if (m->facing > 0)
		*xspeed += (away ? 6 : -3) / scale;
	else
		*xspeed += (away ? -6 : 3) / scale;
}

// "water" in the spin clip ("frame", at 0.35, -0.6 in Mario Main): on its frames
// 0-39 only (0-38 with a nozzle), the fast spin (charClip.speed > 10); the slow
// one plays frames 40-79, which have none
bool marioSpinBox(const Mario *m, float *x0, float *y0, float *x1, float *y1)
{
	// Luigi's ("Luigi (None) Spin Attack", at -0.1, -2 in Luigi Main) is the same clip
	// with or without FLUDD
	if (m->shownAction != ACT_SPIN || m->clipFrame >= (m->fludd == FLUDD_NONE || game.luigi ? 40 : 39)) {
		*x0 = *y0 = 1e9f;
		*x1 = *y1 = -1e9f;
		return false;
	}
	if (game.luigi)
		linelessBox(m, 1.3099f, 0.6371f, 1 - 0.1f, 5 - 2, true, x0, y0, x1, y1);
	else
		linelessBox(m, 1.3099f, 0.6371f, 1 + 0.35f, 5 - 0.6f, true, x0, y0, x1, y1);
	return true;
}

bool marioTurboDash(const Mario *m, float minSpeed)
{
	return fabsf(m->xspeed) >= minSpeed && fluddHeld && m->power >= 100 && m->water > 0 && m->fludd == FLUDD_TURBO;
}
