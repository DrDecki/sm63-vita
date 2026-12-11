// 8-12, Bowser's Clown Car: see clowncar.h. Places are those of the
// ActionScript code (the room's origin at 0, 0, where BackGFX and FrontGFX are);
// dir is the car's _xscale / 100 (1: facing left, like Mario's facing).
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "clowncar.h"
#include "anim.h"
#include "camera.h"
#include "cinema.h"
#include "coins.h"
#include "collision.h"
#include "game.h"
#include "kamek.h"
#include "music.h"
#include "score.h"
#include "sfx.h"
#include "readahead.h"
#include "sling.h"
#include "clowncar_sprites.h"
#include "clowncar_anim.h"

#define DEG ((float)M_PI / 180)
#define FRAMERATE 32
#define MAX_FIRES 24

// the labels of "8-12 Bowser Clown Car Animations", and where they put their clip
enum { L_IDLE, L_TALK, L_MOVE, L_ATK1, L_STOMP, L_SUMMON, L_ATK2PRE, L_ATK2, L_HURT, L_HURT2, L_COUNT };
static const float labelAt[L_COUNT][2] = {
	{0, -0.15f}, {0, -1.5f}, {0.2f, -1.75f}, {0, -1.5f}, {0, -1.5f},
	{0, -1.55f}, {0, -1.55f}, {0, -1.5f}, {0, -1.5f}, {0, -1.5f}};

#define CLIP(n) cc_##n##_parts, cc_##n##_frames, (int)(sizeof cc_##n##_frames / sizeof cc_##n##_frames[0] - 1)
static const struct {
	const AnimPart *parts;
	const unsigned short *frames;
	int count;
} clips[L_COUNT] = {{CLIP(idle)}, {CLIP(talk)}, {CLIP(move)}, {CLIP(atk1)}, {CLIP(stomp)},
                    {CLIP(summon)}, {CLIP(atk2pre)}, {CLIP(atk2)}, {CLIP(hurt)}, {CLIP(hurt2)}};

// BowserFire1: 0 red, 1 purple (bounces), 2 green (follows Mario), 3 cyan
// (bounces higher, for longer), 4 grey (a large explosion)
typedef enum { FB_FLY, FB_SMALL, FB_GROUND, FB_LARGE } FireState;
typedef struct {
	bool on;
	FireState state;
	int color;
	float x, y, xspeed, yspeed, rotation, speed;
	bool bounce, follow, large;
	int bouncemax, bouncecount, count, lifetime, frame;
	float bounceboost, rot, rotspeed;
} Fire;

static bool on;
static C2D_SpriteSheet sheet, animSheet;
static int originX, originY;
static Fire fires[MAX_FIRES];

static struct {
	float x, y, xspeed, yspeed, targetx, targety, sinwave, dir;
	int label, cf;        // the clip shown and its frame
	bool playing;         // the clip's play()/stop()
	bool fresh;           // the clip came this tick: its first frame's script has yet to run
	float rot, rotto, rspeed; // the clip's _rotation, and where its onEnterFrame turns it
	bool turning;         // that onEnterFrame turns it
	bool attack, diffcounter2;
	int aiwait, aicount, diffcounter, hp;
	int code;             // 0 waiting for Mario, 1 the messages, 2 end(), 3 the fight, 4 gone (lvl8keyE)
	int messcount, count;
	bool zLast;
	// atk1: "fireball" and "loops"
	int fireball[10], fireballs, loops;
	// summon: its count
	int scount;
	// hurt2: its frames' state
	bool hurtFloor;       // frames 15-125: Mario stopped once on the ground
} c;

static int backFrame;     // BackGFX: 0, 1 (Sling Star, warp1), 2 (the door back)
static bool front2;       // FrontGFX and Platforms on their frame 2 (the pipe)
static int pipeRect = -1;
static bool holdMario;    // Controll = false
static bool camOn;
static float camX, camY;
static bool askedSave;

static float frand(void)
{
	return rand() / (RAND_MAX + 1.0f);
}

static int rnd(int n) // random(n)
{
	return rand() % n;
}

static bool boxes(const float a[4], const float b[4])
{
	return a[0] <= b[2] && a[2] >= b[0] && a[1] <= b[3] && a[3] >= b[1];
}

// a Blank Movieclip (54 x 16 around its origin) scaled a x d at (tx, ty) of the car
static void carBox(float a, float d, float tx, float ty, float box[4])
{
	float cx = c.x + tx * c.dir;
	box[0] = cx - 27 * a;
	box[2] = cx + 27 * a;
	box[1] = c.y + ty - 8 * d;
	box[3] = c.y + ty + 8 * d;
}

static void camAt(float x, float y)
{
	camOn = true;
	camX = x;
	camY = y;
}

// ---------- BowserFire1 ----------

static void addFire(float x, float y, float rotation, int color)
{
	Fire *f = NULL;
	for (int i = 0; i < MAX_FIRES && !f; i++)
		if (!fires[i].on)
			f = &fires[i];
	if (!f)
		return;
	memset(f, 0, sizeof *f);
	f->on = true;
	f->color = color;
	f->x = x;
	f->y = y;
	f->rotation = rotation;
	f->bouncemax = 3;
	f->lifetime = FRAMERATE * 3;
	switch (color) {
	case 1: f->bounce = true; break;
	case 2: f->follow = true; break;
	case 3:
		f->bounce = true;
		f->bouncemax = 5 + rnd(8);
		f->bounceboost = 7;
		f->speed = 3 + frand() * 6;
		f->lifetime = FRAMERATE * 30;
		break;
	case 4:
		f->large = true;
		f->speed = 6 + frand() * 3;
		break;
	}
	if (f->speed == 0)
		f->speed = 5 + frand() * 5;
	f->yspeed = -sinf(rotation * DEG) * f->speed;
	f->xspeed = -cosf(rotation * DEG) * f->speed;
}

// gotoAndStop(explodesize): "small", "large", or "ground" (a small one against a wall)
static void explode(Fire *f, bool wall)
{
	f->state = f->large ? FB_LARGE : wall ? FB_GROUND : FB_SMALL;
	f->count = 0;
	f->frame = 0;
	sfxPlay(f->large ? SFX_EXPLODE9 : SFX_EXPLOSION);
}

static bool any(float x, float y)
{
	return colSolid(x, y) || colSemi(x, y);
}

// hitwall(n): 0 the ground, 1 a wall on the right, 2 on the left, 3 a ceiling
static bool fireWall(Fire *f, int n)
{
	bool stop = !f->bounce || f->bouncecount >= f->bouncemax;
	if (!stop)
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
	if (stop) {
		static const float rot[4] = {0, -90, 90, 180};
		f->rotation = rot[n];
		explode(f, true);
		return true;
	}
	if (n == 0) {
		f->yspeed = -f->yspeed * 0.7f - f->bounceboost;
	} else if (n == 1) {
		f->xspeed = -fabsf(f->xspeed * 0.7f) - f->bounceboost / 4;
	} else if (n == 2) {
		f->xspeed = fabsf(f->xspeed * 0.7f) + f->bounceboost / 4;
	} else {
		f->yspeed = -f->yspeed * 0.7f + f->bounceboost / 4;
	}
	return false;
}

// the "body" of the explosions' clips, frame by frame (a Lineless Movieclip,
// 56.5 x 56.5 with its bottom middle at 0, 0, scaled a x d at (tx, ty); a = 0: none)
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
	float box[4] = {x + body[2] - 28.25f * body[0], y + body[3] - 56.5f * body[1], x + body[2] + 28.25f * body[0], y + body[3]};
	float mb[4];
	return marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(box, mb);
}

static float groundFriction(float v, float a, float b)
{
	float r = fmaxf(fabsf(v) - a, 0) / b;
	return v < 0 ? -r : r;
}

static void fireUpdate(Fire *f, Mario *m)
{
	if (f->state != FB_FLY) {
		const float *body = NULL;
		float ex = f->x, ey = f->y;
		if (f->state == FB_SMALL && f->frame < 12)
			body = smallBody;
		else if (f->state == FB_GROUND && f->frame < 10) {
			// the Ground Explosion is 10 pixels up in BowserFire1, which turns
			body = groundBody[f->frame];
			ex += 10 * sinf(f->rotation * DEG);
			ey -= 10 * cosf(f->rotation * DEG);
		} else if (f->state == FB_LARGE && f->frame < 12)
			body = nukeBody[f->frame];
		if (explosionHits(m, body, ex, ey)) {
			float side = m->x > f->x ? 1 : -1;
			if (f->state == FB_SMALL)
				marioHit(m, 1, 90, -3, 5 * side, 7, HIT_VOICE, false);
			else if (f->state == FB_GROUND)
				marioHit(m, 1, 90, -13, 3 * side, 7, HIT_VOICE, false);
			else
				marioHit(m, 2, 90, -9, 9 * side, 7, HIT_VOICE, false);
		}
		f->frame++;
		if (++f->count > 20)
			f->on = false;
		return;
	}
	if (f->follow) {
		float rot2 = atan2f(-(m->y - f->y), -(m->x - f->x)) / DEG;
		if (f->rot > 0) {
			f->rot = rot2;
			if (f->rot < -90)
				f->rotation -= 360;
		} else {
			f->rot = rot2;
			if (f->rot > 90)
				f->rotation += 360;
		}
		f->rotspeed = (f->rot - f->rotation) / 10; // rotdiv
		if (f->rotation > 520)
			f->rotation -= 360;
		if (f->rotation < -520)
			f->rotation += 360;
		f->rotspeed = fmaxf(-3, fminf(3, groundFriction(f->rotspeed, 0.1f, 1.15f))); // rotmaxspeed
		f->rotation += f->rotspeed;
		f->yspeed = -sinf(f->rotation * DEG) * f->speed;
		f->xspeed = -cosf(f->rotation * DEG) * f->speed;
	} else if (!f->bounce) {
		f->yspeed = -sinf(f->rotation * DEG) * f->speed;
		f->xspeed = -cosf(f->rotation * DEG) * f->speed;
	} else {
		f->yspeed = fminf(f->yspeed + marioGravity / 2, 10); // gravity / 2
		f->rotation = atan2f(-f->yspeed, -f->xspeed) / DEG;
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
	float box[4] = {f->x - 28.25f * 0.212f, f->y + 4.05f - 56.5f * 0.141f, f->x + 28.25f * 0.212f, f->y + 4.05f}, mb[4];
	if (marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(box, mb)) {
		f->rotation = 0;
		explode(f, false);
		return;
	}
	f->count++;
	if (f->count > FRAMERATE * 30)
		f->on = false;
	else if (f->bounce && f->count > f->lifetime) {
		f->rotation = 0;
		explode(f, false);
	}
}

// ---------- the clips ----------

static void showLabel(int l)
{
	if (c.label == l)
		return; // gotoAndStop on the frame it's on: the clip goes on
	c.label = l;
	c.cf = 0;
	c.playing = true;
	c.fresh = true;
	c.rot = 0;
	c.turning = false;
}

// "Fireball Attack", frame 0: towards Mario, at most 45 degrees up or down
static void atk1Start(const Mario *m)
{
	float r = atan2f(c.y - m->y, c.x - m->x) / DEG;
	if (c.dir < 0)
		r = r > 0 ? 180 - r : -180 - r;
	c.rotto = fmaxf(-45, fminf(45, r));
	c.rspeed = 10;
	c.turning = true;
	if (c.fireballs == 0) {
		c.fireball[0] = c.fireball[1] = c.fireball[2] = 0;
		c.fireballs = 3;
	}
	c.loops = c.fireballs;
}

// "Fireball Attack", frame 15: a fireball from Bowser's mouth
static void atk1Fire(void)
{
	int num = c.fireball[c.loops - 1];
	float X, Y, rotation;
	if (c.dir > 0) {
		float r = c.rot * DEG;
		X = cosf(r + (float)M_PI / 2) * -20 + cosf(r) * -45;
		Y = sinf(r + (float)M_PI / 2) * -20 + sinf(r) * -45;
		rotation = (rnd(20) - 15) + c.rot;
	} else {
		float r = -c.rot * DEG;
		X = cosf(r + (float)M_PI / 2) * -20 + cosf(r) * 45;
		Y = sinf(r + (float)M_PI / 2) * -20 + sinf(r) * 45;
		rotation = ((rnd(20) - 15) - c.rot) - 180;
	}
	addFire(c.x + X, c.y + Y, rotation, num);
}

static void summonOne(float yspeed)
{
	// GoombaSummon / BobombSummon: a KamekTriangleAttack from FrontGFX's (0, -600)
	kamekSummon(0, -600, frand() * 8 - 4, yspeed, rnd(2) != 0);
}

// "Fire Attack" (atk2): the flame's "body", frames 21-45 (while its onEnterFrame tests it)
static void atk2Hit(Mario *m)
{
	static const struct { int from, to; float a, d, tx, ty; } flame[] = {
		{21, 23, 1.214f, 0.631f, -69.5f, 8.35f}, {25, 32, 1.606f, 0.806f, -77.5f, 13.3f},
		{34, 45, 1.924f, 0.806f, -89.5f, 13.3f}};
	for (size_t i = 0; i < sizeof flame / sizeof flame[0]; i++) {
		if (c.cf < flame[i].from || c.cf > flame[i].to)
			continue;
		// its box (a Lineless Movieclip) turned with the clip, around the clip's origin
		float ox = c.x + labelAt[L_ATK2][0] * c.dir, oy = c.y + labelAt[L_ATK2][1];
		float r = c.rot * c.dir * DEG, cr = cosf(r), sr = sinf(r);
		float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
		for (int k = 0; k < 4; k++) {
			float lx = flame[i].tx + (k & 1 ? 28.25f : -28.25f) * flame[i].a;
			float ly = flame[i].ty - (k & 2 ? 56.5f : 0) * flame[i].d;
			lx *= c.dir;
			float wx = ox + lx * cr - ly * sr, wy = oy + lx * sr + ly * cr;
			x0 = fminf(x0, wx); x1 = fmaxf(x1, wx);
			y0 = fminf(y0, wy); y1 = fmaxf(y1, wy);
		}
		float box[4] = {x0, y0, x1, y1}, mb[4];
		if (m->blink <= 0 && marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(box, mb) &&
		    marioHit(m, 1, 90, 0, c.dir < 0 ? 3 : -3, 20, HIT_QUIET, false)) {
			m->yspeed = fminf(-16, m->yspeed);
			if (game.hp > 0)
				m->action = ACT_LAVA; // else "Faint", which the hurt clip leads to
		}
	}
}

static void hurt2Script(Mario *m, int f);

// the script of the clip's frame cf, as it gets there
static void clipScript(Mario *m)
{
	int f = c.cf;
	switch (c.label) {
	case L_MOVE: // "8-12 Bowser Turn"
		if (f == 0)
			c.playing = false;
		if (f == 6) {
			c.dir = -c.dir;
			c.attack = false;
		}
		break;
	case L_ATK1: // "Fireball Attack"
		if (f == 0)
			atk1Start(m);
		if (f == 15)
			atk1Fire();
		if (f == 22 && --c.loops <= 0) {
			c.rotto = 0;
			c.rspeed = 5;
		}
		if (f == 26 && c.loops > 0)
			c.cf = 12; // gotoAndPlay("loop"): frame 13 comes next
		if (f == 33) {
			c.attack = false;
			c.rot = 0;
		}
		break;
	case L_STOMP:
		if (f == 3)
			c.playing = false;
		break;
	case L_SUMMON: // "Summon Attack"
		if (f == 0)
			c.playing = false;
		if (f == 15)
			for (int i = 0; i < 4; i++)
				summonOne(11);
		if (f == 20) {
			for (int i = 0; i < 2; i++)
				summonOne(9);
			coinsDropBlue(rnd(600) - 300 + originX, -300 - rnd(50) + originY); // BlueCoinSummon
		}
		if (f == 28)
			c.scount = 0;
		if (f == 51) {
			if (c.scount > FRAMERATE * 6)
				c.cf = 52; // gotoAndPlay("end")
			else {
				c.cf = 50; // prevFrame(): stopped there, its onEnterFrame plays it again
				c.playing = false;
			}
		}
		if (f == 55) // _parent._parent.frame = "move", to the side it faces
			c.targetx = c.dir > 0 ? -200 : 200;
		break;
	case L_ATK2PRE: // "Atk2 Prepare"
		if (f == 0) {
			c.rotto = 25;
			c.rspeed = 15;
			c.turning = true;
		}
		if (f == 4)
			sfxPlay(SFX_BOWSER_INHALE);
		if (f == 40) {
			c.rotto = 0;
			c.rspeed = 10;
		}
		break;
	case L_ATK2: // "Fire Attack"
		if (f == 0) {
			c.rotto = -30;
			c.rspeed = 15;
			c.turning = true;
		}
		if (f == 13)
			sfxPlay(SFX_BOWSER_FIRE);
		if (f == 21)
			c.turning = false; // Layer 8's onEnterFrame: the flame's hitTest
		if (f == 46) {
			c.playing = false;
			c.turning = true;
		}
		if (f == 49) {
			c.rotto = -5;
			c.rspeed = 15;
		}
		if (f == 56) {
			c.rotto = 5;
			c.rspeed = 10;
		}
		if (f == 72)
			c.rspeed = 1;
		if (f == 80) {
			c.dir = -c.dir;
			c.attack = false;
		}
		break;
	case L_HURT: // "Hurt"
		if (f == 0) {
			c.yspeed = 5;
			c.xspeed = 0;
			sfxPlay(SFX_FLIPPERS);
		}
		if (f == 19)
			c.yspeed = 0;
		if (f == 22) {
			// frame = "move", facing the side it's on
			if (c.x < 0) {
				c.dir = 1;
				c.targetx = -200;
			} else {
				c.dir = -1;
				c.targetx = 200;
			}
		}
		break;
	case L_HURT2:
		hurt2Script(m, f);
		break;
	}
}

// the clip's own onEnterFrame, then its next frame
static void clipUpdate(Mario *m)
{
	if (c.fresh) {
		c.fresh = false;
		clipScript(m);
		return;
	}
	int f = c.cf;
	if (c.turning)
		c.rot -= (c.rot - c.rotto) / c.rspeed;
	switch (c.label) {
	case L_ATK2:
		if (f >= 21 && f <= 45)
			atk2Hit(m);
		if (f >= 61)
			c.targety = fmaxf(c.targety - 25, -200);
		break;
	case L_SUMMON:
		if (f >= 28)
			c.scount++;
		break;
	case L_HURT:
		if (f >= 9 && f < 14) {
			c.yspeed--;
			c.targety = -200;
		}
		c.yspeed *= 0.8f;
		break;
	}
	if (!c.playing)
		return;
	if (++c.cf >= clips[c.label].count)
		c.cf = 0;
	clipScript(m);
	// frame = "move" from the summon's end and the hurt clip: the car's code shows it next
	if ((c.label == L_SUMMON && c.cf == 55) || (c.label == L_HURT && c.cf == 22))
		showLabel(L_MOVE);
	else if (c.label == L_ATK2PRE && c.cf == 44) {
		// with (_parent._parent): targety = -50, frame = "atk2", to the other side
		c.targety = -50;
		c.targetx = c.x > 0 ? -200 : 200;
		showLabel(L_ATK2);
	}
}

// ---------- Hurt 2 ----------

static bool say(int box, const char *text, bool z)
{
	cinemaSetBox(box);
	cinemaSay(text);
	bool go = z && !c.zLast && cinemaFinished();
	if (go)
		cinemaSay(NULL);
	return go;
}

static const Room *theRoom;

static void setBack(int f)
{
	backFrame = f;
	if (f >= 1)
		slingInit(theRoom); // the Sling Star of BackGFX's frame 2
}

static void setFront2(void)
{
	if (front2)
		return;
	front2 = true;
	pipeRect = colAddRect(-210, -40, -178, 1); // Platforms, frame 2: the pipe
}

static void hurt2Script(Mario *m, int f)
{
	(void)m;
	if (f == 0) {
		c.yspeed = 5;
		c.xspeed = 0;
	}
	if (f < 15)
		sfxPrefetch(SFX_VOLCANO, LOAD_SOON);
	if (f == 15)
		sfxLoop(SFX_VOLCANO, true);
	if (f == 72)
		sfxPlay(SFX_EXPLODE9);
	if (f == 125) {
		c.yspeed = c.xspeed = 0;
		sfxLoop(SFX_VOLCANO, false);
	}
	if (f == 126 || f == 131 || f == 141 || f == 151 || f == 155)
		c.playing = false; // waiting for Z, or the save screen
	if (f == 135)
		musicPlay("romfs:/music/bowsertrapintro.ogg", "romfs:/music/bowsertraprepeat.ogg");
	if (f == 136)
		setBack(1);
	if (f == 146) {
		setBack(2);
		setFront2();
	}
	if (f == 155) {
		askedSave = true;
		game.askSave = true;
	}
	if (f == 160) {
		game.bowserKey3 = true;
		game.lvl8Keys |= LVL8_KEY_E;
		game.playpause = false;
		camOn = false;
		c.playing = false;
		c.code = 4;
	}
}

static void hurt2Update(Mario *m, bool z)
{
	int f = c.cf;
	if (f < 126) {
		camAt(c.x, c.y); // _root.Camcenter = the car
		if (f < 15) {
			c.yspeed *= 0.8f;
			if (f >= 9) {
				c.yspeed--;
				c.targety = -200;
			}
		} else {
			if (!m->air) {
				m->action = ACT_NONE;
				game.playpause = true;
			}
			c.yspeed *= 0.7f;
		}
		return;
	}
	if (f == 126 && say(3, "Bowser: Ha that robot was just a diversion!!", z))
		c.playing = true;
	if (f == 131 && say(3, "Bowser: It's too late Mario;  the Meteor is fully charged and ready to launch!!!   "
	                        "Soon, it will crash into Peach's Castle and decimate the World!!!  You Can Not Do Anything To Stop Me Now!!!!!", z))
		c.playing = true;
	if (f >= 136 && f < 146)
		camAt(0, -76.2f); // box1
	if (f >= 146 && f < 160)
		camAt(-190, -56.2f); // box2
	if (f == 141 && say(1, "A Sling-Star has appeared.", z))
		c.playing = true;
	if (f == 151 && say(1, "You can use this Warp-Pipe to return to Castle.", z))
		c.playing = true;
	if (f == 155 && askedSave && !game.askSave && !scoreActive()) {
		askedSave = false;
		c.playing = true; // DoneWithHighScores
	}
}

// ---------- the car's code ----------

static const char *const messages[] = {
	"Bowser: Hahaha!! Mario, You think that you can actually stop my Master Plan!!",
	"Bowser: The Meteor is almost ready to launch."};

static void cinema(Mario *m, bool z)
{
	if (c.code == 0) {
		holdMario = m->air; // Controll = false until he lands
		if (m->air)
			return;
		c.code = 1;
		c.messcount = 0;
		holdMario = false;
	}
	camAt(155.5f, -199); // box3
	if (c.code == 1) {
		m->action = ACT_CINEMA; // attack, "bosscinema"
		m->facing = -1;         // _xscale = -100
		game.playpause = true;
		if (c.messcount == 0) {
			c.messcount = 1;
			showLabel(L_TALK);
		}
		if (say(3, messages[c.messcount - 1], z)) {
			if (++c.messcount > 2) {
				c.code = 2; // end()
				c.count = 0;
			}
		}
		return;
	}
	// end(): Camcenter "None", 10 frames, then the fight
	camOn = false;
	if (++c.count > 10) {
		showLabel(L_IDLE);
		m->action = ACT_NONE;
		game.playpause = false;
		musicStop();
		musicPlay(NULL, MUSIC_KING_BOO); // StartBossMusic(): "Boss Music"
		// gotoAndStop(3)
		c.code = 3;
		c.attack = true;
		c.fireball[0] = c.fireball[1] = c.fireball[2] = 3;
		c.fireballs = 3;
		showLabel(L_ATK1);
	}
}

static void pickFireballs(void)
{
	// higher the number the harder: 0 red, 1 purple, 2 green, 3 cyan, 4 grey
	static const signed char sets[19][11] = {
		{0, 0, 0, -1}, {1, 1, -1}, {2, 0, -1}, {2, 2, -1}, {1, 4, -1}, {3, 3, 3, -1}, {3, 2, 0, -1}, {2, 2, 2, -1},
		{4, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1}, {4, 4, 4, -1}, {3, 2, 2, 3, -1}, {3, 1, 1, 3, -1}, {0, 1, 2, 3, 3, -1},
		{1, 1, 1, 1, -1}, {3, 4, 4, 3, -1}, {4, 4, 4, 4, 4, -1}, {3, 3, 3, 3, 3, 3, 3, -1},
		{2, 2, 2, 2, 2, 2, 2, 2, 2, 2, -1}, {1, 1, 1, 1, 1, 1, -1}};
	int n = rnd(7 + c.diffcounter) + c.diffcounter;
	if (n > 18)
		n = 18;
	c.fireballs = 0;
	while (sets[n][c.fireballs] >= 0)
		c.fireball[c.fireballs] = sets[n][c.fireballs], c.fireballs++;
}

static void fight(Mario *m)
{
	if (c.hp > 0) {
		// BackGFX.camCenter: between the car and Mario; the zoom with the distance
		camAt((c.x + m->x * 2) / 3, (c.y + m->y) / 2);
		float distance = hypotf(c.x - m->x, c.y - m->y);
		float zoom = cameraZoomTarget(), k = fmaxf(distance / 4 - 100, 0);
		if (zoom < 100 - k)
			zoom++;
		if (zoom > 95 - k)
			zoom--;
		cameraSetZoom(zoom);
	}
	int l = c.label;
	if (l == L_IDLE || !c.attack || (c.attack && (l == L_MOVE || l == L_SUMMON))) {
		c.y += sinf(c.sinwave);
		c.sinwave += 0.1f;
		if (!c.attack && l != L_MOVE) {
			c.y -= (c.y - c.targety) / 30;
			c.x -= (c.x - c.targetx) / 30;
		}
	} else {
		c.sinwave = 0;
	}
	if (!c.attack && ++c.aiwait >= 64 - c.diffcounter * 2) {
		if (++c.aicount > 6)
			c.aicount = 0;
		c.aiwait = 0;
		c.attack = true;
		bool other = c.aicount != 2 && c.aicount != 4 && c.aicount != 5;
		if (fabsf(c.x - m->x) < 80 && other) {
			c.yspeed = 0;
			showLabel(L_STOMP);
		} else if (other) {
			c.diffcounter = (3 - c.hp) * 3;
			pickFireballs();
			showLabel(L_ATK1);
		} else if (c.aicount == 2) {
			if (c.diffcounter2) {
				showLabel(L_ATK2PRE);
			} else {
				c.diffcounter2 = true;
				showLabel(L_MOVE);
				c.targetx = c.x > 0 ? -200 : 200;
			}
		} else if (c.aicount == 4) {
			showLabel(L_SUMMON);
			c.targetx = c.x > 0 ? -60 : 60;
		} else {
			showLabel(L_ATK2PRE);
		}
		l = c.label;
	}
	if ((l == L_MOVE || l == L_SUMMON) && c.attack) {
		c.y -= (c.y - c.targety) / 15;
		bool towards = c.targetx < 0 ? c.dir > 0 : c.dir < 0;
		bool before = c.targetx < 0 ? c.x + c.xspeed * 10 > c.targetx : c.x + c.xspeed * 10 < c.targetx;
		if (towards && before) {
			c.xspeed += c.targetx < 0 ? -1 : 1;
			c.xspeed *= 0.9f;
		} else {
			c.xspeed *= 0.9f;
			c.playing = true; // clip.frame.play()
		}
	}
	if (l == L_ATK2 && c.attack) {
		c.y -= (c.y - c.targety) / 20;
		bool towards = c.targetx < 0 ? c.dir > 0 : c.dir < 0;
		if (!towards) {
			c.xspeed *= 0.9f;
			c.playing = true;
		} else if (c.targetx < 0 ? c.x - 120 > c.targetx : c.x + 120 < c.targetx) {
			c.xspeed += c.targetx < 0 ? -0.25f : 0.25f;
			c.xspeed *= 0.94f;
		} else {
			c.xspeed *= 0.98f;
			c.playing = true;
		}
	}
	if (l == L_STOMP && c.attack) {
		if (++c.aiwait > 4) {
			c.yspeed += 1;
			if (c.y > -40)
				c.yspeed *= -1;
		}
		if (c.yspeed > 0) {
			c.xspeed = -(c.x - m->x) / 15;
		} else {
			c.x -= (c.x - c.targetx) / 20;
			c.xspeed = 0;
		}
		if (c.aiwait > 24 && c.yspeed > 0) {
			c.xspeed = c.yspeed = 0;
			c.targety = -200;
			c.aiwait = 0;
			c.attack = false;
		}
	}
	if (!c.attack)
		c.xspeed *= 0.9f;
	if (c.hp > 0) {
		float mb[4], feet[4], box[4];
		bool body = marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]);
		float side = m->x > c.x ? 1 : -1;
		carBox(0.566f, 0.938f, 0, 45.9f, box); // blade
		if (body && boxes(box, mb))
			marioHit(m, 1, 90, -5, 7 * side, 7, HIT_VOICE, false);
		carBox(0.472f, 1.875f, 17, -20.1f, box); // shell
		if (body && boxes(box, mb))
			marioHit(m, 1, 90, -5, 7 * side, 7, HIT_VOICE, false);
		carBox(0.943f, 1.25f, -12, -42.1f, box); // head
		if (marioFeetBox(m, &feet[0], &feet[1], &feet[2], &feet[3]) && boxes(box, feet) && m->yspeed > 0 && m->air &&
		    c.label == L_ATK2 && c.attack) {
			c.hp--;
			c.attack = true;
			showLabel(c.hp > 0 ? L_HURT : L_HURT2);
			c.diffcounter2 = false;
			if (m->action == ACT_GROUND) {
				m->yspeed = m->yspeed / 2 - 12;
				m->xspeed = m->xspeed / 2 + 7 * side;
			} else {
				m->yspeed = m->yspeed / 2 - 9;
				m->xspeed = m->xspeed / 1.5f + 8 * side;
			}
		}
	}
	c.x += c.xspeed;
	c.y += c.yspeed;
	if (!c.attack)
		showLabel(L_IDLE);
}

// ---------- the room ----------

bool clowncarInit(const Room *room)
{
	on = !strcmp(room->id, "8-12");
	theRoom = room;
	memset(fires, 0, sizeof fires);
	holdMario = camOn = askedSave = false;
	backFrame = 0;
	front2 = false;
	pipeRect = -1;
	if (!on) {
		clowncarExit();
		return true;
	}
	originX = room->origin_x;
	originY = room->origin_y;
	memset(&c, 0, sizeof c);
	c.x = c.targetx = 200;
	c.y = c.targety = -200.55f;
	c.dir = 1;
	c.hp = 3;
	c.diffcounter2 = true;
	c.label = L_IDLE;
	c.playing = true;
	if (game.lvl8Keys & LVL8_KEY_E) {
		// "reEntered from warp pipe": the car gone, BackGFX on frame 3, FrontGFX and Platforms on 2
		c.code = 4;
		c.y += 1500;
		c.hp = 0;
		backFrame = 2;
		setFront2();
	}
	if (!sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/clowncar.t3x");
	if (!animSheet)
		animSheet = C2D_SpriteSheetLoad("romfs:/gfx/clowncaranim.t3x");
	return sheet && animSheet && cinemaLoad();
}

bool clowncarOn(void)
{
	return on;
}

void clowncarExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	if (animSheet)
		C2D_SpriteSheetFree(animSheet);
	if (on) {
		cinemaFree();
		sfxLoop(SFX_VOLCANO, false);
	}
	sheet = animSheet = NULL;
	on = false;
	camOn = holdMario = false;
}

void clowncarUpdate(Mario *m, const MarioInput *in)
{
	if (!on || game.paused)
		return;
	bool z = in->pound;
	if (c.code < 3)
		cinema(m, z);
	else if (c.code == 3) {
		fight(m);
		if (c.label == L_HURT2)
			hurt2Update(m, z);
	}
	if (c.code < 4)
		clipUpdate(m);
	for (int i = 0; i < MAX_FIRES; i++)
		if (fires[i].on)
			fireUpdate(&fires[i], m);
	cinemaUpdate(z);
	c.zLast = z;
}

int clowncarBackFrame(void)
{
	return on ? backFrame : 0;
}

bool clowncarCamera(float *x, float *y)
{
	if (!on || !camOn)
		return false;
	*x = camX;
	*y = camY;
	return true;
}

bool clowncarHoldMario(void)
{
	return on && holdMario;
}

// ---------- drawing ----------

static void drawPic(int idx, float x, float y, float rot, float camX0, float camY0)
{
	const SpriteFrame *f = &clowncar_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->image);
	float px = x + originX - camX0, py = y + originY - camY0;
	float rr = img.subtex->width + img.subtex->height + abs(f->x) + abs(f->y);
	if (viewOutside(px, py, rr, rr, rr, rr))
		return;
	C2D_DrawParams p = {{px, py, img.subtex->width, img.subtex->height}, {-f->x, -f->y}, 0.5f, rot * DEG};
	C2D_DrawImage(img, &p, NULL);
}

void clowncarDraw(float camX0, float camY0)
{
	if (!on || !sheet)
		return;
	for (int i = 0; i < MAX_FIRES; i++) {
		const Fire *f = &fires[i];
		if (!f->on)
			continue;
		float r = f->rotation * DEG;
		if (f->state == FB_FLY) // "Bowser Fireball Clip" is 10 to the right in BowserFire1
			drawPic(clowncar_anim_fireball[f->color], f->x + 10 * cosf(r), f->y + 10 * sinf(r), f->rotation, camX0, camY0);
		else if (f->state == FB_SMALL && f->frame < 15)
			drawPic(clowncar_anim_expl_small[f->frame], f->x, f->y, 0, camX0, camY0);
		else if (f->state == FB_GROUND && f->frame < 13)
			drawPic(clowncar_anim_expl_ground[f->frame], f->x + 10 * sinf(r), f->y - 10 * cosf(r), f->rotation, camX0, camY0);
		else if (f->state == FB_LARGE && f->frame < 17)
			drawPic(clowncar_anim_expl_nuke[f->frame], f->x, f->y, 0, camX0, camY0);
	}
}

// a clip of export_anim.py on frame cf, in the car (its origin at x, y, mirrored
// by dir) where Animations puts it, turned by its _rotation
static void drawClip(int label, int cf, float camX0, float camY0)
{
	if (label < 0 || cf < 0 || cf >= clips[label].count)
		return;
	float ox = c.x + labelAt[label][0] * c.dir + originX - camX0, oy = c.y + labelAt[label][1] + originY - camY0;
	float r = c.rot * DEG, cr = cosf(r), sr = sinf(r);
	for (int i = clips[label].frames[cf]; i < clips[label].frames[cf + 1]; i++) {
		const AnimPart *p = &clips[label].parts[i];
		C2D_Image img = C2D_SpriteSheetGetImage(animSheet, p->piece);
		// world = S(dir, 1) R(rot) part
		float a = cr * p->a - sr * p->b, b = sr * p->a + cr * p->b;
		float cc = cr * p->c - sr * p->d, d = sr * p->c + cr * p->d;
		float tx = cr * p->tx - sr * p->ty, ty = sr * p->tx + cr * p->ty;
		a *= c.dir; cc *= c.dir; tx *= c.dir;
		float sx = hypotf(a, b), det = a * d - b * cc;
		float sy = sx > 0 ? det / sx : 0;
		float w = img.subtex->width * sx, h = img.subtex->height * sy;
		float px = ox + tx, py = oy + ty, rr = fabsf(w) + fabsf(h);
		if (viewOutside(px, py, rr, rr, rr, rr))
			continue;
		C2D_DrawParams dp = {{px, py, w, h}, {animFlipCenter(w), animFlipCenter(h)}, 0.5f, atan2f(b, a)};
		if (p->alpha >= 0.999f) {
			C2D_DrawImage(img, &dp, NULL);
		} else {
			C2D_ImageTint t;
			C2D_AlphaImageTint(&t, p->alpha);
			C2D_DrawImage(img, &dp, &t);
		}
	}
}

void clowncarDrawFront(float camX0, float camY0)
{
	if (!on || !sheet)
		return;
	if (front2)
		drawPic(clowncar_anim_pipe[0], -193.45f, -19.45f, 0, camX0, camY0);
	if (c.code < 4 || c.label == L_HURT2)
		drawClip(c.label, c.cf, camX0, camY0);
}
