// Bowser's Trap (8-E2-1) and the enemies it shares with other courses:
// - the Bully ("Bully Code"): runs at Mario when he's in its sight and on the
//   same ground, pushes him away, and is pushed by the dive, the spin and the
//   water (it can't be hurt: it goes out of the course, into lava, or nowhere);
// - the Thwomp ("Thwomp Clip"): falls after waittime (or once Mario has been
//   under it), waits on the ground, then goes back up; its "Thwomp Ground"
//   (Platforms) and "Thwomp Bplatforms" (BPlatforms) move with it;
// - 8-E2-1's Thwomp Elevator ("8-E2-1 Thwomp Elevator Path"): Bowser's
//   message the first time Mario stands on it, then it carries him up the
//   shaft (its timeline: motion tweens), and down again. The room's Thwomps
//   are on the second frame of its FrontGFX, where the elevator sends it once
//   the message is closed;
// - the "Golden Bullet Bill Launcher" and the "Gold Bullet Bill" it shoots
//   towards the camera's side (only the ones that fly straight are done);
// - the Penguin ("Penguin Code"): walks about at random, or flies ("State =
//   Flying"); Mario bumps into it, bounces on its head, and knocks it over with
//   the Turbo nozzle;
// - 2-2A's Switch (jumped on: Mario held on it, then bounced up) and the Water
//   Bottle (+5000 water, back after 30 seconds or once out of sight);
// - 2-3's Triangles: a diving Mario is pushed back while their moving box
//   passes under him (the ones in Platforms stay where they are drawn).
// Places are those of the ActionScript code (the room's origin at 0, 0).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "trap.h"
#include "ldlevel.h"
#include "mansion.h"
#include "lavaland.h"
#include "rainbow.h"
#include "koopas.h"
#include "platforms.h"
#include "powerups.h"
#include "camera.h"
#include "collision.h"
#include "enemies.h"
#include "game.h"
#include "params.h"
#include "sfx.h"
#include "signs.h"
#include "edges.h"
#include "music.h"
#include "world.h"
#include "water.h"
#include "trap_sprites.h"
#include "trap_tint_table.h"
#include "bill_sprites.h"

#define MAX_BULLIES 32
#define MAX_THWOMPS 96
#define MAX_LAUNCHERS 80 // 5-9 has 74
#define MAX_BILLS 40
#define MAX_PENGUINS 64
#define FRAMERATE 32 // _root.framerate

static C2D_SpriteSheet sheet;

// --- the instances' filters (Lethal Lava Land's Bullies and launchers) ------
static C2D_SpriteSheet tintSheets[TRAP_TINT_COUNT], billSheet;
static int tintNow;

static int trapTintOf(const char *params)
{
	int t = (int)paramNum(params, "ttint", 0);
	return t > 0 && t < TRAP_TINT_COUNT ? t : 0;
}

// the tinted image's top-left corner from the trap image's: up and left by its glow
static float trapPad(int image)
{
	if (tintNow && tintSheets[tintNow] && image < TRAP_TINT_IMAGES && trap_tint_map[tintNow][image] >= 0)
		return trap_tint_pad[tintNow];
	return 0;
}

static C2D_Image trapImage(int image)
{
	if (tintNow && tintSheets[tintNow] && image < TRAP_TINT_IMAGES && trap_tint_map[tintNow][image] >= 0)
		return C2D_SpriteSheetGetImage(tintSheets[tintNow], trap_tint_map[tintNow][image]);
	return C2D_SpriteSheetGetImage(sheet, image);
}

// the tint atlases the room's entities ask for are loaded, the others freed;
// the Bullet Bills' colors where there are launchers
static void loadTints(const Room *room, bool bills)
{
	bool need[TRAP_TINT_COUNT] = {0};
	for (int i = 0; i < room->entity_count; i++)
		need[trapTintOf(room->entities[i].text)] = true;
	for (int t = 1; t < TRAP_TINT_COUNT; t++) {
		if (need[t] && !tintSheets[t]) {
			char path[32];
			snprintf(path, sizeof(path), "romfs:/gfx/ttint%d.t3x", t);
			tintSheets[t] = C2D_SpriteSheetLoad(path);
		} else if (!need[t] && tintSheets[t]) {
			C2D_SpriteSheetFree(tintSheets[t]);
			tintSheets[t] = NULL;
		}
	}
	if (bills && !billSheet)
		billSheet = C2D_SpriteSheetLoad("romfs:/gfx/bills.t3x");
	else if (!bills && billSheet) {
		C2D_SpriteSheetFree(billSheet);
		billSheet = NULL;
	}
	tintNow = 0;
}

static int originX, originY;
static bool paused;
static bool r72; // 7-2: its Switch turns the triangles over (rainbow.c)
static const void *bullyCam; // _root.Camcenter = the Big Bully talking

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

// a Lineless Movieclip (56.5 x 56.5, its bottom middle at 0, 0) at (tx, ty)
// scaled a x d, in a clip at (x, y) scaled s
static void partBox(float x, float y, float s, float a, float d, float tx, float ty, float box[4])
{
	box[0] = x + (tx - 28.25f * a) * s;
	box[2] = x + (tx + 28.25f * a) * s;
	box[1] = y + (ty - 56.5f * d) * s;
	box[3] = y + ty * s;
}

static void thwompSound(float x, float y, float camX, float camY)
{
	// louder near the middle of the screen, silent 667 pixels away
	float d = sqrtf((camX - x) * (camX - x) + (camY - y) * (camY - y)) / 100 * 15;
	if (100 - fminf(fmaxf(d, 0), 100) >= 1)
		sfxPlay(rand() % 2 ? SFX_THWOMP2 : SFX_THWOMP1);
}

// --- Bully -------------------------------------------------------------------
typedef enum { B_IDLE, B_RUN, B_HURT, B_DEAD } BullyFrame;
typedef struct {
	float saveX, saveY, x, y, xspeed, yspeed, scale;
	float tall, wide; // restartvars(): 25 and 15 * scale, kept while 9-08's bully1 grows
	bool air, seeing, right;
	int stun, deadcount, anim;
	BullyFrame frame;
	// "Big Bully Code" (2-4's Chief Chilly): drawn at scale * 50 %, 3 HP lost in
	// the lava, its message first when restart is false
	bool big, restart;
	int hp, intro, count; // intro: 0 waiting for Mario, 1 message, 2 closing, 3 fighting
	float jumpy, bounceto;
	char message[200];   // "Message", up to the next setting (5-8's has restart and xmin after it)
	bool hasMessage;
	int tint; // port: its instance's filter ("ttint")
	// 5-8's: its enterFrame keeps _x within [xmin, xmax] (port: "xmin", "xmax")
	bool clamp;
	float xmin, xmax;
	// 9-08's bully1: its enterFrame sets scale from its HP (3: 2, 2: 2.5, 1: 3,
	// 0: shrinking by 0.025 down to 0.5) (port: "hpscale")
	bool hpscale;
} Bully;
static Bully bullies[MAX_BULLIES];
static int bullyCount;

static void bullyRestart(Bully *b)
{
	b->x = b->saveX;
	b->y = b->saveY;
	b->deadcount = 0;
	b->hp = 3;
	b->xspeed = b->yspeed = 0;
	b->frame = B_IDLE;
	b->stun = 0;
	b->tall = 25 * b->scale;
	b->wide = 15 * b->scale;
}

// Moveright / Moveleft: only run on where there's ground ahead (no lava)
static bool bullyGround(const Bully *b, int dir)
{
	for (int x2 = 5; x2 < (b->big ? 55 : 25); x2 += 7) {
		float xs = dir * x2 + b->xspeed * (b->big ? 12 : 7), adding = 3;
		for (float ys = -5; ys < 30; ys += (adding += 0.5f)) {
			adding = fminf(adding, 5);
			if (colLava(b->x + xs, b->y + ys))
				continue;
			if (anyAt(b->x + xs, b->y + ys))
				return true;
			if (waterHit(b->x + xs, b->y + ys)) // this column looks no further down
				break;
		}
	}
	return false;
}

static bool turboOn(const Mario *m, const MarioInput *in)
{
	return fabsf(m->xspeed) > 7 && in->fludd && m->power >= 100 && m->water > 0 && m->fludd == FLUDD_TURBO;
}

// "Big Bully Code" with restart = false: Mario stepping on its box (in front of
// it) starts its message, then the boss music and the fight
static void bigBullyIntro(Bully *b, Mario *m, const MarioInput *in)
{
	b->x = b->saveX;
	b->y = b->saveY;
	float cs = b->scale / 2;
	if (b->intro == 0) {
		float box[4], f[4];
		partBox(b->x + 48.5f * cs * (b->right ? 1 : -1), b->y, cs, 3.539f, 0.265f, 0, 10.5f, box);
		if (marioFeetBox(m, &f[0], &f[1], &f[2], &f[3]) && boxes(box, f) && m->action == ACT_NONE && !m->air) {
			m->action = ACT_CINEMA;
			m->facing = 1; // _xscale = 100
			game.playpause = true;
			musicStop();
			signsPlayMessage(b->hasMessage ? b->message : "");
			b->intro = 1;
			b->count = 0;
			bullyCam = b;
		}
		return;
	}
	game.playpause = true;
	if (b->intro == 1) {
		if (++b->count > 5 && in->pound) {
			signsStopMessage();
			b->intro = 2;
			b->count = 0;
		}
		return;
	}
	if (++b->count > 5) {
		m->action = ACT_NONE;
		game.playpause = false;
		musicPlay(MUSIC_BOSS_INTRO, MUSIC_BOSS); // StartBoss64Music()
		edgesSetFrame(2);                        // Edge, CamEdge: gotoAndStop(2)
		b->intro = 3;
		bullyCam = NULL;
	}
}

static void bullyUpdate(Bully *b, Mario *m, const MarioInput *in, float camX, float camY)
{
	if (b->frame == B_DEAD)
		return;
	b->stun = b->stun > 0 ? b->stun - 1 : 0;
	if (b->big && !b->restart && b->intro < 3) {
		bigBullyIntro(b, m, in);
		return;
	}
	// _root.currentCamX/Y: Camcenter, Mario himself, not the view (held in the
	// Big Bully's arena by its CamEdge: walking away has to end the fight)
	(void)camX;
	(void)camY;
	if (fabsf(m->x - b->x) >= (b->big ? 500 : 600) || fabsf(m->y - b->y) >= 600) {
		if (b->big && !b->restart) {
			// back to its place and its first frame, the room's music again
			bullyRestart(b);
			b->intro = 0;
			musicPlayRoom(worldRoom()->id);
		}
		return;
	}
	float s = b->scale, tall = b->tall, wide = b->wide;
	float cs = b->big ? s / 2 : s; // the clip's scale
	if (anyAt(b->x, b->y)) {
		if (b->air && fabsf(b->yspeed) > 3)
			b->yspeed = fmaxf(-b->yspeed * 0.7f, b->yspeed * 0.7f);
		else if (b->air)
			b->yspeed = 0;
		b->yspeed = fminf(b->yspeed, 0);
		b->air = false;
	} else {
		b->air = true;
	}
	for (int n = 0; n < 200 && colSolid(b->x + wide, b->y - tall / 2); n++) {
		b->x--;
		b->xspeed = fmaxf(b->xspeed * 0.7f, -b->xspeed * 0.7f);
	}
	for (int n = 0; n < 200 && colSolid(b->x - wide, b->y - tall / 2); n++) {
		b->x++;
		b->xspeed = fminf(b->xspeed * 0.7f, -b->xspeed * 0.7f);
	}
	for (int n = 0; n < 100 && anyAt(b->x, b->y + 3) && !(colSolid(b->x, b->y - 1) || colSemi(b->x, b->y - 3)); n++)
		b->y++;
	for (int n = 0; n < 100 && (colSolid(b->x, b->y - 1) || colSemi(b->x, b->y - 3)); n++)
		b->y--;
	for (int n = 0; n < 100 && colSolid(b->x, b->y - tall); n++)
		b->y--;
	if (b->air)
		b->yspeed = fminf(b->yspeed + 1, 7);

	float body[4], head[4], eye[4], mbody[4], mfeet[4];
	if (b->big) {
		partBox(b->x, b->y, cs, 0.442f, 0.389f, 0, -0.1f, body);
		partBox(b->x, b->y, cs, 0.442f, 0.212f, 0, -27.15f, head);
	} else {
		partBox(b->x, b->y, s, 0.2654f, 0.2121f, 0, -1.1f, body);
		partBox(b->x, b->y, s, 0.2654f, 0.2121f, 0, -11.1f, head);
	}
	// "Goomba Eyesight" at (0.1, -13) scaled 0.957 x 1.058, _xscale 50 / scale
	// (the Big Bully's eye isn't scaled down)
	float ew = b->big ? cs : 0.5f;
	eye[0] = b->x + 0.1f * cs - 209 * 0.957f * ew;
	eye[2] = b->x + 0.1f * cs + 209 * 0.957f * ew;
	eye[1] = b->y + (-13 - 63 * 1.058f) * cs;
	eye[3] = b->y + (-13 + 35 * 1.058f) * cs;
	bool hasBody = marioBodyBox(m, &mbody[0], &mbody[1], &mbody[2], &mbody[3]);
	bool hasFeet = marioFeetBox(m, &mfeet[0], &mfeet[1], &mfeet[2], &mfeet[3]);
	bool touch = hasBody && boxes(body, mbody);
	bool mRight = m->x > b->x;

	if (!b->air && b->frame != B_HURT) {
		if (hasBody && boxes(eye, mbody) && b->stun == 0) {
			b->seeing = true;
			if (fabsf(m->x - b->x) < 300) {
				int dir = mRight ? 1 : -1;
				b->right = mRight;
				if (bullyGround(b, dir))
					b->xspeed -= (dir > 0 ? fminf((b->xspeed - 7) / 13, 0) : fmaxf((b->xspeed + 7) / 13, 0)) * s;
			}
		} else {
			b->seeing = false;
		}
	}
	if (!b->air)
		b->xspeed = groundFrictionF(b->xspeed, 0.1f, 1.05f);
	// Enemyhurt (explosions)
	bool hl = enemiesHurtAt(b->x - wide, b->y - tall / 2), hr = enemiesHurtAt(b->x + wide, b->y - tall / 2);
	if (hl && hr) {
		b->yspeed -= 3 / 5.0f / s;
		b->xspeed += (frand() * 2 - 1 - b->xspeed / 1.5f) / s;
		b->y -= 3;
	} else if (hl || hr) {
		b->yspeed -= 3 / 5.0f / s;
		b->xspeed += hl ? fmaxf((6 - b->xspeed / 1.5f) / s, 0) : fminf((-6 - b->xspeed / 1.5f) / s, 0);
		b->y -= 3;
	}
	bool dive = m->action == ACT_DIVE;
	if (touch && dive && fabsf(m->xspeed) > 5) {
		b->frame = B_HURT;
		b->stun = 15;
		float mx = mRight ? fmaxf(b->xspeed, 0) : fminf(b->xspeed, 0);
		m->xspeed = m->xspeed * 0.5f + mx * 0.3f + (mRight ? 3 : -3);
		b->yspeed -= fabsf((m->xspeed / 2 + 1) / 7) / s;
		b->xspeed += (m->xspeed / 1.5f - b->xspeed / 1.5f) * 5 / s;
		b->y -= 3;
	}
	if (marioWaterHits(m, body) || marioWaterHits(m, head)) {
		b->frame = B_HURT;
		b->stun = 15;
		b->yspeed -= 1.5f / s;
		if (m->action == ACT_SPIN) {
			float mx = b->xspeed, push = b->big ? 2.5f : 1.5f, back = b->big ? 3 : 5;
			m->xspeed = m->xspeed * 0.7f + mx * 0.3f + (mRight ? push : -push);
			b->xspeed = b->xspeed * 0.7f + (mRight ? -back : back) / s;
			if (b->big)
				b->stun = 12;
		} else {
			// Mario's _xscale > 0: he faces left
			bool strong = m->fludd == FLUDD_TURBO || (m->fludd == FLUDD_HOVER && dive);
			float push = m->facing > 0 ? -1 : 1;
			if (strong) {
				b->xspeed = b->xspeed * 0.9f - push * 2 / s + m->xspeed / 2;
				b->stun = 7;
				float mx = mRight ? fmaxf(b->xspeed, 0) : fminf(b->xspeed, 0);
				m->xspeed = m->xspeed * 0.3f + mx * 0.3f + (mRight ? 3 : -3);
			} else {
				b->xspeed = b->xspeed * 0.9f + push * 2 / s;
			}
		}
		b->y -= 3;
	}
	if (hasFeet && boxes(head, mfeet) && m->yspeed > 1 && m->action == ACT_NONE) {
		sfxPlay(rand() % 2 ? SFX_THWOMP2 : SFX_THWOMP1);
		b->stun = 15;
		float mx = b->xspeed;
		b->xspeed += mRight ? -m->yspeed / 1.5f - 2 + m->xspeed / 2 : m->yspeed / 1.5f + 2 + m->xspeed / 2;
		m->yspeed = m->yspeed / 2 - 9 - fabsf(mx) / 2;
		m->xspeed = m->xspeed * -0.5f + mx * 0.7f;
	}
	bool strongDive = dive && fabsf(m->xspeed) > 5;
	if (b->stun <= 0 && b->frame != B_HURT && touch && !strongDive && !turboOn(m, in)) {
		sfxPlay(rand() % 2 ? SFX_THWOMP2 : SFX_THWOMP1);
		b->stun = 3;
		float mx = m->xspeed;
		marioHit(m, 0, 0, 5, b->xspeed + (mRight ? 3 : -3) + b->xspeed / 2, 13, HIT_QUIET, false);
		b->frame = B_HURT;
		b->yspeed -= 3;
		b->xspeed = b->xspeed * -0.3f + mx * 0.3f;
	}
	if (b->frame == B_HURT && touch && !(dive && fabsf(m->xspeed) > 0.3f) && !turboOn(m, in)) {
		marioHit(m, 0, 0, 0, mRight ? 1 : -1, 0, HIT_QUIET, false);
		b->xspeed -= (m->xspeed + b->xspeed) * 0.3f;
	}
	if (b->frame == B_HURT && !b->air && fabsf(b->yspeed) < 3)
		b->frame = B_IDLE;
	if (b->frame != B_HURT)
		b->frame = b->seeing || fabsf(b->xspeed) > 1 ? B_RUN : B_IDLE;
	if (colLava(b->x, b->y) && b->frame != B_DEAD) {
		if (b->big && --b->hp > 0) {
			b->yspeed = b->jumpy;
			float to = isnan(b->bounceto) ? b->saveX : b->bounceto;
			b->xspeed = fmaxf(fminf(-(b->x - to) / 10, 7), -7);
			for (int n = 0; n < 300 && colLava(b->x, b->y + 1); n++)
				b->y--;
			b->frame = B_HURT;
		} else {
			b->frame = B_DEAD;
		}
	}
	if (b->frame == B_RUN)
		b->anim = (b->anim + 1) % 39;
	else
		b->anim = 0;
	b->xspeed = fmaxf(fminf(b->xspeed, 15), -15);
	b->x += b->xspeed;
	b->y += b->yspeed;
}

// --- Thwomp ------------------------------------------------------------------
typedef enum { T_IDLE, T_GROUND } ThwompFrame;
typedef struct {
	float x, y, startY, yspeed, scale, ycutoff;
	bool mariowait, counting;
	bool frame2; // 8-E2-1 FrontGFX's frame 2: only once Bowser's elevator message is over
	float count, waittime, groundwait, fallspeed, fallaccel, xrange;
	ThwompFrame frame;
	int ground, platform; // colAddShape
} Thwomp;
static Thwomp thwomps[MAX_THWOMPS];
static int thwompCount;
static bool thwompsOn; // FrontGFX on its second frame

static void thwompPlace(Thwomp *t)
{
	colPlaceShape(t->ground, t->x, t->y, 0, t->scale, t->scale);
	colPlaceShape(t->platform, t->x, t->y, 0, t->scale, t->scale);
}

// is (x, y) in the room's ground, leaving out the Thwomp's own shapes?
static bool groundUnder(const Thwomp *t, float x, float y)
{
	colEnableShape(t->ground, false);
	colEnableShape(t->platform, false);
	bool hit = anyAt(x, y);
	colEnableShape(t->ground, true);
	colEnableShape(t->platform, true);
	return hit;
}

static void thwompUpdate(Thwomp *t, const Mario *m, float camX, float camY)
{
	if (fabsf(camX - t->x) >= 600 || fabsf(camY - t->y) >= 600)
		return;
	if (t->mariowait) {
		if (fabsf(m->x - t->x) < t->xrange && m->y - t->y > 0)
			t->counting = true;
		if ((t->counting && t->frame == T_IDLE) || t->frame == T_GROUND)
			t->count++;
	} else {
		t->count++;
	}
	if (t->frame == T_IDLE && t->count > t->waittime) {
		t->counting = false;
		t->yspeed = fminf(t->yspeed + t->fallaccel, t->fallspeed);
		if (groundUnder(t, t->x, t->y)) {
			t->count = 0;
			t->frame = T_GROUND;
			t->yspeed = 0;
			thwompSound(t->x, t->y, camX, camY);
		}
	}
	if (t->frame == T_GROUND && t->count > t->groundwait) {
		if (t->y - t->ycutoff >= t->startY) {
			t->yspeed = fmaxf(t->yspeed - 0.1f, -3);
		} else {
			t->yspeed += 0.1f;
			if (t->yspeed >= 0) {
				t->count = 0;
				t->yspeed = 0;
				t->frame = T_IDLE;
			}
		}
	}
	for (int n = 0; n < 50 && colSemi(t->x, t->y - 1) && groundUnder(t, t->x, t->y - 1); n++)
		t->y--;
	for (int n = 0; n < 6 && colSolid(t->x, t->y - 1) && groundUnder(t, t->x, t->y - 1); n++)
		t->y--;
	int repeats = (int)roundf(fabsf(t->yspeed) / 5) + 1;
	for (int i = 0; i < repeats; i++) {
		t->y += t->yspeed / repeats;
		if (t->yspeed > 0 && groundUnder(t, t->x, t->y - 1))
			break;
	}
	thwompPlace(t);
}

static void thwompsShow(void)
{
	thwompsOn = true;
	for (int i = 0; i < thwompCount; i++) {
		colEnableShape(thwomps[i].ground, true);
		colEnableShape(thwomps[i].platform, true);
	}
}

// --- 8-E2-1's Thwomp Elevator ----------------------------------------------------
// its timeline: 0 waits for Mario on "box" (a Blank Movieclip at (0, -30) scaled
// 3.49 x 0.9375), Bowser's message, closed with Z on 5; 11 lets go of Mario,
// FrontGFX.gotoAndStop(2); 12 "repeat" waits for Mario standing on it; the
// platform's place on each keyframe (motion tweens, eased by "acceleration");
// 582 waits again (or for Mario 1000 below the origin); 1105: back to 12
static const struct { short f; float x, y; short ease; } liftKeys[] = {
	{0, 0, 0, 0}, {12, 0, 0, 0}, {14, -2, 0, 0}, {16, 0.8f, -0.2f, 0}, {19, 0, -0.5f, 100}, {49, 0, -20.2f, 0},
	{504, 0, -618.3f, -100}, {534, 0, -637, 0}, {582, 0, -637, 0}, {584, -2, -637, 0}, {586, 2, -637, 0},
	{589, 0, -637, 100}, {619, 0, -618.3f, 0}, {1074, 0, -20.2f, -100}, {1104, 0, -0.5f, 0}, {1105, 0, -0.5f, 0},
};
static struct {
	bool on;
	float x, y;       // the path clip
	float px, py;     // the platform, from it
	int frame, count, shape;
	bool landed, played, zHeld;
} lift;

static void liftPlace(int f, float *x, float *y)
{
	int n = sizeof(liftKeys) / sizeof(liftKeys[0]);
	for (int i = 1; i < n; i++) {
		if (f > liftKeys[i].f)
			continue;
		float t = (float)(f - liftKeys[i - 1].f) / (liftKeys[i].f - liftKeys[i - 1].f);
		// Flash's ease: 100 slows down at the end, -100 at the start
		float e = liftKeys[i - 1].ease / 100.0f;
		t = e > 0 ? t + e * t * (1 - t) : t + e * t * (1 - t);
		*x = liftKeys[i - 1].x + (liftKeys[i].x - liftKeys[i - 1].x) * t;
		*y = liftKeys[i - 1].y + (liftKeys[i].y - liftKeys[i - 1].y) * t;
		return;
	}
	*x = liftKeys[n - 1].x;
	*y = liftKeys[n - 1].y;
}

static void liftUpdate(Mario *m, const MarioInput *in)
{
	if (lift.frame == 0) {
		if (game.playpause || lift.count++ <= 3)
			return;
		lift.count = 5;
		float f[4], box[4];
		partBox(lift.x, lift.y, 1, 3.49f, 0.9375f, 0, -30, box);
		if (marioFeetBox(m, &f[0], &f[1], &f[2], &f[3]) && boxes(box, f) && !m->air && m->yspeed > -3 &&
		    m->action == ACT_NONE) {
			signsPlayMessage("Bwahahahahaha!! Mario, you may have made it this far in my trap, but you'll never get past my Evil Elevator!!");
			game.playpause = true;
			m->xspeed = m->yspeed = 0;
			lift.frame = 1;
			lift.zHeld = true;
		}
		return;
	}
	if (lift.frame >= 1 && lift.frame < 5) {
		lift.frame++;
		return;
	}
	if (lift.frame == 5) {
		// _root.KeyZ() (L here): a new press closes the message
		if (!in->pound)
			lift.zHeld = false;
		if (in->pound && !lift.zHeld) {
			signsStopMessage();
			lift.frame = 6;
		}
		return;
	}
	if (lift.frame < 11) {
		lift.frame++;
		if (lift.frame == 11) {
			game.playpause = false;
			// _root.Course.FrontGFX.gotoAndStop(2): the Thwomps appear
			thwompsShow();
		}
		return;
	}
	if (game.playpause)
		return;
	if (lift.frame == 11)
		lift.frame = 12;
	if (lift.frame == 12 || lift.frame == 582) {
		if (lift.played)
			lift.frame++;
		else if ((lift.landed && m->yspeed >= -3) || (lift.frame == 582 && m->y > -1000))
			lift.played = true;
	} else {
		lift.frame++;
		if (lift.frame == 582 || lift.frame >= 1105) {
			if (lift.frame >= 1105)
				lift.frame = 12;
			lift.played = false;
			lift.landed = false;
		}
	}
	float nx, ny;
	liftPlace(lift.frame, &nx, &ny);
	float dx = nx - lift.px, dy = ny - lift.py;
	lift.px = nx;
	lift.py = ny;
	float x = lift.x + lift.px, y = lift.y + lift.py;
	// the platform carries Mario: the old place, then the new one
	colPlaceShape(lift.shape, x - dx, y - dy, 0, 1, 1);
	if (colShapeHit(lift.shape, m->x + dx, m->y + dy + 3)) {
		m->x += dx;
		m->y += dy;
		if (dy > 0)
			m->y++;
		colPlaceShape(lift.shape, x, y, 0, 1, 1);
		if (colShapeHit(lift.shape, m->x, m->y - 3))
			m->y--;
		if (!lift.landed)
			m->xspeed -= dx;
		lift.landed = true;
	} else {
		if (lift.landed) {
			m->xspeed += dx;
			m->yspeed += dy / 2;
		}
		lift.landed = false;
	}
	colPlaceShape(lift.shape, x, y, 0, 1, 1);
}

// --- Golden Bullet Bill Launcher -----------------------------------------------
// Its timeline: 0 counts (stop()), 1-25 the shot, the Bullet Bill on 21, then
// back to 0 (count = 0).
typedef struct {
	float x, y, rotation, count, waittime;
	bool addrandomly, onlyright, onlyleft, lockedside, playing, right;
	int limit, total, frame;
	int tint;    // port: its instance's filter ("ttint")
	int color;   // its Bullet Bills' frame ("frame": Red, Gold...), in bill_labels
	float speed; // theirs (4 by default)
	int front;   // 9-08: there on that frame of FrontGFX only ("fgframe"), 0: always
} Launcher;
static Launcher launchers[MAX_LAUNCHERS];
static int launcherCount;

// "Gold Bullet Bill" (eat = false: its clip stays on frame 1), on the frame its
// launcher's "frame" names
typedef struct {
	bool on, destroyed;
	float x, y, rotation, yscale, speed;
	int counter, color;
	Launcher *parent;
} Bill;
static Bill bills[MAX_BILLS];

static void billShoot(Launcher *l)
{
	for (int i = 0; i < MAX_BILLS; i++) {
		Bill *b = &bills[i];
		if (b->on)
			continue;
		memset(b, 0, sizeof *b);
		float r = l->rotation * (float)M_PI / 180, d = l->right ? 15 : -15;
		b->on = true;
		b->parent = l;
		b->x = l->x + cosf(r) * d;
		b->y = l->y + sinf(r) * d;
		b->rotation = l->rotation;
		b->yscale = 1;
		b->speed = l->speed;
		b->color = l->color;
		if (!l->right) {
			// _xscale < 0: turned around, upside down
			b->rotation += 180;
			b->yscale = -1;
		}
		l->total++;
		return;
	}
}

static void launcherUpdate(Launcher *l, float camX, float camY)
{
	if (l->playing) {
		l->frame++;
		if (l->frame == 21) {
			if (l->onlyright)
				l->right = true;
			if (l->onlyleft)
				l->right = false;
			billShoot(l);
		}
		if (l->frame < 26)
			return;
		l->frame = 0;
		l->playing = false;
		l->count = 0;
	}
	if (fabsf(camX - l->x) >= 1000 || fabsf(camY - l->y) >= 1000)
		return;
	l->count += l->addrandomly ? 2 + frand() : 1;
	if (l->count <= l->waittime)
		return;
	l->count = 0;
	float r = fmodf(l->rotation + 360, 360);
	l->right = r == 180 ? camX - l->x <= 0 : r == 90 ? camY - l->y >= 0 : r == 270 ? camY - l->y <= 0 : camX - l->x >= 0;
	if (((!(l->onlyright && !l->right) && !(l->onlyleft && l->right)) || l->lockedside) && (l->limit < 0 || l->total < l->limit))
		l->playing = true;
}

// a Lineless Movieclip of the Bullet Bill, as a box in the room (hitTest()
// takes the bounds of the turned clip)
static void billBox(const Bill *b, float a, float d, float tx, float ty, float box[4])
{
	float r = b->rotation * (float)M_PI / 180, c = cosf(r), s = sinf(r);
	float xs[2] = {tx - 28.25f * a, tx + 28.25f * a}, ys[2] = {(ty - 56.5f * d) * b->yscale, ty * b->yscale};
	box[0] = box[1] = 1e9f;
	box[2] = box[3] = -1e9f;
	for (int i = 0; i < 4; i++) {
		float px = xs[i & 1], py = ys[i >> 1];
		float x = b->x + px * c - py * s, y = b->y + px * s + py * c;
		box[0] = fminf(box[0], x);
		box[2] = fmaxf(box[2], x);
		box[1] = fminf(box[1], y);
		box[3] = fmaxf(box[3], y);
	}
}

static void billUpdate(Bill *b, Mario *m, const MarioInput *in, float camX, float camY)
{
	if (fabsf(camX - b->x) >= 600 || fabsf(camY - b->y) >= 600) {
		b->parent->total--;
		b->on = false;
		return;
	}
	enemiesAddHurtBox(b->x, b->y, 0.22f, 0.35f, 2);
	if (fabsf(m->x - b->x) < 100 && fabsf(m->y - b->y) < 100) {
		float body[4], body2[4], f[4], mb[4];
		billBox(b, 0.389f, 0.336f, -1, 9.35f, body);
		billBox(b, 0.177f, 0.177f, -1, 4.95f, body2);
		if (!b->destroyed && marioWaterHits(m, body)) {
			if (m->action == ACT_SPIN) {
				b->destroyed = true;
				sfxPlay(SFX_FLIPPERS);
			}
			if (m->action == ACT_GROUND) {
				m->yspeed = -10;
				b->destroyed = true;
				sfxPlay(SFX_FLIPPERS);
			}
		}
		bool stomp = marioFeetBox(m, &f[0], &f[1], &f[2], &f[3]) && boxes(body, f) && m->air && m->yspeed > -3;
		if (stomp && !b->destroyed) {
			m->yspeed = -11;
			if (in->jump)
				m->yspeed -= 2;
			b->destroyed = true;
			m->power = fminf(m->power + 25, TOTAL_POWER);
			sfxPlay(SFX_FLIPPERS);
		}
		if (!b->destroyed && !stomp && marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(body2, mb)) {
			marioHit(m, 1, 90, -5, m->x > b->x ? 7 : -7, 7, HIT_VOICE, false);
			b->destroyed = true;
		}
	}
	if (b->destroyed) {
		b->rotation += 15;
		b->y += b->counter;
		b->counter++;
		if (b->counter > 32) {
			b->parent->total--;
			b->on = false;
			return;
		}
	}
	// chase = false: it flies straight
	float r = b->rotation * (float)M_PI / 180;
	b->x += cosf(r) * b->speed;
	b->y += sinf(r) * b->speed;
}

// -----------------------------------------------------------------------------

// ---------- Penguin ----------

enum { P_IDLE, P_WALK, P_JUMP, P_TUMBLE, P_FLYD, P_FLYU, P_TURN };

typedef struct {
	float x, y, xspeed, yspeed, scale, walkspeed;
	bool flying, idle, air, tumble;
	int dir;            // movedirection: 1 right, -1 left
	bool faceRight;     // _xscale < 0
	float randomnum, walkDistance, randomIdleTime, randomWalkDistance, idleTime;
	int turncount, randomturncount;
	float flyingcoswave, startY, rot, rotspeed;
	int frame, anim;
} Penguin;

static Penguin penguins[MAX_PENGUINS];
static int penguinCount;

static bool penguinHit(float x, float y)
{
	// HitTest(ground, X, Y): ground.hitTest(X, Y) || BPlatforms.hitTest(_x, _y)
	(void)x;
	return colSemi(x, y);
}

// Moveright() / Moveleft(): on, unless there's no ground ahead
static void penguinMove(Penguin *p, int dir)
{
	bool offground = true;
	for (int x2 = 15; x2 < 40; x2 += 10) {
		float xs = dir * x2 + p->xspeed * 7, adding = 3;
		for (float ys = -5; ys < 30; ys += (adding += 0.5f)) {
			if (adding > 5)
				adding = 5;
			float px = p->x + xs, py = p->y + ys;
			if (colLava(px, py))
				continue;
			if (colSolid(px, py) || colSemi(px, py)) {
				offground = false;
				break;
			}
			if (waterHit(px, py)) {
				offground = true;
				break;
			}
		}
	}
	if (!offground) {
		if (p->frame != P_TURN)
			p->xspeed += (dir * p->walkspeed - p->xspeed) / 5;
	} else {
		p->randomnum = 0;
	}
}

static void penguinUpdate(Penguin *p, Mario *m, const MarioInput *in, float camX, float camY)
{
	if (game.playpause || fabsf(camX - p->x) >= 1000 || fabsf(camY - p->y) >= 1000)
		return;
	if (!p->flying && !p->tumble && p->walkDistance > 0) {
		if (!p->idle) {
			penguinMove(p, p->dir);
			p->faceRight = p->dir > 0;
			p->frame = P_WALK;
			p->randomnum += frand() * p->randomWalkDistance + 1;
			if (p->randomnum > p->walkDistance) {
				p->idle = true;
				p->randomnum = 0;
			}
		} else {
			p->frame = P_IDLE;
			p->xspeed = groundFrictionF(p->xspeed, 0.5f, 1.2f);
			p->randomnum += frand() * p->randomIdleTime + 1;
			p->turncount += rand() % 5 + 2;
			if (p->turncount > p->randomturncount) {
				p->randomturncount = rand() % 80 + 20;
				p->turncount = 0;
				p->dir = -p->dir;
				p->faceRight = p->dir > 0;
			}
			if (p->randomnum > p->idleTime) {
				p->idle = false;
				p->randomnum = 0;
				p->idleTime = rand() % 120 + 80;
				p->randomturncount = rand() % 50 + 50;
				p->walkDistance = rand() % 120 + 80;
			}
		}
	}
	if (p->flying) {
		p->flyingcoswave += 0.1f;
		p->yspeed = cosf(p->flyingcoswave) * 0.75f;
		p->y += (p->startY - p->y) / 50;
		if (!p->idle) {
			p->xspeed = (p->xspeed + p->dir * p->walkspeed / 6) * 0.7f;
			p->faceRight = p->dir > 0;
			p->frame = p->yspeed > 0 ? P_FLYD : P_FLYU;
			p->randomnum += 1;
			if (p->randomnum > p->walkDistance && p->walkDistance > 0) {
				p->idle = true;
				p->randomnum = 0;
			}
		} else {
			p->frame = fabsf(p->xspeed) < 1 ? P_TURN : p->yspeed > 0 ? P_FLYD : P_FLYU;
			if (p->frame != P_TURN)
				p->xspeed *= 0.8f;
			if (++p->randomnum > 8) {
				p->idle = false;
				p->dir = -p->dir;
			}
		}
	} else {
		if (!anyAt(p->x, p->y)) {
			p->yspeed += marioGravity; // gravity
			p->air = true;
		} else {
			if (p->tumble) {
				p->yspeed = fminf(-p->yspeed * 0.6f + 3, 0);
				p->xspeed *= 0.6f;
			} else {
				p->yspeed = fminf(p->yspeed, 0);
			}
			p->air = false;
		}
	}
	// the original's while loops, flying or not: up out of the ground first
	// (HitTest() also tests BPlatforms at _x, _y), then the walls and the ceiling.
	// Capped at 100 and only on the ground, a penguin left inside a BPlatform was
	// pushed 100 pixels by the next three loops
	float wide = 12 * p->scale, tall = 25 * p->scale;
	for (int i = 0; i < 2000 && (colSolid(p->x, p->y - 1) || colSemi(p->x, p->y - 1) || penguinHit(p->x, p->y)); i++)
		p->y--;
	for (int i = 0; i < 2000 && (colSolid(p->x + wide, p->y - tall / 2) || penguinHit(p->x, p->y)); i++) {
		p->x--;
		if (!p->flying && p->dir > 0)
			p->dir = -1;
		p->xspeed = fminf(-p->xspeed * 0.7f, p->xspeed);
	}
	for (int i = 0; i < 2000 && (colSolid(p->x - wide, p->y - tall / 2) || penguinHit(p->x, p->y)); i++) {
		p->x++;
		if (!p->flying && p->dir < 0)
			p->dir = 1;
		p->xspeed = fmaxf(-p->xspeed * 0.7f, p->xspeed);
	}
	for (int i = 0; i < 2000 && (colSolid(p->x, p->y - tall) || penguinHit(p->x, p->y)); i++)
		p->y++;

	// body: a Lineless Movieclip 0.265 x 0.265 at (1, 2.4), head 0.265 x 0.142 at (-1, -15)
	float s = p->faceRight ? -p->scale : p->scale;
	float body[4], head[4], mb[4], mh[4], mf[4];
	partBox(p->x, p->y, 1, 0.265f * p->scale, 0.265f * p->scale, 1 * s, 2.4f * p->scale, body);
	partBox(p->x, p->y, 1, 0.265f * p->scale, 0.142f * p->scale, -1 * s, -15 * p->scale, head);
	bool hasBody = marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]);
	bool hasHead = marioHeadBox(m, &mh[0], &mh[1], &mh[2], &mh[3]);
	bool hasFeet = marioFeetBox(m, &mf[0], &mf[1], &mf[2], &mf[3]);
	if (!p->flying && m->action == ACT_SPIN) {
		float sp[4];
		if (marioSpinBox(m, &sp[0], &sp[1], &sp[2], &sp[3]) && boxes(body, sp)) {
			float d = m->x > p->x ? 1 : -1;
			m->xspeed += 2 * d;
			p->xspeed = (p->xspeed - 3 * d) * 0.8f;
		}
	}
	// rammed with the Turbo nozzle, or touched while invincible (even flying)
	if (hasBody && boxes(body, mb) && ((!p->flying && turboOn(m, in)) || (game.invincible && game.powerTimer > 0))) {
		p->tumble = true;
		p->rotspeed = (p->rotspeed + m->xspeed) * 0.8f;
		p->xspeed = (p->xspeed + (m->xspeed - p->xspeed) / 2) * 0.4f;
		p->yspeed = (p->yspeed - 5) * 0.7f;
	}
	if (p->tumble && p->flying)
		p->flying = false;
	if (((hasBody && boxes(body, mb) && !m->air) || (hasHead && boxes(body, mh) && m->air)) && !p->tumble) {
		sfxPlay(SFX_IMPACT);
		float d = m->x > p->x ? 1 : -1;
		if (!p->air && !p->flying)
			p->xspeed += m->xspeed / 2;
		m->xspeed = m->xspeed * -0.5f + 7 * d;
		m->yspeed = (m->yspeed - 5) * 0.5f;
	}
	if (hasFeet && boxes(head, mf) && m->air && m->yspeed > 1 && !(game.invincible && game.powerTimer > 0)) {
		m->yspeed = m->yspeed * -0.5f - 5;
		sfxPlay(SFX_IMPACT);
	}
	if (!p->air && fabsf(p->xspeed) < 3)
		p->tumble = false;
	p->xspeed = fmaxf(fminf(p->xspeed, 12), -12);
	p->y += p->yspeed;
	p->x += p->xspeed;
	if (p->tumble) {
		p->frame = P_TUMBLE;
		p->rot += p->rotspeed;
	} else {
		if (p->frame == P_TUMBLE)
			p->frame = P_IDLE;
		p->rot *= 0.8f;
	}
	p->anim++;
}

// ---------- Switch, Water Bottle ----------

// 2-2A has one Switch, 8-E3-1 two: each one's Switchfunction() is
// BackGFX.nextFrame(), and what they add is there once all are pressed.
// 9-03-2 has five: four set the water's level, one unlocks the cannon
// (lavalandCaveSwitch)
#define MAX_SWITCHES 16
typedef struct {
	bool on;
	float x, y;
	int frame;          // 2: waiting, 3 to 20 pressed, 21 "end" (22 to 25: back up, 4-10)
	int window;         // 4-10's: the window it opens (1 or 2), else 0
	float seconds;      // a Level Designer level's: how long its blocks stay
	bool timed;         // 5-5's: back up once its platform is gone (lavalandSwitchOn), 7-2's once its triangles are back (rainbowSwitchOn)
	int cave;           // 9-03-2's: CAVE_LEVEL (back up once the water's level is another's), CAVE_CANNON
	float level;        // its water level
	int tint;           // port: its instance's filter ("ttint", M2-3's)
} Switch;
static Switch switches[MAX_SWITCHES];
static int switchCount, switchesDone;
static int switchMsg;   // 8-E3-1's platform: 1 its message, 2 closing it

#define MAX_TRIANGLES 8
static struct {
	float x, y;
	int frame;          // its 150 frames: the box goes from x 40 to -450.25 in 118
} triangles[MAX_TRIANGLES];
static int triangleCount;

static void trianglesUpdate(Mario *m)
{
	for (int i = 0; i < triangleCount; i++) {
		float bx = triangles[i].x + (triangles[i].frame < 118 ? 40 + (-450.25f - 40) * triangles[i].frame / 118 : -450.25f);
		triangles[i].frame = (triangles[i].frame + 1) % 150;
		// box: "2-3 Triangle Clip" (78 x 40 around its origin) at (bx, -17.5)
		float box[4] = {bx - 39, triangles[i].y - 37.5f, bx + 39, triangles[i].y + 2.5f}, f[4];
		if (m->action == ACT_DIVE && !m->air && marioFeetBox(m, &f[0], &f[1], &f[2], &f[3]) && boxes(box, f)) {
			m->x -= 3;
			m->xspeed = m->xspeed * 0.6f - 0.8f;
		}
	}
}

#define MAX_BOTTLES 32
static struct {
	float x, y;
	int frame, count;   // 2: there, 3 to 16 taken, 17 "end"
} bottles[MAX_BOTTLES];
static int bottleCount;

static void switchesAdded(void)
{
	const Room *r = worldRoom();
	powerupsAddStars(r, true);
	platformsAddSwitched(r);
	koopasAddSwitched(r);
	enemiesAddSwitched(r);
	if (!strcmp(r->id, "8-E3-1")) {
		// the Touch-Move Green Platform of frame 6: PlayMessage(), the game held
		game.playpause = true;
		signsPlayMessage("A platform has appeareed.");
		switchMsg = 1;
	}
}

// its message: closed with Z (L here) after 5 frames, playpause off 5 frames later
static void switchMessage(const MarioInput *in)
{
	static int count;
	if (switchMsg == 1) {
		if (++count > 5 && in->pound) {
			signsStopMessage();
			switchMsg = 2;
			count = 0;
		}
	} else if (++count > 5) {
		game.playpause = false;
		switchMsg = 0;
		count = 0;
	}
}

static void switchUpdate(Switch *sw, Mario *m)
{
	if (sw->frame == 2) {
		// box: a Blank Movieclip 0.377 x 0.625 at (0, -5)
		float box[4] = {sw->x - 27 * 0.377f, sw->y - 5 - 8 * 0.625f, sw->x + 27 * 0.377f, sw->y - 5 + 8 * 0.625f}, f[4];
		if (!game.playpause && marioFeetBox(m, &f[0], &f[1], &f[2], &f[3]) && boxes(box, f) && m->air && m->yspeed > 0)
			sw->frame = 3;
		return;
	}
	if (sw->frame >= 21) {
		// 4-10's: onEnterFrame: play() once its window is shut again (frame 1),
		// "TimerEnd" on frame 23 and gotoAndStop(3) on 27: waiting again
		// 5-5's: onEnterFrame: play() once _parent.SwitchPL is false again
		if (sw->cave == CAVE_LEVEL) {
			// onEnterFrame: play() once BackGFX.waterlevel isn't its own
			if (sw->frame == 21 && lavalandWaterLevel() == sw->level)
				return;
		} else if (sw->cave == CAVE_CANNON) {
			return;
		} else if (sw->timed) {
			if (sw->frame == 21 && (ldOn() ? ldSwitchRunning() : r72 ? rainbowSwitchOn() : lavalandSwitchOn()))
				return;
		} else if (!sw->window || (sw->frame == 21 && !mansionWindowShut(sw->window)))
			return;
		if (++sw->frame == 22)
			sfxPlay(SFX_TIMER_END);
		if (sw->frame == 26)
			sw->frame = 2;
		return;
	}
	if (sw->frame < 11) {
		// held on the switch
		m->xspeed = m->yspeed = 0;
		m->y += (sw->y - m->y) / 5;
		m->x += (sw->x - m->x) / 5;
	} else if (sw->frame == 11) {
		m->yspeed = -12;
	}
	// frame 20: Switchfunction(), BackGFX.nextFrame(): its frame 3 adds a Rainbow
	// Star, a Touch-Move Green Platform, a Shy Guy, Bob-ombs (four of them lit,
	// falling in), Goombas and Koopas; then "end" stops before the frame with the
	// "TimerEnd" sound
	if (sw->frame == 20) {
		// Boo's Mansion: Switchfunction() sets lvl4GreenSwitch (4-5) or lvl4YellowSwitch (4-7)
		const char *id = worldRoom()->id;
		if (ldOn())
			ldSwitchOn(sw->seconds);
		else if (sw->cave)
			lavalandCaveSwitch(sw->cave, sw->level); // 9-03-2: waterlevel = _y, or Cannonvar = true
		else if (sw->window)
			mansionWindowSwitch(sw->window); // 4-10: the window opens
		else if (sw->timed && r72)
			rainbowSwitch(); // 7-2: BackGFX and Platforms "traingles".play()
		else if (sw->timed)
			lavalandSwitch(); // 5-5: _parent.SwitchPL = true
		else if (!strcmp(id, "4-5") || !strcmp(id, "4-7"))
			mansionSwitch(!strcmp(id, "4-5"));
		else if (!strcmp(id, "9-03"))
			lavalandGrate(); // Switchfunction(): _parent.Switched = true
		else if (++switchesDone == switchCount)
			switchesAdded();
	}
	sw->frame++;
}

static void bottleUpdate(Mario *m, float camX, float camY)
{
	for (int i = 0; i < bottleCount; i++) {
		typeof(bottles[0]) *b = &bottles[i];
		bool near = fabsf(camX - b->x) < 600 && fabsf(camY - b->y) < 600;
		if (b->frame == 2) {
			float box[4] = {b->x - 12, b->y - 30, b->x + 12, b->y}, mb[4];
			bool hit = marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(box, mb);
			if (near && (hit || (m->x >= box[0] && m->x <= box[2] && m->y - 15 >= box[1] && m->y - 15 <= box[3]))) {
				b->frame = 3;
				m->water = fminf(m->water + 5000, TOTAL_WATER);
				sfxPlay(SFX_NOZZLE);
			}
		} else if (b->frame < 17) {
			b->frame++;
			b->count = 0;
		} else if (!near || b->count++ > FRAMERATE * 30) {
			b->frame = 2;
		}
	}
}

static void addBully(const RoomEntity *e)
{
	if (bullyCount >= MAX_BULLIES)
		return;
	const char *p = e->text;
	Bully *b = &bullies[bullyCount++];
	memset(b, 0, sizeof *b);
	b->saveX = e->x - originX;
	b->saveY = e->y - originY;
	b->big = e->kind == ENT_BIG_BULLY;
	b->tint = trapTintOf(p);
	b->clamp = paramFind(p, "xmin") != NULL;
	b->xmin = paramNum(p, "xmin", 0);
	b->xmax = paramNum(p, "xmax", 0);
	b->hpscale = paramIs(p, "hpscale", "true", false);
	b->scale = paramNum(p, "scale", b->big ? 2 : 1);
	// right: _xscale > 0 (the Big Bully: scale * 50 * Direction)
	b->right = b->big ? paramNum(p, "Direction", 1) > 0 : paramNum(p, "_xscale", 100) > 0;
	b->restart = !paramIs(p, "restart", "false", false);
	b->jumpy = paramNum(p, "jumpy", -19);
	b->bounceto = paramNum(p, "bounceto", NAN);
	const char *msg = paramFind(p, "Message");
	b->hasMessage = msg != NULL;
	b->message[0] = 0;
	if (msg) {
		size_t n = strcspn(msg, ";");
		if (n >= sizeof(b->message))
			n = sizeof(b->message) - 1;
		memcpy(b->message, msg, n);
		b->message[n] = 0;
	}
	bullyRestart(b);
}

static void addLauncher(const RoomEntity *e)
{
	if (launcherCount >= MAX_LAUNCHERS)
		return;
	const char *p = e->text;
	Launcher *l = &launchers[launcherCount++];
	memset(l, 0, sizeof *l);
	l->x = e->x - originX;
	l->y = e->y - originY;
	l->rotation = e->m[1] || e->m[0] < 0 ? atan2f(e->m[1], e->m[0]) * 180 / (float)M_PI : 0;
	bool chase = paramIs(p, "chase", "true", true);
	l->waittime = paramNum(p, "waittime", 92 * 9);
	l->addrandomly = paramIs(p, "addrandomly", "true", false);
	l->limit = paramNum(p, "limit", chase ? 3 : -1); // -1: "none"
	l->onlyright = paramIs(p, "onlyright", "true", false);
	l->onlyleft = paramIs(p, "onlyleft", "true", false);
	l->lockedside = paramIs(p, "lockedside", "true", false);
	l->count = paramNum(p, "offset", 0);
	l->speed = paramNum(p, "speed", 4);
	l->tint = trapTintOf(p);
	l->front = (int)paramNum(p, "fgframe", 0);
	l->color = 6; // "Black"
	for (int k = 0; k < BILL_COUNT; k++)
		if (paramIs(p, "frame", bill_labels[k], false))
			l->color = k;
}

// 9-08: BackGFX goes to frame n: its Big Bully ("bgframe")
void trapAddFrame(const Room *room, int n)
{
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		if ((e->kind == ENT_BULLY || e->kind == ENT_BIG_BULLY) && ENTITY_SWITCHED(e) && (int)paramNum(e->text, "bgframe", 0) == n) {
			addBully(e);
			if (e->kind == ENT_BIG_BULLY)
				game.bigBullyDefeated = false; // its own deadcount
		}
	}
}

// 9-08: FrontGFX goes to frame n: the launchers of the frame it leaves go
// (their Bullet Bills stay), those of frame n ("fgframe") come
void trapFrontFrame(const Room *room, int n)
{
	int k = 0;
	for (int i = 0; i < launcherCount; i++)
		if (!launchers[i].front)
			launchers[k++] = launchers[i];
	launcherCount = k;
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind == ENT_BULLET_LAUNCHER && ENTITY_SWITCHED(e) && (int)paramNum(e->text, "fgframe", 0) == n)
			addLauncher(e);
	}
}

bool trapInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	r72 = !strcmp(room->id, "7-2");
	bullyCount = thwompCount = launcherCount = penguinCount = bottleCount = triangleCount = 0;
	memset(bills, 0, sizeof bills);
	lift.on = false;
	switchCount = switchesDone = switchMsg = 0;
	bullyCam = NULL;
	bool later = false, laterBills = false;
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		const char *p = e->text;
		float x = e->x - originX, y = e->y - originY;
		if ((e->kind == ENT_BULLY || e->kind == ENT_BIG_BULLY) && ENTITY_SWITCHED(e)) {
			later = true; // 9-08's bully1, with a frame of BackGFX (trapAddFrame)
		} else if (e->kind == ENT_BULLY || e->kind == ENT_BIG_BULLY) {
			addBully(e);
		} else if (e->kind == ENT_THWOMP && thwompCount < MAX_THWOMPS) {
			Thwomp *t = &thwomps[thwompCount++];
			memset(t, 0, sizeof *t);
			t->x = x;
			t->y = t->startY = y;
			t->scale = paramNum(p, "scale", 1);
			t->mariowait = paramIs(p, "mariowait", "true", false);
			t->frame2 = paramIs(p, "frame2", "1", false);
			t->waittime = paramNum(p, "waittime", FRAMERATE * 3);
			t->count = paramNum(p, "count", 0);
			t->groundwait = paramNum(p, "groundwaittime", FRAMERATE * 0.5f);
			t->fallspeed = paramNum(p, "fallspeed", 7);
			t->fallaccel = paramNum(p, "fallaccel", 1);
			t->xrange = paramNum(p, "Xrange", 30);
			// how far it rises while slowing down: risespeed 3, riseaccel 0.1
			float ys = 3;
			while (ys >= 0.1f) {
				ys -= 0.1f;
				t->ycutoff += ys;
			}
			t->ground = colAddShape(&trap_mask_thwomp_ground, false);
			t->platform = colAddShape(&trap_mask_thwomp_platform, true);
			thwompPlace(t);
		} else if (e->kind == ENT_BULLET_LAUNCHER && ENTITY_SWITCHED(e)) {
			later = laterBills = true; // 9-08's, with a frame of FrontGFX (trapFrontFrame)
		} else if (e->kind == ENT_BULLET_LAUNCHER) {
			addLauncher(e);
		} else if (e->kind == ENT_PENGUIN && penguinCount < MAX_PENGUINS) {
			Penguin *g = &penguins[penguinCount++];
			memset(g, 0, sizeof *g);
			g->x = x;
			g->y = g->startY = y;
			g->scale = paramNum(p, "scale", 1);
			g->flying = paramIs(p, "State", "Flying", false);
			g->walkspeed = paramNum(p, "walkspeed", 1.5f);
			const char *md = paramFind(p, "movedirection");
			g->dir = md ? (strncmp(md, "right", 5) == 0 ? 1 : -1) : (rand() % 2 == 0 ? 1 : -1);
			g->walkDistance = paramNum(p, "WalkDistance", 50);
			g->randomturncount = 50;
			g->randomIdleTime = paramNum(p, "randomIdleTime", 3);
			g->randomWalkDistance = paramNum(p, "randomWalkDistance", 5);
			g->idleTime = paramNum(p, "IdleTime", 50);
			g->frame = P_IDLE;
		} else if (e->kind == ENT_TRIANGLES && !paramIs(p, "ground", "true", false) && triangleCount < MAX_TRIANGLES) {
			triangles[triangleCount].x = x;
			triangles[triangleCount].y = y;
			triangles[triangleCount].frame = 0;
			triangleCount++;
		} else if (e->kind == ENT_SWITCH && ENTITY_SWITCHED(e)) {
			later = true; // 4-10's, with King Boo's fight (trapAddSwitched)
		} else if (e->kind == ENT_SWITCH && switchCount < MAX_SWITCHES) {
			Switch *sw = &switches[switchCount++];
			sw->on = true;
			sw->x = x;
			sw->y = y;
			sw->frame = 2;
			sw->window = 0;
			sw->tint = trapTintOf(p);
			sw->cave = lavalandCaveSwitchKind(room->id, x, y, &sw->level);
			// M2-1's fourth: "M2-1 Switch PL 1", the same as 5-5's; M2-3's third: "M2-3SwitchGFX"
			sw->seconds = paramNum(p, "Tduration", 0);
			sw->timed = ldOn() || !strcmp(room->id, "5-5") || !strcmp(room->id, "7-2") || ((!strcmp(room->id, "M2-1") || !strcmp(room->id, "M2-3")) && !sw->cave);
			// 9-03-2's at the bottom: gotoAndStop("end") as it loads (the water starts at its level)
			if (sw->cave == CAVE_LEVEL && !strcmp(room->id, "9-03-2") && sw->level == lavalandWaterLevel())
				sw->frame = 21;
			// onClipEvent(load): activated = true once lvl4GreenSwitch / lvl4YellowSwitch is set
			if ((!strcmp(room->id, "4-5") && game.lvl4GreenSwitch) || (!strcmp(room->id, "4-7") && game.lvl4YellowSwitch))
				sw->frame = 21;
		} else if (e->kind == ENT_WATER_BOTTLE && bottleCount < MAX_BOTTLES) {
			bottles[bottleCount].x = x;
			bottles[bottleCount].y = y;
			bottles[bottleCount].frame = 2;
			bottleCount++;
		} else if (e->kind == ENT_THWOMP_PATH) {
			memset(&lift, 0, sizeof lift);
			lift.on = true;
			lift.x = x;
			lift.y = y;
			lift.shape = colAddShape(&trap_mask_elevator, false);
			colPlaceShape(lift.shape, x, y, 0, 1, 1);
		}
	}
	// in a room with the elevator, the Thwomps of FrontGFX's frame 2 wait for it
	// (the 15 around the elevator's way up); those of frame 1 are there from the start
	thwompsOn = !lift.on;
	for (int i = 0; i < thwompCount && !thwompsOn; i++) {
		if (!thwomps[i].frame2)
			continue;
		colEnableShape(thwomps[i].ground, false);
		colEnableShape(thwomps[i].platform, false);
	}
	bool need = bullyCount || thwompCount || lift.on || launcherCount || penguinCount || switchCount || bottleCount || later;
	if (need && !sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/trap.t3x");
	else if (!need && sheet) {
		C2D_SpriteSheetFree(sheet);
		sheet = NULL;
	}
	loadTints(room, launcherCount > 0 || laterBills);
	return (!need || sheet) && (!(launcherCount || laterBills) || billSheet);
}

void trapAddSwitched(const Room *room)
{
	for (int i = 0; i < room->entity_count && switchCount < MAX_SWITCHES; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_SWITCH || !ENTITY_SWITCHED(e))
			continue;
		Switch *sw = &switches[switchCount++];
		*sw = (Switch){ true, e->x - originX, e->y - originY, 2, (int)paramNum(e->text, "window", 0) };
	}
}

void trapExit(void)
{
	// the collision shapes go with the room (colClearShapes)
	bullyCount = thwompCount = launcherCount = penguinCount = bottleCount = 0;
	memset(bills, 0, sizeof bills);
	lift.on = false;
	switchCount = switchesDone = switchMsg = 0;
}

void trapRelease(void)
{
	trapExit();
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	if (billSheet)
		C2D_SpriteSheetFree(billSheet);
	billSheet = NULL;
	for (int t = 1; t < TRAP_TINT_COUNT; t++) {
		if (tintSheets[t])
			C2D_SpriteSheetFree(tintSheets[t]);
		tintSheets[t] = NULL;
	}
	tintNow = 0;
}

bool trapCamera(float *x, float *y)
{
	const Bully *b = bullyCam;
	if (!b)
		return false;
	*x = b->x;
	*y = b->y;
	return true;
}

void trapPause(bool on)
{
	paused = on;
}

void trapUpdate(Mario *m, const MarioInput *in, float camX, float camY)
{
	if (lift.on)
		liftUpdate(m, in);
	// they only stop for _root.PauseGame, not for messages
	for (int i = 0; i < launcherCount; i++)
		launcherUpdate(&launchers[i], camX, camY);
	for (int i = 0; i < MAX_BILLS; i++)
		if (bills[i].on)
			billUpdate(&bills[i], m, in, camX, camY);
	if (switchMsg)
		switchMessage(in);
	// the Big Bully's message holds the game (playpause)
	for (int i = 0; i < bullyCount; i++)
		if (bullies[i].big && bullies[i].intro >= 1 && bullies[i].intro < 3)
			bigBullyIntro(&bullies[i], m, in);
	if (paused)
		return;
	for (int i = 0; i < bullyCount; i++) {
		Bully *b = &bullies[i];
		bullyUpdate(b, m, in, camX, camY);
		if (b->hpscale) {
			if (b->hp == 3)
				b->scale = 2;
			else if (b->hp == 2)
				b->scale = 2.5f;
			else if (b->hp == 1)
				b->scale = 3;
			else if (b->hp <= 0)
				b->scale = fmaxf(b->scale - 0.025f, 0.5f);
		}
		if (b->clamp)
			b->x = fminf(fmaxf(b->x, b->xmin), b->xmax);
		if (b->frame == B_DEAD)
			b->deadcount++;
		if (b->big && b->deadcount > 32)
			game.bigBullyDefeated = true;
		if (b->big && !b->restart)
			continue;
		bool far = fabsf(camX - b->x) > 600 || fabsf(camY - b->y) > 600;
		bool saveFar = fabsf(camX - b->saveX) > 600 || fabsf(camY - b->saveY) > 600;
		if ((b->deadcount >= 30 || far) && saveFar)
			bullyRestart(b);
	}
	for (int i = 0; i < thwompCount; i++)
		if (thwompsOn || !thwomps[i].frame2)
			thwompUpdate(&thwomps[i], m, camX, camY);
	for (int i = 0; i < penguinCount; i++)
		penguinUpdate(&penguins[i], m, in, camX, camY);
	for (int i = 0; i < switchCount; i++)
		switchUpdate(&switches[i], m);
	bottleUpdate(m, camX, camY);
	trianglesUpdate(m);
}

static void drawBill(const Bill *b, float x, float y)
{
	if (!billSheet)
		return;
	C2D_Image img = C2D_SpriteSheetGetImage(billSheet, b->color);
	float w = img.subtex->width, h = img.subtex->height * fabsf(b->yscale);
	C2D_DrawParams p = {{x, y, w, b->yscale < 0 ? -h : h},
	                    {-BILL_X, b->yscale < 0 ? img.subtex->height + BILL_Y : -BILL_Y}, 0.5f, b->rotation * (float)M_PI / 180};
	C2D_DrawImage(img, &p, NULL);
}

static void drawSprite(int idx, float x, float y, float sx, float sy)
{
	const SpriteFrame *f = &trap_frames[idx];
	C2D_Image img = trapImage(f->image);
	float fx = f->x - trapPad(f->image), fy = f->y - trapPad(f->image);
	float w = img.subtex->width * fabsf(sx), h = img.subtex->height * sy;
	// a negative width only flips the texture in its box: for a mirror around
	// (x, y), the center is measured from the other side
	C2D_DrawParams p = {{x, y, sx < 0 ? -w : w, h}, {sx < 0 ? (img.subtex->width + fx) * -sx : -fx * sx, -fy * sy}, 0.5f, 0};
	C2D_DrawImage(img, &p, NULL);
}

// drawSprite with a tint: the image's colors mixed with c by amount
static void drawSpriteTint(int idx, float x, float y, float sx, float sy, u32 c, float amount)
{
	const SpriteFrame *f = &trap_frames[idx];
	C2D_Image img = trapImage(f->image);
	float fx = f->x - trapPad(f->image), fy = f->y - trapPad(f->image);
	float w = img.subtex->width * fabsf(sx), h = img.subtex->height * sy;
	C2D_DrawParams p = {{x, y, sx < 0 ? -w : w, h}, {sx < 0 ? (img.subtex->width + fx) * -sx : -fx * sx, -fy * sy}, 0.5f, 0};
	C2D_ImageTint t;
	C2D_PlainImageTint(&t, c, amount);
	C2D_DrawImage(img, &p, &t);
}

// "Bully Lava" (the Bully Clip's "dead" frame): Bully Hurt bobbing in the lava,
// redder and redder (tintColor #FF0000) and sinking, then gone from frame 48 (an
// empty frame, where it stops). Its keyframes: frame, _y, tintMultiplier, then the
// ease of the tween to the next one. false: nothing drawn
static bool bullyLava(int f, float *y, float *tint)
{
	static const float key[][4] = {{0, 0, 0, 1}, {7, -3.2f, 0.1f, -1}, {16, -10, 0.2f, 1}, {26, 0, 0.4f, -1},
	                               {37, -6, 0.75f, 1}, {47, 14, 1, 0}};
	if (f >= 48)
		return false;
	int k = 0;
	while (k < 5 && f >= key[k + 1][0])
		k++;
	*y = key[k][1];
	*tint = key[k][2];
	if (k < 5) {
		float t = (f - key[k][0]) / (key[k + 1][0] - key[k][0]);
		t += key[k][3] * t * (1 - t); // acceleration 100 slows down, -100 speeds up
		*y += (key[k + 1][1] - key[k][1]) * t;
		*tint += (key[k + 1][2] - key[k][2]) * t;
	}
	return true;
}

// with a rotation (degrees) around (x, y); a negative sy flips it upside down
static void drawSpriteRot(int idx, float x, float y, float sx, float sy, float rot)
{
	const SpriteFrame *f = &trap_frames[idx];
	C2D_Image img = trapImage(f->image);
	float fx = f->x - trapPad(f->image), fy = f->y - trapPad(f->image);
	float w = img.subtex->width * fabsf(sx), h = img.subtex->height * fabsf(sy);
	// mirrored, the center is measured from the other side (as in drawSprite): a
	// penguin turning around jumped by twice its offset
	C2D_DrawParams p = {{x, y, sx < 0 ? -w : w, sy < 0 ? -h : h},
	                    {sx < 0 ? (img.subtex->width + fx) * -sx : -fx * sx, sy < 0 ? (img.subtex->height + fy) * -sy : -fy * sy},
	                    0.5f, rot * (float)M_PI / 180};
	C2D_DrawImage(img, &p, NULL);
}

void trapDraw(float camX, float camY)
{
	if (!sheet)
		return;
	float ox = originX - camX, oy = originY - camY;
	if (lift.on)
		drawSprite(trap_anim_elevator[0], lift.x + lift.px + ox, lift.y + lift.py + oy, 1, 1);
	for (int i = 0; i < launcherCount; i++) {
		const Launcher *l = &launchers[i];
		if (!viewOutside(l->x + ox, l->y + oy, 30, 30, 30, 30)) {
			tintNow = l->tint;
			drawSpriteRot(trap_anim_launcher[l->frame], l->x + ox, l->y + oy, 1, 1, l->rotation);
			tintNow = 0;
		}
	}
	for (int i = 0; i < MAX_BILLS; i++) {
		const Bill *b = &bills[i];
		if (b->on && !viewOutside(b->x + ox, b->y + oy, 30, 30, 30, 30))
			drawBill(b, b->x + ox, b->y + oy);
	}
	for (int i = 0; i < thwompCount; i++) {
		const Thwomp *t = &thwomps[i];
		if (!thwompsOn && t->frame2)
			continue;
		if (!viewOutside(t->x + ox, t->y + oy, 60, 60, 60, 60))
			drawSprite(trap_anim_thwomp[0], t->x + ox, t->y + oy, t->scale, t->scale);
	}
	// Boo's Mansion's: the colors and glows of their instance (mansion.c)
	int look = !strcmp(worldRoom()->id, "4-5") ? 1 : !strcmp(worldRoom()->id, "4-7") ? 2 : !strcmp(worldRoom()->id, "4-10") ? 3 : 0;
	for (int i = 0; i < switchCount; i++) {
		int f = switches[i].frame > 21 ? 21 : switches[i].frame;
		if (!look || !mansionDrawSwitch(look, f, switches[i].x + ox, switches[i].y + oy)) {
			tintNow = switches[i].tint;
			drawSprite(trap_anim_switch[f], switches[i].x + ox, switches[i].y + oy, 1, 1);
			tintNow = 0;
		}
	}
	// "Water Bottle Clip": its "Water Splash" stops on its frame 9 (the bottle's 12:
	// stop() there; removeMovieClip() does nothing to a clip put on the timeline), so
	// its burst of water (frames 10 on, in the exported pictures) never shows: the
	// picture of frame 12 is held until the splash goes, at frame 17
	for (int i = 0; i < bottleCount; i++)
		if (bottles[i].frame < 17)
			drawSprite(trap_anim_bottle[bottles[i].frame < 12 ? bottles[i].frame - 2 : 10], bottles[i].x + ox,
			           bottles[i].y + oy, 1, 1);
	for (int i = 0; i < penguinCount; i++) {
		const Penguin *g = &penguins[i];
		if (viewOutside(g->x + ox, g->y + oy, 40, 40, 40, 40))
			continue;
		// "Penguin Clip": each frame's clip at its place, turned by rot
		static const float at[7][2] = {{1, -10}, {0, -10}, {1.35f, -10.65f}, {0, -9}, {-0.65f, -11}, {0.35f, -8.65f}, {0.35f, -8.65f}};
		int a = g->anim;
		int idx = g->frame == P_WALK ? trap_anim_penguin_walk[a % 10] : g->frame == P_JUMP ? trap_anim_penguin_jump[a % 2] :
		          g->frame == P_TUMBLE ? trap_anim_penguin_tumble[0] : g->frame == P_FLYD ? trap_anim_penguin_flyd[a % 4] :
		          g->frame == P_FLYU ? trap_anim_penguin_flyu[a % 4] : g->frame == P_TURN ? trap_anim_penguin_turn[0] :
		          trap_anim_penguin_idle[0];
		float s = g->faceRight ? -g->scale : g->scale;
		drawSpriteRot(idx, g->x + ox + at[g->frame][0] * s, g->y + oy + at[g->frame][1] * g->scale, s, g->scale, g->rot * (s < 0 ? -1 : 1));
	}
	for (int i = 0; i < bullyCount; i++) {
		const Bully *b = &bullies[i];
		if (viewOutside(b->x + ox, b->y + oy, 60, 60, 60, 60))
			continue;
		tintNow = b->tint;
		if (b->frame == B_DEAD && !b->big) {
			float ly, tint;
			if (!bullyLava(b->deadcount, &ly, &tint))
				continue;
			float s = b->scale;
			drawSpriteTint(trap_anim_bully_hurt[0], floorf(b->x + ox), floorf(b->y + oy + (ly - 10) * s), b->right ? s : -s, s,
			               C2D_Color32(255, 0, 0, 255), tint);
			continue;
		}
		if (b->big) {
			float s = b->scale / 2;
			int idx = b->frame == B_HURT ? trap_anim_bigbully_hurt[0] : b->frame == B_RUN ? trap_anim_bigbully_walk[b->anim % 18] :
			          trap_anim_bigbully_idle[0];
			float y = b->y + oy;
			if (b->frame == B_DEAD) {
				int d = b->deadcount < 61 ? b->deadcount : 60;
				idx = trap_anim_bigbully_dead[d];
				y -= 27.5f * s;
			}
			drawSprite(idx, floorf(b->x + ox), floorf(y), b->right ? s : -s, s);
			continue;
		}
		// "Bully Clip" at (0, -10); _xscale is negative going left
		int idx = b->frame == B_HURT ? trap_anim_bully_hurt[0] :
		          b->frame == B_RUN ? trap_anim_bully_walk[b->anim] : trap_anim_bully_stand[0];
		float s = b->scale;
		drawSprite(idx, floorf(b->x + ox), floorf(b->y + oy - 10 * s), b->right ? s : -s, s);
	}
	tintNow = 0;
}
