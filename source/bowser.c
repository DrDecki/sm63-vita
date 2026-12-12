// Bowser in Bowser's Trap (8-E2-2, "Bowser Code" with difficulty = 1):
// - his cinema (two CinemaMessages once Mario has landed), then the fight;
// - the fight: he stands, steps towards Mario, turns, breathes fireballs
//   ("BowserFire1") and a flame on the ground, jumps; Mario stands on his
//   back ("BowserGround" in Platforms);
// - a dive into his tail on the ground grabs it ("DiveSpin"): Mario swings him
//   around, faster with Left and Right, and throws him with R (KeySPACE) or
//   once he's slowed down; thrown onto one of the two "Bowsers Trap Bomb", he
//   loses a HP; out of the arena, he jumps back in;
// - with no HP left: his last message, he falls, BackGFX shows the key coming
//   down ("Bowser Key A"), then the "Bowser Key" to pick up ("Mario got Key",
//   in stars.c).
// Bowser's last fight (8-16, difficulty 3) has no messages; Mario jumps up with
// Bowser's tail ("JumpSpin") and throws him at one of five bombs turning around
// the arena; the third one sends the game to the "Ending" film.
// Places are those of the ActionScript code: the room's origin at 0, 0, where
// BackGFX and FrontGFX are. _xscale > 0 (dir 1) is facing left, like Mario.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "bowser.h"
#include "camera.h"
#include "cinema.h"
#include "collision.h"
#include "game.h"
#include "movie.h"
#include "mariocinema.h"
#include "music.h"
#include "params.h"
#include "sfx.h"
#include "stars.h"
#include "bowser_sprites.h"
#include "king.h"

#define FRAMERATE 32
#define WIDE 60
#define TALL 60
#define MAX_FIRES 16
#define BOMBS 5
#define CINE_END 99 // cine: end() running

typedef enum {
	AF_STEP, AF_TURN, AF_HURT, AF_RECOVER, AF_FIRE1, AF_FIRE1AIR, AF_FIRE2, AF_FIRE2AIR, AF_FIRE3AIR,
	AF_SPIN, AF_SHOCKWAVE, AF_TOSSED, AF_JUMPING, AF_COUNT
} Attack;
// what the Bowser Clip shows: its frames 1, 3, 4, then the attacks
enum { L_STANCE = AF_COUNT, L_RISE, L_FALL };

typedef enum { FB_FLY, FB_SMALL, FB_GROUND, FB_LARGE } FireState;

typedef struct {
	bool on;
	FireState state;
	float x, y, xspeed, yspeed, rotation, speed;
	bool bounce, small;
	int bouncecount, count, frame;
	int clip; // clip.gotoAndStop(frame): 1 orange (no frame given), 2 purple
} Fire;

typedef struct {
	float x, y, scale;
	int frame, count;  // "Bowsers Trap Bomb": frame 0, or 1 ("large") for 30 frames
	int expl;          // its Nuke Explosion's frame
	// "Bowser Bomb GFX"
	float sin1, sin2, rot, size, alpha;
	int gfxFrame;      // 0 floating, then counting up while it explodes and comes back
	int n;             // 8-16: its number (bombgfx1 to 5, from 0), for its place on the circle
} Bomb;

static C2D_SpriteSheet sheets[BOWSER_SHEETS];
static bool on;
static int originX, originY;

static struct {
	float x, y, xspeed, yspeed, X;
	float dir;          // _xscale / 100
	int hp, frame;      // frame: 1 on the ground, 3 going up, 4 coming down
	bool attack;
	Attack af;
	int label, cf;      // what the clip shows, and the frame of that sub-clip
	int stanceF;
	int blink;
	float idlecount;
	bool air, shockwave, back;
	int randomnum;      // the sub-clips' own randomnum (count of fireballs)
	int code;           // 0: cinema, 1: the fight
	int cine;           // cinema: 0 Mario in the air, then the message number, CINE_END: end()
	int count;
	bool zLast;
	int ground;         // its BowserGround shape, -1 once taken off
	int defeat;         // recover frame 29: 0 not there, 1 waiting for the ground, 2 message, 3 counting
	bool defeated;      // FrontGFX.defeated
	bool camBowser;     // _root.Camcenter = Bowser
	int difficulty;     // 1 in 8-E2-2, 2 in 8-E5-4, 3 in 8-16 (Bowser's last fight: no messages)
	bool orb;           // difficulty 2's cinema: the clip on "Orb" ("Bowser Hold Orb")
	int orbF;           // its frame; it stops on 14 and 22
	int afterHP;        // 8-E5-4's BackGFX: frames since Bowser's HP got to 0
} b;

// 8-16 BackGFX: the bombs turn around its origin; endcount once Bowser has no HP
static float bombRot;
static int endcount;
static bool ending;

// "Mario Jump Spin" (8-16): its frame (0 to 28, it stops on 16 until thrown),
// _rotation, and the variables of its scripts
static struct {
	int frame, throwcount, stay;
	float rot, rotspeed;
} js;

static Fire fires[MAX_FIRES];
static Bomb bombs[BOMBS];
static int bombCount;

// BackGFX after the defeat: frames 3 to 108 show the key coming down, then the key
static struct {
	int frame;          // BackGFX's frame (2: waiting for "defeated")
	float y;
	int keyFrame;       // "Bowser Key": counts up from 0, gone at -1
	float rot1, rot2;
} back;

static bool holdMario;  // Controll = false
static bool camOn;      // _root.Camcenter = BackGFX.camCenter
static float camX, camY;

static float frand(void)
{
	return rand() / (RAND_MAX + 1.0f);
}

static int rnd(int n) // random(n)
{
	return rand() % n;
}

static bool boxes(const float a[4], const float c[4])
{
	return a[0] <= c[2] && a[2] >= c[0] && a[1] <= c[3] && a[3] >= c[1];
}

// a Lineless Movieclip (56.5 x 56.5, its bottom middle at 0, 0) scaled a x d at
// (tx, ty) of a clip at (x, y) turned by dir
static void lbox(float x, float y, float dir, float a, float d, float tx, float ty, float box[4])
{
	float cx = x + tx * dir;
	box[0] = cx - 28.25f * a;
	box[2] = cx + 28.25f * a;
	box[1] = y + ty - 56.5f * d;
	box[3] = y + ty;
}

// a Blank Movieclip (54 x 16 around 0, 0) scaled a x d at (x, y)
static void bbox(float x, float y, float a, float d, float box[4])
{
	box[0] = x - 27 * a;
	box[2] = x + 27 * a;
	box[1] = y - 8 * d;
	box[3] = y + 8 * d;
}

static bool any(float x, float y)
{
	return colSolid(x, y) || colSemi(x, y);
}

static void hit(Mario *m, int hp, int blink, float vy, float vx, int stun, int noise, bool down)
{
	marioHit(m, hp, blink, vy, vx, stun, noise, down);
}

// ---------- BowserFire1 ----------

static void addFire(float x, float y, float rotation, float speed, bool bounce, bool small, int clip)
{
	for (int i = 0; i < MAX_FIRES; i++) {
		Fire *f = &fires[i];
		if (f->on)
			continue;
		memset(f, 0, sizeof *f);
		f->on = true;
		f->x = x;
		f->y = y;
		f->rotation = rotation;
		f->speed = speed > 0 ? speed : 5 + frand() * 5;
		f->bounce = bounce;
		f->small = small;
		f->clip = clip;
		float r = rotation * (float)M_PI / 180;
		f->yspeed = -sinf(r) * f->speed;
		f->xspeed = -cosf(r) * f->speed;
		return;
	}
}

static void explode(Fire *f)
{
	f->rotation = 0;
	f->state = f->small ? FB_SMALL : FB_GROUND;
	f->count = 0;
	f->frame = 0;
	sfxPlay(SFX_EXPLOSION);
}

// hitwall(n): 0 the ground, 1 a wall on the right, 2 on the left, 3 a ceiling
static bool fireWall(Fire *f, int n)
{
	if (!f->bounce || f->bouncecount >= 3) {
		static const float rot[4] = {0, -90, 90, 180};
		f->rotation = rot[n];
		f->small = false; // explodesize "small" becomes "ground"
		explode(f);
		return true;
	}
	f->bouncecount += rnd(2) + 1;
	for (int i = 0; i < 100; i++) {
		if (n == 0 && (colSolid(f->x, f->y + 2) || colSemi(f->x, f->y + 3)))
			f->y--;
		else if (n == 1 && (colSolid(f->x + 7, f->y) || colSemi(f->x, f->y + 3)))
			f->x--;
		else if (n == 2 && (colSolid(f->x - 7, f->y) || colSemi(f->x, f->y + 3)))
			f->x++;
		else if (n == 3 && (colSolid(f->x, f->y - 12) || colSemi(f->x, f->y + 3)))
			f->y++;
		else
			break;
	}
	if (n == 0 || n == 3)
		f->yspeed = -f->yspeed * 0.7f;
	else if (n == 1)
		f->xspeed = -fabsf(f->xspeed * 0.7f);
	else
		f->xspeed = fabsf(f->xspeed * 0.7f);
	return false;
}

// the "body" of the explosions' clips, frame by frame (a, d, tx, ty; a = 0: none)
static const float smallBody[4] = {0.619f, 0.620f, 0, 18.4f};
static const float nukeBody[12][4] = {
	{0.265f, 0.266f, 0, 7.55f}, {0}, {0.619f, 0.620f, 0, 17.5f}, {0}, {1.150f, 1.150f, 0, 30.4f}, {0},
	{1.416f, 1.416f, 0, 37.85f}, {0}, {1.770f, 1.770f, 0, 45.7f}, {1.770f, 1.770f, 0, 45.7f},
	{1.770f, 1.770f, 0, 45.7f}, {1.770f, 1.770f, 0, 45.7f}};
static const float groundBody[10][4] = {
	{0.531f, 0.354f, -2, 10.15f}, {0}, {0.619f, 0.531f, -1, 10.15f}, {0}, {0.566f, 0.708f, -1, 8.15f}, {0},
	{0.566f, 0.796f, -1, 9.65f}, {0.566f, 0.796f, -1, 9.65f}, {0.566f, 0.796f, -1, 9.65f}, {0.566f, 0.796f, -1, 9.65f}};

static bool explosionHits(const Mario *m, const float *body, float x, float y)
{
	if (!body || body[0] == 0)
		return false;
	float box[4], mb[4];
	lbox(x, y, 1, body[0], body[1], body[2], body[3], box);
	return marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(box, mb);
}

static void fireUpdate(Fire *f, Mario *m)
{
	if (f->state != FB_FLY) {
		// "small", "ground" (the Ground Explosion 10 pixels up) or "large", 20 frames
		const float *body = NULL;
		float ey = f->y;
		if (f->state == FB_SMALL && f->frame < 12)
			body = smallBody;
		else if (f->state == FB_GROUND && f->frame < 10) {
			body = groundBody[f->frame];
			ey -= 10;
		} else if (f->state == FB_LARGE && f->frame < 12)
			body = nukeBody[f->frame];
		if (explosionHits(m, body, f->x, ey)) {
			float side = m->x > f->x ? 1 : -1;
			if (f->state == FB_SMALL)
				hit(m, 1, 90, -3, 5 * side, 7, HIT_VOICE, false);
			else if (f->state == FB_GROUND)
				hit(m, 1, 90, -13, 3 * side, 7, HIT_VOICE, false);
			else
				hit(m, 2, 90, -9, 9 * side, 7, HIT_VOICE, false);
		}
		f->frame++;
		if (++f->count > 20)
			f->on = false;
		return;
	}
	if (!f->bounce) {
		float r = f->rotation * (float)M_PI / 180;
		f->yspeed = -sinf(r) * f->speed;
		f->xspeed = -cosf(r) * f->speed;
	} else {
		f->yspeed = fminf(f->yspeed + marioGravity / 2, 10); // gravity / 2
		f->rotation = atan2f(-f->yspeed, -f->xspeed) * 180 / (float)M_PI;
	}
	int repeats = (int)floorf((fabsf(f->yspeed) + fabsf(f->xspeed)) / 8) + 1;
	for (int i = 0; i < repeats; i++) {
		if ((any(f->x, f->y) && fireWall(f, 0)) || (colSolid(f->x + 10, f->y - 5) && fireWall(f, 1)) ||
		    (colSolid(f->x - 10, f->y - 5) && fireWall(f, 2)) || (colSolid(f->x, f->y - 10) && fireWall(f, 3)))
			return;
		f->x += f->xspeed / repeats;
		f->y += f->yspeed / repeats;
	}
	// its body: a Lineless Movieclip 0.212 x 0.141 at (0, 4.05)
	float box[4], mb[4];
	lbox(f->x, f->y, 1, 0.212f, 0.141f, 0, 4.05f, box);
	if (marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(box, mb)) {
		explode(f);
		return;
	}
	f->count++;
	if (f->count > FRAMERATE * 30)
		f->on = false;
	else if (f->bounce && f->count > 96) // lifetime
		explode(f);
}

// ---------- Bowsers Trap Bomb ----------

static void bombExplode(Bomb *k)
{
	k->frame = 1;
	k->count = 0;
	k->expl = 0;
	k->gfxFrame = 1; // bomb.Explode()
	sfxPlay(SFX_EXPLOSION);
}

static void bombUpdate(Bomb *k, Mario *m)
{
	// Bowser Bomb GFX
	if (k->gfxFrame == 0) {
		k->rot += 0.3f;
		k->size = 80 + sinf(k->sin2) * 5;
		k->sin1 += 0.01f;
		k->sin2 += 0.015f;
	} else if (k->alpha > 0 && k->gfxFrame < 28) {
		k->size *= 1.1f;
		k->rot++;
		k->alpha -= 10;
		k->gfxFrame++;
		if (k->alpha <= 0) {
			k->alpha = 0;
			k->size = 50;
		}
	} else if (k->gfxFrame < 28) {
		k->gfxFrame++;
		if (k->gfxFrame == 28)
			k->alpha = 100;
	} else {
		k->rot += 3;
		k->size *= 1.05f;
		if (k->size >= 80) {
			// gotoAndPlay(1): its first frame's script again
			k->gfxFrame = 0;
			k->sin1 = k->sin2 = 0;
		}
	}
	float mb[4];
	bool body = marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]);
	if (k->frame == 0) {
		// a Blank Movieclip 0.754 x 3.124 at (-0.6, -2.5)
		float box[4];
		bbox(k->x - 0.6f * k->scale, k->y - 2.5f, 0.754f, 3.124f, box);
		if (++k->count > 4 && body && boxes(box, mb))
			bombExplode(k);
		return;
	}
	// "large": its Nuke Explosion (at 0, 0.45) for 30 frames
	if (k->expl < 12 && explosionHits(m, nukeBody[k->expl], k->x, k->y + 0.45f))
		marioHit(m, 2, 90, -9, k->scale > 0 ? 9 : -9, 7, SFX_SQUISH, true);
	k->expl++;
	if (++k->count >= 30) {
		k->frame = 0;
		k->count = 0;
	}
}

// ---------- Bowser ----------

static void startAttack(Attack af)
{
	b.attack = true;
	b.af = af;
}

static void fireCount(void)
{
	if (b.hp == 3) {
		b.randomnum = 1 + rnd(2);
		if (rnd(2) == 1 && rnd(2) == 1)
			b.randomnum++;
	}
	if (b.hp == 2) {
		b.randomnum = 1 + rnd(3);
		if (rnd(2) == 1 && rnd(2) == 1)
			b.randomnum = 3;
	}
	if (b.hp == 1) {
		b.randomnum = 2 + rnd(2);
		if (rnd(2) == 1 && rnd(2) == 1)
			b.randomnum = 1;
	}
	if (b.randomnum > 3)
		b.randomnum = 3;
}

// the length of each sub-clip: it loops when it gets to the end
static int clipLength(int label)
{
	switch (label) {
	case AF_STEP:      return 9;
	case AF_TURN:      return 5;
	case AF_HURT:      return 12;
	case AF_RECOVER:   return 103;
	case AF_FIRE1:     return 44;
	case AF_FIRE1AIR:  return 21;
	case AF_FIRE2:     return 115;
	case AF_FIRE2AIR:  return 36;
	case AF_FIRE3AIR:  return 27;
	case AF_SHOCKWAVE: return 5;
	case AF_JUMPING:   return 5;
	default:           return 1;
	}
}

static void fire2Hit(Mario *m, int cf)
{
	// the "body" box of Bowser Firebreath 2 Ground (at 0, -29.95 in Bowser Clip)
	static const struct { int from, to; float a, d, tx, ty; } flame[] = {
		{46, 48, 1.214f, 0.631f, -62.5f, 18.35f}, {50, 57, 1.606f, 0.806f, -70.5f, 23.3f},
		{59, 66, 1.924f, 0.806f, -82.5f, 23.3f}, {68, 71, 2.063f, 0.806f, -87.5f, 23.3f},
		{73, 76, 1.355f, 0.383f, -101.5f, 12.35f}};
	for (size_t i = 0; i < sizeof flame / sizeof flame[0]; i++) {
		if (cf < flame[i].from || cf > flame[i].to)
			continue;
		float box[4], mb[4];
		lbox(b.x, b.y - 29.95f, b.dir, flame[i].a, flame[i].d, flame[i].tx, flame[i].ty, box);
		if (m->blink <= 0 && marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(box, mb) &&
		    marioHit(m, 2, 90, 0, b.dir < 0 ? 3 : -3, 20, HIT_QUIET, false)) {
			m->yspeed = fminf(-16, m->yspeed);
			if (game.hp > 0)
				m->action = ACT_LAVA; // else "Faint", which the hurt clip leads to
		}
	}
}

// the script of the sub-clip's frame cf, if it has one
static void clipScript(Mario *m, int cf)
{
	float dir = b.dir;
	switch (b.label) {
	case L_STANCE:
		break;
	case AF_STEP:
		if (cf <= 7)
			b.x -= dir * 2;
		if (cf == 4)
			sfxPlay(SFX_BOWSER_STEP);
		if (cf == 8)
			b.attack = false;
		break;
	case AF_TURN:
		if (cf == 4) {
			b.attack = false;
			b.dir = -b.dir;
		}
		break;
	case AF_RECOVER:
		if (cf == 1)
			sfxPlay(SFX_BOWSER_STEP);
		if (cf == 6 && b.hp <= 0)
			b.cf = 26; // gotoAndPlay("defeated")
		if (cf == 25) {
			b.attack = false;
			b.blink = -96;
		}
		if (cf == 29)
			b.defeat = 1;
		if (cf == 30)
			sfxPlay(SFX_BOWSER_KEY_DROP);
		if (cf == 102)
			b.defeated = true;
		break;
	case AF_FIRE1:
		if (cf == 0)
			fireCount();
		if (cf == 15) {
			float speed = b.hp == 1 ? 8 : b.hp == 2 ? 7 : 6;
			addFire(b.x - 25 * dir, b.y - 30, (dir < 0 ? 180 : 0) + rnd(10) - 5, speed, false, true, 1);
			if (b.hp == 2)
				b.cf = 23;
			if (b.hp == 1)
				b.cf = 27;
		}
		if (cf == 35 && --b.randomnum > 0)
			b.cf = 12;
		if (cf == 43)
			b.attack = false;
		break;
	case AF_FIRE1AIR:
		if (cf == 0)
			fireCount();
		if (cf == 6) {
			b.randomnum = rnd(2) + 1;
			if (b.randomnum == 1)
				addFire(b.x - 25 * dir, b.y - 30, (dir < 0 ? 180 : 0) + rnd(10) - 5, 0, true, true, 2);
			else
				addFire(b.x - 25 * dir, b.y - 30, (dir < 0 ? 180 : 0) + rnd(20) - 15, 0, false, true, 1);
			if (b.hp == 2)
				b.cf = 8;
			if (b.hp == 1)
				b.cf = 12;
		}
		if (cf == 16 && --b.randomnum > 0)
			b.cf = 2;
		if (cf == 20)
			b.attack = false;
		break;
	case AF_FIRE2:
		if (cf == 1)
			sfxPlay(SFX_BOWSER_INHALE);
		if (cf == 41)
			sfxPlay(SFX_BOWSER_FIRE);
		fire2Hit(m, cf);
		if (cf == 84)
			b.attack = false;
		break;
	case AF_FIRE2AIR:
		if (cf == 0)
			fireCount();
		if (cf == 23) {
			bool bounce = rnd(2) == 1;
			addFire(b.x - 25 * dir, b.y - 40, dir > 0 ? -45 : -135, 0, bounce, true, 2);
			if (b.hp == 2)
				b.cf = 24;
			if (b.hp == 1)
				b.cf = 26;
		}
		if (cf == 30 && --b.randomnum > 0)
			b.cf = 21;
		if (cf == 35)
			b.attack = false;
		break;
	case AF_FIRE3AIR:
		if (cf == 0)
			fireCount();
		if (cf == 14) {
			addFire(b.x - 15 * dir, b.y - 50, (dir > 0 ? 70 : -110) + rnd(20) - 10, 11, true, true, 2);
			if (b.hp == 2)
				b.cf = 15;
			if (b.hp == 1)
				b.cf = 17;
		}
		if (cf == 21 && --b.randomnum > 0)
			b.cf = 12;
		if (cf == 26)
			b.attack = false;
		break;
	case AF_SHOCKWAVE:
		if (cf == 0)
			sfxPlay(SFX_BOWSER_STEP);
		// frame 2: the shockwaves, only for difficulty 2 and up
		if (cf == 2 && b.difficulty >= 2)
			kingAddShockwave(b.x, b.y);
		if (cf == 4)
			b.attack = false;
		break;
	case AF_JUMPING:
		if (cf == 4) {
			b.idlecount = 0;
			b.shockwave = true;
			b.yspeed = -12;
			b.X = fmaxf(fminf((b.x - m->x) / 40, 1), -1);
			b.attack = false;
		}
		break;
	default:
		break;
	}
}

// clip.gotoAndStop(attack ? attackFrame : frame): a new label starts its clip
// over; the clip there plays on (the stance has its own speed)
static void clipUpdate(Mario *m)
{
	if (b.orb && b.orbF != 14 && b.orbF != 22) // stop() on 14 and 22
		b.orbF++;
	int label = b.attack ? (int)b.af : b.frame == 1 ? L_STANCE : b.frame == 3 ? L_RISE : L_FALL;
	if (label == L_STANCE) {
		if (b.label != L_STANCE)
			b.stanceF = 0;
		else
			b.stanceF = (b.stanceF + (b.hp >= 3 ? 3 : b.hp == 2 ? 4 : 6)) % 70;
		b.label = label;
		return;
	}
	if (label != b.label) {
		b.label = label;
		b.cf = 0;
	} else if (label == AF_RECOVER && (b.cf == 29 && b.defeat < 4)) {
		return; // stop(), until the message is closed
	} else if (label == AF_RECOVER && b.cf >= 102) {
		return; // stop()
	} else {
		b.cf++;
		if (b.cf >= clipLength(label))
			b.cf = 0;
	}
	clipScript(m, b.cf);
}

static void groundPlace(void)
{
	if (b.ground < 0)
		return;
	if (b.hp <= 0 && b.attack && b.af == AF_RECOVER) {
		colEnableShape(b.ground, false);
		b.ground = -1;
		return;
	}
	colPlaceShape(b.ground, b.x, b.attack && b.af == AF_SPIN ? b.y + 1000 : b.y, 0, 1, 1);
}

// Mario Grab Spin (Mario Main, "DiveSpin"): charClip.speed is spinSpeed
static struct {
	int frame, throwcount;
	int end;            // -1, or its frame from 80 ("end") to 101
} grab;

static void grabUpdate(Mario *m, const MarioInput *in)
{
	if (m->action != ACT_DIVESPIN)
		return;
	if (grab.end >= 0) {
		grab.end++;
		if (grab.end == 83)
			sfxPlay(SFX_SO_LONG_BOWSER);
		if (grab.end >= 101) {
			m->action = ACT_NONE;
			grab.end = -1;
		}
		return;
	}
	float speed = m->spinSpeed, zoom = cameraZoomTarget();
	if (game.luigi) {
		// "Luigi Grab Spin" doesn't touch CameraZoom
	} else if (zoom > 100 - speed / 2)
		cameraSetZoom(zoom - 2);
	else if (zoom < 100 - speed / 2 - 5)
		cameraSetZoom(zoom + 1);
	startAttack(AF_SPIN);
	grab.throwcount++;
	m->xspeed = m->yspeed = 0;
	speed = fmaxf(fminf(speed, 100), 1);
	grab.frame += (int)roundf(speed / 10);
	while (grab.frame >= 81)
		grab.frame -= game.luigi ? 80 : 79; // "Luigi Grab Spin": frame -= 80
	speed = groundFrictionF(speed, 0.1f, 1.01f);
	m->spinSpeed = speed;
	if (in->fludd || (fabsf(speed) < 1 && grab.throwcount > 32)) {
		// thrown away from Mario's back, or in front of him
		bool behind = grab.frame < 20 || grab.frame > 70;
		if (behind)
			m->facing = -m->facing;
		b.dir = -m->facing;
		b.xspeed = -b.dir * (speed / 12 + 3);
		b.yspeed = -(speed / 10) - 3;
		startAttack(AF_TOSSED);
		b.x = m->x - b.dir * (WIDE / 1.5f);
		b.y = m->y;
		grab.end = 80; // gotoAndPlay("end")
	}
}

// "Mario Jump Spin" (attackFrame "JumpSpin"): up with Bowser (yspeed -17),
// held near 275 above the arena's middle while it turns faster and faster with
// a dashed line showing the way he'll go; thrown with R (KeySPACE) after 32
// frames or once Mario comes back down under the arena's middle ("end")
static void jumpSpinUpdate(Mario *m, const MarioInput *in)
{
	if (m->action != ACT_JUMPSPIN)
		return;
	float zoom = cameraZoomTarget();
	if (js.frame <= 16) {
		js.throwcount++;
		if (js.throwcount > 20) {
			js.rotspeed += (11 - js.rotspeed) / 10;
			js.rot -= js.rotspeed;
		}
		if (zoom > 100 - 65)
			cameraSetZoom(zoom - 2);
		else if (zoom < 100 - 65)
			cameraSetZoom(zoom + 1);
	} else if (js.frame <= 22) {
		js.rot -= js.rotspeed;
		js.rotspeed *= 0.8f;
	}
	if (js.frame <= 22) {
		m->xspeed = 0;
		m->yspeed *= 0.95f;
		if (m->yspeed > -1)
			m->yspeed *= 0.9f;
		else
			m->yspeed -= marioGravity * 0.9f;
		startAttack(AF_SPIN);
	}
	if (js.frame <= 16) {
		js.stay++;
		if (js.stay > 40 && js.stay < 190)
			m->y += (-275 - m->y) / 10;
		m->x += (0 - m->x) / 100;
		if ((in->fludd && js.throwcount > 32) || (m->y > 0 && m->yspeed > 0)) {
			js.frame = 17; // gotoAndPlay("end")
			return;
		}
		if (js.frame < 16)
			js.frame++;
		return;
	}
	js.frame++;
	if (js.frame == 23) {
		// thrown the way the clip points (50 degrees past its _rotation)
		float rot = (js.rot + 50) * (float)M_PI / 180;
		b.xspeed = (m->facing > 0 ? -1 : 1) * cosf(rot) * 14;
		b.yspeed = -sinf(rot) * 15;
		if (b.yspeed < 0)
			b.yspeed *= 0.5f;
		b.dir = b.xspeed > 0 ? -1 : 1;
		startAttack(AF_TOSSED);
		b.x = m->x + b.xspeed * 2;
		b.y = m->y + b.yspeed * 2;
		b.back = false;
	}
	if (js.frame >= 28) {
		m->action = ACT_NONE; // _parent._parent.attack = false
		js.frame = 28;
	}
}

static void camCenter(const Mario *m)
{
	// BackGFX: camCenter = (Bowser + 2 Mario) / 3
	camX = (b.x + 2 * m->x) / 3;
	camY = (b.y + 2 * m->y) / 3;
}

// Message1, Message2... of loopcode(), for difficulty 1 and 2 (3 has none). In 2,
// Message2 shows "Orb" (clip.gotoAndStop("Orb"): "Bowser Hold Orb" plays up to
// its frame 14), Message5 and end() play its "end" (frames 17 to 22)
static const char *const cineText[2][5] = {
	{"Bowser: Tough Luck! Looks like the Princess isn't here... Gwa ha ha!! Go ahead! Just try to grab me by the tail!",
	 "Bowser: A wimp like you could never dive into my tail to grab it and swing me around by pressing Right and Left repeatedly!"},
	{"Bowser: Hahaha!! Mario, You think by appearing here that you'd be able to stop my Master Plan!!",
	 "Bowser: I've retrieved what I needed down here, and was just about to leave when you showed up.",
	 "Bowser: I was getting worried you caught onto my plan, and was trying to stop me;  but of course ",
	 "Bowser: your ignorance has lead you straight into another trap of mine.  Now, with you here,",
	 "Bowser: I can go straight ahead to the next step in my Master Plan... which is to ..... DESTROY YOU!"},
};

static int cineCount(void)
{
	return b.difficulty == 1 ? 2 : b.difficulty == 2 ? 5 : 0;
}

// a message's function: what it does to the clip (difficulty 2)
static void cineMessage(int n)
{
	if (b.difficulty != 2)
		return;
	if (n == 2) {
		b.orb = true;
		b.orbF = 0;
	} else if (n == 5) {
		b.orbF = 17; // clip.frame.gotoAndPlay("end")
	}
}

static void cinemaUpdateBowser(Mario *m, const MarioInput *in)
{
	bool z = in->pound && !b.zLast;
	b.zLast = in->pound;
	b.camBowser = true;
	if (b.cine == 0) {
		holdMario = m->air;
		if (!m->air) {
			b.cine = 1;
			if (cineCount())
				cineMessage(1);
		} else {
			return;
		}
	}
	holdMario = false;
	int n = cineCount();
	// no Message1 (difficulty 3): loopcode() goes straight to end()
	if (b.cine > n && b.cine != CINE_END) {
		// end(): "Bowser Hold Orb" to "end" again (difficulty 2)
		if (b.difficulty == 2)
			b.orbF = 17;
		b.cine = CINE_END;
		b.count = 0;
		cinemaSay(NULL);
	}
	if (b.cine != CINE_END || b.count <= 10) {
		m->action = ACT_CINEMA;
		m->facing = -1; // _xscale = -100
		game.playpause = true;
	}
	if (b.cine >= 1 && b.cine <= n) {
		cinemaSay(cineText[b.difficulty - 1][b.cine - 1]);
		if (z && cinemaFinished()) {
			cinemaSay(NULL);
			b.cine++;
			if (b.cine <= n)
				cineMessage(b.cine);
		}
		cinemaUpdate(z);
		return;
	}
	// end(): 10 frames, then the fight (clip.gotoAndStop(1))
	cinemaUpdate(false);
	if (++b.count > 10) {
		b.orb = false;
		m->action = ACT_NONE;
		game.playpause = false;
		b.camBowser = false;
		b.code = 1;
		b.ground = colAddShape(&bowser_mask_ground, false);
		groundPlace();
	}
}

// recover frame 29: the last message, once Mario is on the ground
static void defeatUpdate(Mario *m, const MarioInput *in)
{
	bool z = in->pound && !b.zLast;
	b.zLast = in->pound;
	if (b.defeat == 1) {
		if (m->air)
			return;
		b.defeat = 2;
	}
	if (b.defeat == 2) {
		game.playpause = true;
		m->action = ACT_CINEMA;
		b.camBowser = true;
		cinemaSay("Bowser: Gwaahhhhh......");
		if (z && cinemaFinished()) {
			cinemaSay(NULL);
			b.defeat = 3;
			b.count = 0;
		}
	} else if (b.defeat == 3 && ++b.count > 10) {
		b.defeat = 4; // play()
		musicStop(); // StopBGsong()
	}
	cinemaUpdate(b.defeat == 2 && z);
}

static void fight(Mario *m, const MarioInput *in)
{
	camOn = false;
	if (!(b.hp <= 0 && b.attack && b.af == AF_RECOVER)) {
		camOn = true;
		if (!b.attack || b.af != AF_SPIN) {
			float dist = fmaxf(hypotf(b.x - m->x, b.y - m->y) / 3 - 100, 0);
			float zoom = cameraZoomTarget();
			if (zoom < 100 - dist)
				zoom++;
			if (zoom > 95 - dist)
				zoom--;
			cameraSetZoom(zoom);
		}
	}
	if (b.attack && b.af == AF_SPIN && m->action != ACT_DIVESPIN && m->action != ACT_JUMPSPIN)
		b.attack = false;
	if (!b.attack)
		b.idlecount += b.difficulty == 2 ? 1.5f : 1;
	float idlecounts = b.idlecount / FRAMERATE;

	for (int i = 0; i < 300 && any(b.x, b.y + 3) && !(colSolid(b.x, b.y - 1) || colSemi(b.x, b.y - 3)); i++)
		b.y++;
	for (int i = 0; i < 300 && (colSolid(b.x, b.y - 1) || colSemi(b.x, b.y - 3)); i++)
		b.y--;
	for (int i = 0; i < 300 && colSolid(b.x + WIDE, b.y - TALL / 2); i++)
		b.x--;
	for (int i = 0; i < 300 && colSolid(b.x - WIDE, b.y - TALL / 2); i++)
		b.x++;
	if (any(b.x, b.y + 3)) {
		if (b.air)
			b.idlecount = idlecounts = 0;
		if (b.air && b.shockwave) {
			startAttack(AF_SHOCKWAVE);
			b.shockwave = false;
		}
		b.air = false;
		b.back = true;
	} else {
		if (!b.air)
			b.idlecount = idlecounts = 0;
		b.air = true;
	}
	// (the test for "tossed", "hurt" and "spin" here is always true)
	if (!b.air) {
		b.frame = 1;
		b.yspeed = fminf(b.yspeed, 0);
		b.xspeed = groundFrictionF(b.xspeed, 1, 1.1f);
	} else {
		b.x -= b.X;
		b.yspeed += fabsf(b.yspeed) > 7 ? 0.1f : 0.3f;
		b.frame = b.yspeed > 3 ? 4 : 3;
		// (8-16: not while thrown, before landing)
		if (fabsf(b.yspeed) > 7 && (b.difficulty != 3 || b.back))
			b.yspeed = groundFrictionF(b.yspeed, 0.3f, 1.1f);
	}

	// hit tests (their test is always true too)
	float box[4], mb[4], mf[4];
	bool body = marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]);
	bool feet = marioFeetBox(m, &mf[0], &mf[1], &mf[2], &mf[3]);
	float d = b.dir;
	lbox(b.x, b.y, d, 0.265f, 0.673f, -12.5f, 1.9f, box); // lbod
	if (body && boxes(box, mb))
		hit(m, 1, 30, -5, d > 0 ? -7 : 7, 7, HIT_VOICE, false);
	lbox(b.x, b.y, d, 0.265f, 0.354f, 7.5f, -21.6f, box); // rbod
	if (body && boxes(box, mb))
		hit(m, 2, 30, -5, d > 0 ? 7 : -7, 7, HIT_VOICE, false);
	lbox(b.x, b.y, d, 0.443f, 0.265f, 6, -27.5f, box); // spikes
	if (feet && boxes(box, mf) && m->air && m->yspeed > 0)
		hit(m, 2, 30, -9, m->x > b.x ? 3 : -3, 7, HIT_VOICE, false);
	lbox(b.x, b.y, d, 0.442f, 0.265f, -10.5f, -28.5f, box); // head
	if (feet && boxes(box, mf) && m->air && m->yspeed > 0)
		hit(m, 2, 30, -5, d > 0 ? -2 : 2, 7, HIT_VOICE, false);
	if (b.blink < 0)
		b.blink++;
	lbox(b.x, b.y, d, 0.372f, 0.407f, 27, 3, box); // tail
	if (body && boxes(box, mb) && m->action == ACT_DIVE && !m->air && b.blink >= 0 && (b.af != AF_TURN || !b.attack)) {
		m->x = b.x + d * (WIDE / 2);
		m->y = b.y;
		if (b.difficulty != 3) {
			marioStartDiveSpin(m);
			grab.frame = 1;
			grab.throwcount = 0;
			grab.end = -1;
		} else {
			marioStartJumpSpin(m);
			memset(&js, 0, sizeof js);
		}
		startAttack(AF_SPIN);
		sfxPlay(SFX_BOWSER_GRAB);
	}

	// attacks
	bool mLeft = b.x - m->x > 10, mRight = b.x - m->x < -10;
	if (idlecounts > 3 && !b.attack && !b.air && ((d > 0 && mRight) || (d < 0 && mLeft)))
		startAttack(AF_TURN);
	if (!b.attack && !b.air && rnd(FRAMERATE * 3 / 2) + 1 == 1 && ((d < 0 && mRight) || (d > 0 && mLeft)))
		startAttack(AF_STEP);
	if (idlecounts > 3 && !b.attack && !b.air) {
		int r = rnd(9) + 1;
		if (b.difficulty == 2) {
			// Mario going up near him: more often a jump, half of those picked again
			if (m->yspeed < 0 && rnd(4) == 1 && fabsf(b.x - m->x) < 200)
				r = 8;
			if (r >= 8 && rnd(2) == 1)
				r = rnd(9) + 1;
		}
		if (m->y < b.y && rnd(8) + 1 >= 3)
			r = 8;
		if (r <= 3)
			startAttack(AF_FIRE1);
		else if (r <= 5)
			startAttack(AF_FIRE2);
		else
			startAttack(AF_JUMPING);
	}
	if (idlecounts > 0.3f && !b.attack && b.air && b.yspeed < 0) {
		int r = rnd(4) + 1;
		startAttack(r <= 2 ? AF_FIRE1AIR : r == 3 ? AF_FIRE2AIR : AF_FIRE3AIR);
	}
	if (b.attack && b.af == AF_TOSSED) {
		if (!b.air && (fabsf(b.yspeed) < 3 || fabsf(b.xspeed) < 3))
			b.attack = false;
		lbox(b.x, b.y, d, 0.672f, 0.795f, 0, -2.55f, box);
		for (int i = 0; i < bombCount; i++) {
			Bomb *k = &bombs[i];
			float bb[4];
			if (b.difficulty == 3) {
				// 8-16: bomb1 to bomb5 (Blank Movieclips 1.131 x 8.748) turning with
				// their bombgfx 50 under them, only while he hasn't landed since the throw
				bbox(k->x, k->y - 50, 1.131f, 8.748f, bb);
				if (boxes(box, bb) && k->frame == 0 && b.attack && b.af == AF_TOSSED && !b.back) {
					b.xspeed = fmaxf(fminf(b.xspeed * -0.5f + (b.x > 0 ? -5 : 5), 8), -8);
					b.yspeed = -4;
					b.af = AF_HURT;
					b.hp--;
					bombExplode(k);
				}
				continue;
			}
			// body against BackGFX.bomb1 / bomb2: Blank Movieclips 0.754 x 6.248 at
			// (-+335, -20) in 8-E2-2, 0.754 x 4.189 at (-+395, -42.45) in 8-E5-4
			if (b.difficulty == 2)
				bbox(k->x < 0 ? -395 : 395, -42.45f, 0.754f, 4.189f, bb);
			else
				bbox(k->x < 0 ? -335 : 335, -20, 0.754f, 6.248f, bb);
			if (boxes(box, bb) && k->frame == 0 && b.attack && b.af == AF_TOSSED) {
				b.xspeed = fmaxf(fminf(b.xspeed * -0.5f + (k->x < 0 ? 5 : -5), 8), -8);
				b.yspeed = -7;
				b.af = AF_HURT;
				b.hp--;
				bombExplode(k);
			}
		}
	}
	// feet against BackGFX.falloff (a Blank Movieclip 78.502 x 4.28 at (0, 256.45);
	// 97.37 x 4.28 at (0, 256.4) in 8-E5-4)
	float fo[4];
	lbox(b.x, b.y, d, 0.531f, 0.354f, 1, 5, box);
	if (b.difficulty == 2)
		bbox(0, 256.4f, 97.37f, 4.28f, fo);
	else
		bbox(0, 256.45f, 78.502f, 4.28f, fo);
	if (boxes(box, fo) || fabsf(b.x) > 1000 || b.y > 1000) {
		b.back = true;
		b.idlecount = 0;
		b.shockwave = true;
		b.yspeed = -35;
		b.y = 200;
		// back in from the side he fell off: 500 away at 5 a frame (300 at 3 in 8-E5-4)
		float bx = b.difficulty == 2 ? 300 : 500, bs = b.difficulty == 2 ? 3 : 5;
		if (b.x > 0) {
			b.dir = 1;
			b.x = bx;
			b.xspeed = -bs;
		} else {
			b.dir = -1;
			b.x = -bx;
			b.xspeed = bs;
		}
		sfxPlay(SFX_BOWSER_GRAB);
	}
	if (b.attack && b.af == AF_HURT && !b.air) {
		b.xspeed *= 0.9f;
		b.af = AF_RECOVER;
	}
	b.y += b.yspeed;
	b.x += b.xspeed;
	groundPlace();
}

// BackGFX from frame 3, once FrontGFX.defeated: the key comes down
static void backUpdate(Mario *m)
{
	if (back.frame == 2) {
		if (b.defeated)
			back.frame = 3;
		return;
	}
	if (back.frame <= 108) {
		static const struct { int f; float y; } keys[] = {
			{3, -14}, {18, -14}, {48, -184}, {73, -13}, {83, -84}, {93, -14}, {98, -44}, {103, -14}, {108, -14}};
		for (size_t i = 0; i + 1 < sizeof keys / sizeof keys[0]; i++)
			if (back.frame >= keys[i].f && back.frame <= keys[i + 1].f) {
				float t = (float)(back.frame - keys[i].f) / (keys[i + 1].f - keys[i].f);
				back.y = keys[i].y + (keys[i + 1].y - keys[i].y) * t;
				break;
			}
		if (back.frame == 108) {
			game.playpause = false;
			m->action = ACT_NONE;
		}
		back.frame++;
		if (back.frame == 109)
			back.keyFrame = 0;
		return;
	}
	if (back.keyFrame < 0)
		return;
	// "Bowser Key": after 4 frames, Mario on the ground touching its box
	back.rot1 += 2;
	back.rot2 -= 1.5f;
	float box[4], mb[4];
	bbox(0, -13.15f, 0.283f, 1.904f, box);
	bool body = marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]);
	bool point = m->x >= box[0] && m->x <= box[2] && m->y - 15 >= box[1] && m->y - 15 <= box[3];
	if (++back.keyFrame > 4 && !m->air && ((body && boxes(box, mb)) || point) && m->action == ACT_NONE) {
		game.bowserKey1 = true;
		back.keyFrame = -1;
		starsGetKey(m);
	}
}

static bool loadSheets(void)
{
	bool ok = cinemaReady() || cinemaLoad();
	for (int i = 0; i < BOWSER_SHEETS; i++) {
		char path[32];
		snprintf(path, sizeof(path), "romfs:/gfx/bowser%d.t3x", i);
		if (!sheets[i])
			sheets[i] = C2D_SpriteSheetLoad(path);
		ok &= sheets[i] != NULL;
	}
	return ok;
}

bool bowserInit(const Room *room)
{
	on = false;
	originX = room->origin_x;
	originY = room->origin_y;
	memset(&b, 0, sizeof b);
	memset(fires, 0, sizeof fires);
	memset(&back, 0, sizeof back);
	memset(&grab, 0, sizeof grab);
	bombCount = 0;
	holdMario = camOn = false;
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		float x = e->x - originX, y = e->y - originY;
		if (e->kind == ENT_BOWSER) {
			on = true;
			b.x = x;
			b.y = y;
			b.difficulty = (int)paramNum(e->text, "difficulty", 1);
		} else if (e->kind == ENT_TRAP_BOMB && bombCount < BOMBS) {
			Bomb *k = &bombs[bombCount++];
			memset(k, 0, sizeof *k);
			k->x = x;
			k->y = y;
			k->scale = paramNum(e->text, "scale", 1);
			k->size = 80;
			k->alpha = 100;
		}
	}
	bombRot = 0;
	endcount = 0;
	ending = false;
	memset(&js, 0, sizeof js);
	if (on && b.difficulty == 3) {
		// bombgfx1 to 5, told apart by where they're placed
		static const float at[5][2] = {{-335, -27.6f}, {335, -27.5f}, {32.25f, -369.3f}, {-253.95f, -252.6f}, {270.45f, -252.6f}};
		for (int i = 0; i < bombCount; i++) {
			int best = 0;
			float bd = 1e9f;
			for (int n = 0; n < 5; n++) {
				float dd = fabsf(bombs[i].x - at[n][0]) + fabsf(bombs[i].y - at[n][1]);
				if (dd < bd) {
					bd = dd;
					best = n;
				}
			}
			bombs[i].n = best;
		}
	}
	if (!on) {
		for (int i = 0; i < BOWSER_SHEETS; i++) {
			if (sheets[i])
				C2D_SpriteSheetFree(sheets[i]);
			sheets[i] = NULL;
		}
		return true;
	}
	b.hp = 3;
	b.dir = 1;
	b.frame = 1;
	b.label = L_STANCE;
	b.ground = -1;
	b.zLast = true;
	back.frame = 2;
	back.keyFrame = -1;
	grab.end = -1;
	cinemaReset();
	return loadSheets();
}

// Bowser's room: his atlases and cinema.c's, before the room's tiles and
// backgrounds (8-E5-4's own background is big): the big textures go in first
bool bowserPreload(const Room *room)
{
	for (int i = 0; i < room->entity_count; i++)
		if (room->entities[i].kind == ENT_BOWSER)
			return loadSheets();
	return true;
}

// once the last room's objects have let go of theirs: what didn't fit before
bool bowserReload(void)
{
	return !on || loadSheets();
}

void bowserRelease(void)
{
	bowserExit();
	for (int i = 0; i < BOWSER_SHEETS; i++) {
		if (sheets[i])
			C2D_SpriteSheetFree(sheets[i]);
		sheets[i] = NULL;
	}
}

void bowserExit(void)
{
	if (on)
		cinemaFree();
	on = false;
	holdMario = camOn = false;
}

bool bowserOn(void)
{
	return on;
}

// 8-E5-4 BackGFX, frame 2: once Bowser.HP <= 0, count++ > 50: play(): frame 3
// does _root.gotoAndStop("BowserBattle2") (the film) and RemoveCourse()
bool bowserTakeBattle2(void)
{
	if (!on || b.difficulty != 2 || b.afterHP != 51)
		return false;
	b.afterHP++;
	return true;
}

bool bowserTakeEnding(void)
{
	if (!on || !ending)
		return false;
	ending = false;
	endcount = -1000000; // once
	return true;
}

bool bowserHoldMario(void)
{
	return on && holdMario;
}

bool bowserCamera(float *x, float *y)
{
	if (!on)
		return false;
	if (back.frame >= 3 && back.frame <= 108) {
		*x = 0;
		*y = back.y;
		return true;
	}
	if (b.camBowser) {
		*x = b.x;
		*y = b.y;
		return true;
	}
	if (camOn) {
		*x = camX;
		*y = camY;
		return true;
	}
	return false;
}

void bowserUpdate(Mario *m, const MarioInput *in)
{
	if (!on)
		return;
	if (b.difficulty == 3) {
		// 8-16 BackGFX: bomb n at rot + 2 pi n / 5 on a circle of 450, its bombgfx 50 under it
		bombRot += 0.004f;
		for (int i = 0; i < bombCount; i++) {
			float a = bombRot + 2 * (float)M_PI * bombs[i].n / 5;
			bombs[i].x = cosf(a) * 450;
			bombs[i].y = sinf(a) * 450 + 50;
		}
		if (b.hp <= 0 && !ending && ++endcount > 12)
			ending = true; // gotoAndStop("Ending")
		if (b.hp <= 0 && !ending)
			moviePrefetch(MOVIE_ENDING); // v1.0.0: its first sheets read ahead
	}
	if (b.difficulty == 2 && b.hp <= 0 && b.afterHP <= 50) {
		b.afterHP++;
		moviePrefetch(MOVIE_BOWSER2);
	}
	for (int i = 0; i < bombCount; i++)
		bombUpdate(&bombs[i], m);
	for (int i = 0; i < MAX_FIRES; i++)
		if (fires[i].on)
			fireUpdate(&fires[i], m);
	camCenter(m);
	if (b.code == 0) {
		cinemaUpdateBowser(m, in);
		clipUpdate(m);
		return;
	}
	grabUpdate(m, in);
	jumpSpinUpdate(m, in);
	if (b.defeat > 0 && b.defeat < 4) {
		defeatUpdate(m, in);
	} else {
		b.zLast = in->pound;
		cinemaUpdate(false);
		if (b.defeat == 4)
			b.camBowser = !b.defeated;
	}
	fight(m, in);
	clipUpdate(m);
	if (b.difficulty != 2) // 8-E5-4: the film before any key comes down
		backUpdate(m);
}

// ---------- drawing ----------

static void drawSprite(int idx, float x, float y, float sx, float sy, float rot, float alpha)
{
	const SpriteFrame *f = &bowser_frames[idx].f;
	C2D_SpriteSheet s = sheets[bowser_frames[idx].sheet];
	if (!s)
		return;
	C2D_Image img = C2D_SpriteSheetGetImage(s, f->image);
	float w = img.subtex->width * fabsf(sx), h = img.subtex->height * fabsf(sy);
	// a negative width only flips the texture in its box: for a mirror around
	// (x, y), the center is measured from the other side (Bowser jumped sideways
	// when he turned around)
	C2D_DrawParams p = {{x, y, sx < 0 ? -w : w, sy < 0 ? -h : h},
	                    {sx < 0 ? (img.subtex->width + f->x) * -sx : -f->x * sx, sy < 0 ? (img.subtex->height + f->y) * -sy : -f->y * sy},
	                    0.5f, rot * (float)M_PI / 180};
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	C2D_DrawImage(img, &p, alpha < 1 ? &tint : NULL);
}

static int clamp(int i, int n)
{
	return i < 0 ? 0 : i >= n ? n - 1 : i;
}
#define ANIM(name, i) bowser_anim_##name[clamp(i, (int)(sizeof bowser_anim_##name / sizeof bowser_anim_##name[0]))]

static int bowserImage(void)
{
	int cf = b.cf;
	if (b.orb)
		return ANIM(orb, b.orbF);
	switch (b.label) {
	case L_STANCE:     return ANIM(stance, b.stanceF);
	case L_RISE:       return ANIM(rise, 0);
	case L_FALL:       return ANIM(fall, 0);
	case AF_STEP:      return ANIM(step, cf);
	case AF_TURN:      return ANIM(turn, cf);
	case AF_HURT:      return ANIM(hurt, cf);
	case AF_RECOVER:   return ANIM(recover, cf);
	case AF_FIRE1:     return ANIM(fire1, cf);
	case AF_FIRE1AIR:  return ANIM(fire1air, cf);
	case AF_FIRE2:     return ANIM(fire2, cf);
	case AF_FIRE2AIR:  return ANIM(fire2air, cf);
	case AF_FIRE3AIR:  return ANIM(fire3air, cf);
	case AF_SHOCKWAVE: return ANIM(shockwave, cf);
	case AF_TOSSED:    return ANIM(tossed, 0);
	case AF_JUMPING:   return ANIM(jumping, cf);
	default:           return -1; // "spin": he's in Mario's clip
	}
}

void bowserDraw(float camX0, float camY0)
{
	if (!on)
		return;
	float ox = originX - camX0, oy = originY - camY0;
	for (int i = 0; i < bombCount; i++) {
		const Bomb *k = &bombs[i];
		float y = k->y + (k->gfxFrame == 0 ? sinf(k->sin1) * 8 : 0);
		if (k->alpha > 0)
			drawSprite(ANIM(bomb, 0), k->x + ox, y + oy, k->size / 100 * k->scale, k->size / 100, k->rot, k->alpha / 100);
		if (k->frame == 1)
			drawSprite(ANIM(expl_nuke, k->expl), k->x + ox, k->y + 0.45f + oy, 1, 1, 0, 1);
	}
	// the key coming down, then the one to pick up
	// (the timeline stays on 109, where the other key takes its place)
	if (back.frame >= 3 && back.frame <= 108)
		drawSprite(ANIM(key, 0), ox, back.y + oy, 1, 1, 0, 1);
	if (back.keyFrame >= 0) {
		drawSprite(ANIM(shine, 0), ox, -13.15f + oy, 1, 1, back.rot1, 1);
		drawSprite(ANIM(shine, 0), ox, -13.15f + oy, 1.74f, 1.74f, 45 + back.rot2, 1);
		drawSprite(ANIM(key, 0), ox, -13.15f + oy, 1, 1, 0, 1);
	}
	int img = bowserImage();
	if (img >= 0) {
		float alpha = b.blink < 0 ? (b.blink % 2 == 0 ? 0.2f : 0.8f) : 1;
		drawSprite(img, floorf(b.x + ox), floorf(b.y + oy), b.dir, 1, 0, alpha);
	}
	for (int i = 0; i < MAX_FIRES; i++) {
		const Fire *f = &fires[i];
		if (!f->on || viewOutside(f->x + ox, f->y + oy, 60, 60, 60, 60))
			continue;
		if (f->state == FB_FLY)
			drawSprite(f->clip == 1 ? ANIM(fireball1, f->count % 8) : ANIM(fireball, f->count % 8), f->x + ox, f->y + oy, 1, 1, f->rotation, 1);
		else if (f->state == FB_SMALL && f->frame < 15)
			drawSprite(ANIM(expl_small, f->frame), f->x + ox, f->y + oy, 1, 1, 0, 1);
		else if (f->state == FB_GROUND && f->frame < 13)
			drawSprite(ANIM(expl_ground, f->frame), f->x + ox, f->y + oy, 1, 1, f->rotation, 1);
		else if (f->state == FB_LARGE && f->frame < 17)
			drawSprite(ANIM(expl_nuke, f->frame), f->x + ox, f->y + oy, 1, 1, 0, 1);
	}
}

// Mario's clips of this fight, in charClip (3 pixels up), turned with Char's _xscale
void bowserDrawMario(const Mario *m, float camX0, float camY0)
{
	if (!on)
		return;
	float x = floorf(m->x + originX - camX0), y = floorf(m->y + originY - camY0) - 3;
	if (game.luigi) // Luigi Main isn't moved up in charClip; his clips are his own (mariocinema.c)
		y += 3;
	static int cinemaF;
	if (m->shownAction == ACT_CINEMA) {
		if (game.luigi)
			luigiBossDraw(false, cinemaF++, x, y, m->facing);
		else
			drawSprite(ANIM(cinema, cinemaF++ % 385), x, y, m->facing, 1, 0, 1);
	} else {
		cinemaF = 0;
	}
	if (m->shownAction == ACT_DIVESPIN) {
		int f = grab.end >= 0 ? grab.end : grab.frame - 1;
		if (game.luigi)
			luigiBossDraw(true, f, x, y, m->facing);
		else
			drawSprite(ANIM(grab, f), x, y, m->facing, 1, 0, 1);
	}
	// "Mario Jump Spin" at (1.5, -8.05) in charClip, turned by its _rotation
	if (m->shownAction == ACT_JUMPSPIN)
		drawSprite(ANIM(jumpspin, js.frame), x + 1.5f * m->facing, y - 8.05f, m->facing, 1, js.rot * m->facing, 1);
}

// the key in Mario's hand ("Mario Item Clip" in "Mario got Key")
void bowserDrawKey(float x, float y, float scale)
{
	if (on)
		drawSprite(ANIM(key, 0), x, y, scale, scale, 0, 1);
}
