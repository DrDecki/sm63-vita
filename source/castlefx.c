// The upper rooms of the castle (see castlefx.h). Places are those of the
// ActionScript code (the room's origin at 0, 0), from each room's BackGFX.
#include <math.h>
#include <string.h>
#include <citro2d.h>
#include "castlefx.h"
#include "castle.h"
#include "stars.h"
#include "camera.h"
#include "castle_sprites.h"
#include "collision.h"
#include "game.h"
#include "music.h"
#include "params.h"
#include "sfx.h"
#include "signs.h"
#include "water.h"

#define DEG ((float)M_PI / 180)

enum { ROOM_NONE, ROOM_C8, ROOM_C12, ROOM_C13, ROOM_GROUNDS, ROOM_C5, ROOM_C7, ROOM_K1, ROOM_C1, ROOM_C4SC1, ROOM_C4 };
static int c4Frame, c4Count; // C-4-SC1's dark (see c4Update)

// the castle grounds' pipe to 8-E3-1 (Front GFX) and its ground (Castle Ground)
#define PIPE_X -1130.5f
#define PIPE_Y 86.0f
static int which;
static C2D_SpriteSheet sheet;
static int originX, originY;
bool castleFxTrapOpen;

// --- C-8 ---------------------------------------------------------------------
// "Switch", frames 0-26:
//   0: if (activated) gotoAndStop("end")
//   2: stop(); onEnterFrame: if (!PauseGame && !playpause && box.hitTest(Char.feet)
//      && Char.air && Char.yspeed > 0) { play(); onEnterFrame: Char's speeds = 0,
//      Char moves a fifth of the way to the switch }
//   11: onEnterFrame = PauseGame = false; Char.yspeed = -12
//   20: onEnterFrame = null; Switchfunction()
//   21 "end": stop()   22: the "TimerEnd" sound   26: gotoAndStop(3)
// box: a Blank Movieclip at (0, -5) scaled 0.3774 x 0.625.
// Switchfunction: after 5 frames the message (playpause = true), closed by
// SPACE, Z or X after 5 more; 5 frames later _root.C8Switch = true (the Lake
// Drain) or false (the Basement Drain), playpause = false, gotoAndStop("end"),
// and it waits for C8Switch to change back to play() (it comes up again).
// The Basement Drain's starts on "end". C-8's BackGFX sets C8Switch = false.
enum { SW_NONE, SW_DETECT, SW_HOLD, SW_FREE, SW_WAIT, SW_MESSAGE, SW_CLOSE, SW_WATCH };
typedef struct {
	float x, y;
	bool drain;          // sets C8Switch to false
	int frame;
	bool playing;
	int handler, count;
} Switch;
static Switch switches[2];
static bool c8Switch;
static float waterY;     // "Water Code": Y, from 0 down to -150 (_y = Y + 20)

// "Water PL": floats on the water, its "WaterPLGround" in BPlatforms (Scale 1)
typedef struct {
	float x, y, rot, yspeed, diffy;
	bool landed;
	int shape;
} WaterPL;
static WaterPL pls[3];

static const char *const switchText[2] = {
	"Oh No! The Castle's Lake Drain has been opened!  Now Water is going to be flooding in! Swim! Swim! Before you drown!",
	"Oh No! The Castle's Basement Drain has been opened! All the water will now be drained out!",
};

static void switchScript(Switch *s, Mario *m)
{
	switch (s->frame) {
	case 2:
		s->playing = false;
		s->handler = SW_DETECT;
		break;
	case 11:
		s->handler = SW_FREE;
		m->yspeed = -12;
		break;
	case 20:
		s->handler = SW_WAIT; // Switchfunction()
		s->count = 0;
		break;
	case 21:
		s->playing = false;
		break;
	case 22:
		sfxPlay(SFX_TIMER_END);
		break;
	case 26:
		s->frame = 2; // gotoAndStop(3)
		switchScript(s, m);
		break;
	}
}

static void switchUpdate(Switch *s, Mario *m, const MarioInput *in)
{
	switch (s->handler) {
	case SW_DETECT: {
		float f[4];
		if (!game.playpause && marioFeetBox(m, &f[0], &f[1], &f[2], &f[3]) && m->air && m->yspeed > 0 &&
		    f[0] <= s->x + 10 && f[2] >= s->x - 10 && f[1] <= s->y && f[3] >= s->y - 10) {
			s->playing = true;
			s->handler = SW_HOLD;
		}
		break;
	}
	case SW_HOLD:
		m->xspeed = m->yspeed = 0;
		m->y += (s->y - m->y) / 5;
		m->x += (s->x - m->x) / 5;
		break;
	case SW_WAIT:
		if (++s->count > 5) {
			s->count = 0;
			signsPlayMessage(switchText[s->drain]);
			s->handler = SW_MESSAGE;
		}
		break;
	case SW_MESSAGE:
		game.playpause = true;
		if (++s->count > 5 && (in->pound || in->spin || in->fludd)) {
			signsStopMessage();
			s->count = 0;
			s->handler = SW_CLOSE;
		}
		break;
	case SW_CLOSE:
		if (++s->count > 5) {
			c8Switch = !s->drain;
			game.playpause = false;
			s->handler = SW_WATCH;
			s->frame = 21; // gotoAndStop("end")
			s->playing = false;
		}
		break;
	case SW_WATCH:
		if (c8Switch == s->drain)
			s->playing = true;
		break;
	}
	if (s->playing) {
		s->frame++;
		switchScript(s, m);
	}
}

static void plUpdate(WaterPL *p, Mario *m)
{
	float old = p->y;
	int count = 0;
	while (waterHit(p->x, p->y - count + 5))
		if (++count > 7)
			break;
	if (!colSolid(p->x, p->y - 8))
		p->yspeed -= count / 15.0f;
	count = 0;
	while (!waterHit(p->x, p->y + count + 5))
		if (++count > 7)
			break;
	if (!colSolid(p->x, p->y + 8))
		p->yspeed += count / 15.0f;
	p->rot *= 0.7f;
	count = 0;
	while (waterHit(p->x + 25, p->y - count + 5))
		if (++count > 9)
			break;
	p->rot += count;
	count = 0;
	while (waterHit(p->x - 25, p->y - count + 5))
		if (++count > 9)
			break;
	p->rot -= count;
	p->y += p->yspeed;
	p->yspeed *= 0.8f;
	p->yspeed = fmaxf(fminf(p->yspeed, 3), -3);
	for (int k = 0; k < 64 && colSolid(p->x, p->y - 7); k++)
		p->y++;
	for (int k = 0; k < 64 && colSolid(p->x, p->y + 7); k++)
		p->y--;
	p->diffy = old - p->y;
	colPlaceShape(p->shape, p->x, p->y, p->rot, 1, 1);
	// the ground clip: Mario on it
	float distance = fmaxf(fminf(m->x - p->x, 60), -60);
	if (colShapeHit(p->shape, m->x, m->y + p->diffy + 3) && m->yspeed > -3) {
		m->y -= p->yspeed;
		p->rot += distance / 15;
		if (!p->landed)
			p->yspeed += m->yspeed / 3;
		p->landed = true;
	} else {
		if (p->landed) {
			p->yspeed -= m->yspeed / 5;
			p->rot += distance * fabsf(m->yspeed / 5) / 25;
		}
		p->landed = false;
	}
	colPlaceShape(p->shape, p->x, p->y, p->rot, 1, 1);
}

// --- C-12 --------------------------------------------------------------------
// --- pendulums (C-12, M3-1) ---------------------------------------------------
// "Pendulum Code": distance (150), angle (70), thickness (20), bellsize (50),
// basesize (30), speed (800), offstart (0) and graphic (false) from its
// onClipEvent(load) (defaults in brackets); its own scale is set back to 100 %.
// It swings offstart frames ahead. While the game isn't paused or held:
// rotspeed += -angle / speed; angle += rotspeed. The arm is scaled thickness % x
// distance % and turned by angle; the bell at (-sin(angle), cos(angle)) *
// distance, scaled bellsize %; the base basesize %. Unless graphic, a "Pendelum
// Ground" (Platforms) follows the bell, scaled bellsize %: while Mario stands on
// it, Char._x += diffx (how far the bell went last frame) + rotspeed * bellsize
// / 100 (diffY, spelt so, is undefined: no move in y), xspeed =
// groundFriction(xspeed, 0.3, 1.1); landing: xspeed -= diffx; leaving: xspeed
// += diffx, yspeed += diffy.
// "Pendulum Arrow" (M3-3's clock hands) is the same, but goes round: rotspeed =
// speed (0.8), angle += rotspeed; its bell is a "Clock Arrow" and its ground a
// "Clock Arrow Ground", both turned by angle.
#define MAX_PENDULUMS 48
typedef struct {
	float x, y, distance, angle, thickness, bellsize, basesize, speed, rotspeed;
	float shown;            // arm._rotation: the angle the bell was put at
	float oldx, oldy, diffx, diffy;
	bool ground, landed;
	int shape;
	bool arrow;
} Pendulum;
static Pendulum pends[MAX_PENDULUMS];
static int pendCount;

// --- C-13 --------------------------------------------------------------------
// BackGFX: invisible clips (Blank Movieclip, 53 x 16 around its origin) that
// set inroom while Mario's body touches them; the last one only on the first
// two frames (Mario put in the room). "C-13 Front GFX Clip" (in FrontGFX, at
// 746.7, -334.45), each frame:
//     if (BackGFX.inroom && _alpha > 0) { music "BowserPlan" (once);
//         Platforms.gotoAndStop(2); _alpha -= 2 a frame down to 0 }
//     else if (!inroom && _alpha < 100) { "InsidetheCastleWalls" (if it played
//         the other); Platforms.gotoAndStop(1); _alpha += 2 a frame up to 100 }
// Platforms frame 1 has a part of the stairs more, over the end of the hidden
// room's corridor (castle_mask_c13_block); the room's mask is frame 2
// (xflrender.py LAYER_FRAMES).
// One more clip zooms in up to 150, 1 a frame, and back out (like the zoom-out
// zones of camera.c the other way round).
typedef struct { float x, y, a, d; signed char set; } InZone;
static const InZone inZones[] = {
	{916.65f, -546.75f, 2.7023f, 4.9994f, 1},
	{424.85f, -199.3f, 2.7023f, 4.9994f, 1},
	{153.8f, -194.6f, 2.7023f, 8.749f, 0},
	{916.65f, -696.75f, 2.7023f, 4.9994f, 0},
	{278.8f, -304.6f, 4.102f, 4.9994f, 0},
	{942.9f, -175, 10.6713f, 22.0403f, 2}, // 2: only on the first two frames
};
#define COVER_X 746.7f
#define COVER_Y -334.45f
static bool inroom, played;
static float coverAlpha;
static int roomCount, block = -1; // the stairs' part: a collision shape
static float saveZoom;
static bool zoomSaved;

static bool bodyIn(const Mario *m, float x, float y, float hw, float hh)
{
	float b[4];
	return marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]) && b[0] <= x + hw && b[2] >= x - hw && b[1] <= y + hh &&
	       b[3] >= y - hh;
}

// --- C-7 ---------------------------------------------------------------------
// three Blank Movieclips of its BackGFX: on the slide from the star door (the
// Toad: "it's 1-way"), Mario is pushed back down (xspeed = groundFriction(xspeed,
// 0.01, 1.01) - 1.3); at the bottom of the tower, he is lifted (yspeed -= 0.07,
// and 0.1 where the second overlaps, fallcount = 0)
static void c7Update(Mario *m)
{
	if (game.paused || game.playpause)
		return;
	if (bodyIn(m, 463.45f, -16.05f, 56.15f, 84.03f)) {
		m->xspeed = groundFrictionF(m->xspeed, 0.01f, 1.01f);
		m->xspeed -= 1.3f;
	}
	if (bodyIn(m, -632, -46.05f, 126.72f, 23.09f)) {
		m->yspeed -= 0.07f;
		m->fallCount = 0;
	}
	if (bodyIn(m, -632, -56.05f, 102.93f, 23.09f)) {
		m->yspeed -= 0.1f;
		m->fallCount = 0;
	}
}

static void c13Update(Mario *m)
{
	roomCount++;
	for (unsigned i = 0; i < sizeof(inZones) / sizeof(inZones[0]); i++) {
		const InZone *z = &inZones[i];
		if (z->set == 2 && roomCount >= 3)
			continue;
		if (bodyIn(m, z->x, z->y, 26.5f * z->a, 8 * z->d))
			inroom = z->set != 0;
	}
	if (inroom && coverAlpha > 0) {
		if (!played)
			musicPlay("romfs:/music/bowserplan_intro.ogg", "romfs:/music/bowserplan_repeat.ogg");
		played = true;
		colEnableShape(block, false);
		coverAlpha = fmaxf(coverAlpha - 2, 0);
	} else if (!inroom && coverAlpha < 100) {
		if (played)
			musicPlay(NULL, "romfs:/music/insidethecastlewalls.ogg");
		played = false;
		colEnableShape(block, true);
		coverAlpha = fminf(coverAlpha + 2, 100);
	}
	// the zoom-in clip (950.4, -231.5), scaled -3.795 x -10.943
	if (bodyIn(m, 950.4f, -231.5f, 26.5f * 3.795f, 8 * 10.943f)) {
		if (!game.paused && !game.playpause) {
			if (!zoomSaved) {
				saveZoom = cameraZoomTarget();
				zoomSaved = true;
			}
			if (cameraZoomTarget() < 150)
				cameraSetZoom(cameraZoomTarget() + 1);
		}
	} else if (zoomSaved) {
		if (cameraZoomTarget() > saveZoom)
			cameraSetZoom(cameraZoomTarget() - 1);
		else
			zoomSaved = false;
	}
}

// --- K-1 ---------------------------------------------------------------------
// The hill over a little room (a Rocket Nozzle box in it): K-1BackGFX
// has two Blank Movieclips (53 x 16 around their origin) that set inroom while
// Mario's body touches them, true in the room and false at its door; the hill
// ("K-1FrontGFXAlpha", in FrontGFX at 1233.8, 58.8) fades, each frame:
//     if (BackGFX.inroom) _alpha = max(_alpha - 3, 0) else _alpha = min(_alpha + 3, 100)
// A third one, in the room: if (Invisible && PowerTimer >= 2) PowerTimer = 1
// (the vanish cap ends there).
#define K1_COVER_X 1233.8f
#define K1_COVER_Y 58.8f

static void k1Update(Mario *m)
{
	if (bodyIn(m, 1234.4f, 115.95f, 26.5f * 2.7023f, 8 * 4.9994f))
		inroom = true;
	if (bodyIn(m, 1195.4f, -31.05f, 26.5f * 2.7023f, 8 * 4.9994f))
		inroom = false;
	coverAlpha = inroom ? fmaxf(coverAlpha - 3, 0) : fminf(coverAlpha + 3, 100);
	if (bodyIn(m, 1254.6f, 102.2f, 26.5f * 1.5419f, 8 * 7.6684f) && game.invisible && game.powerTimer >= 2)
		game.powerTimer = 1;
}

// --- C-1 ---------------------------------------------------------------------
// "C-1 Test Darkness" (Front GFX, at 0, -205.4): black see-through gradients
// over the hall, each frame gotoAndStop(n): 8 with BowserKey2 (nothing), 7 with
// BowserKey1, else 6 from 8 Shines, 5 from 5, 4 from 3, 3 from 2, 2 with 1, 1
// with none. Frames 2 to 7 have "C-1 Test Darkness StarCoin Dorr" (at 471.85,
// -10.1 in it): its frame 2 once TotalStarCoins >= 5. Exported at a quarter of
// their size.
#define C1_DARK_X 0
#define C1_DARK_Y -205.4f

static C2D_SpriteSheet darkSheet; // gfx/c1dark.t3s

static int c1DarkFrame(void)
{
	return game.bowserKey2 || cheatCastleUnlock ? 7 : game.bowserKey1 ? 6 : game.shines >= 8 ? 5 : game.shines >= 5 ? 4 :
	       game.shines >= 3 ? 3 : game.shines >= 2 ? 2 : game.shines == 1 ? 1 : 0;
}

// --- C-5 ---------------------------------------------------------------------
// The trap door to Bowser's Trap (8-E2-1). C-5's BackGFX: when "box" (a Blank
// Movieclip at (-453.6, 11.35) scaled 1.943) touches Char.feet and Mario is on
// the ground, Platforms.trapdoor.play() and BackGFX.trapdoorgfx.play(); warp1
// under it leads to 8-E2-1. "C-5 TrappDoor Ground" (Platforms) is open from its
// frame 1: here a lid over the hole until then. "C-5 Trap Door" (trapdoorgfx, at
// (-453.5, 10.75)): two panels on hinges at each end, turned by motion tweens
// (the right one below; the left one the other way), frames 1 to 57 played once.
// With newstar (back with a key) both start open (gotoAndPlay(58)).
#define TRAP_X -453.5f
#define TRAP_Y 10.75f
static int trapFrame;    // -1: closed and waiting
static int trapLid = -1; // the closed ground (colAddRect)
static float trapAngle(int f)
{
	static const struct { u8 f; float a; } keys[] = {
		{0, 0}, {10, 90}, {17, 57.9f}, {26, 90}, {31, 76.2f}, {36, 90}, {40, 82.2f}, {45, 90}, {51, 86.2f}, {57, 90},
	};
	if (f < 0)
		return 0;
	for (unsigned i = 1; i < sizeof(keys) / sizeof(keys[0]); i++)
		if (f <= keys[i].f)
			return keys[i - 1].a + (keys[i].a - keys[i - 1].a) * (f - keys[i - 1].f) / (keys[i].f - keys[i - 1].f);
	return 90;
}

static void trapUpdate(Mario *m)
{
	if (trapFrame < 0) {
		float x0, y0, x1, y1;
		if (m->air || !marioFeetBox(m, &x0, &y0, &x1, &y1))
			return;
		float bx = -453.6f, by = 11.35f, hw = 28.25f * 1.943f;
		if (x1 < bx - hw || x0 > bx + hw || y1 < by - 56.5f || y0 > by)
			return;
		trapFrame = 0;
	}
	if (game.playpause)
		return;
	if (trapFrame < 57)
		trapFrame++;
	if (trapFrame >= 1 && trapLid >= 0) {
		colRemoveRect(trapLid);
		trapLid = -1;
	}
}

static void trapDraw(float ox, float oy)
{
	float a = trapAngle(trapFrame);
	const SpriteFrame *f = &castle_frames[castle_anim_c5_trap_panel[0]];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->image);
	float w = img.subtex->width, h = img.subtex->height;
	// the hinges are at the outer ends, 102 from the middle
	C2D_DrawParams right = {{TRAP_X + 102 + ox, TRAP_Y + oy, w, h}, {w, -f->y}, 0.5f, -a * DEG};
	C2D_DrawParams left = {{TRAP_X - 102 + ox, TRAP_Y + oy, w, h}, {w, -f->y}, 0.5f, (180 + a) * DEG};
	C2D_DrawImage(img, &right, NULL);
	C2D_DrawImage(img, &left, NULL);
}

// --- C-12's clock: "6-Painting" (Tick Tock Clock, castle.c) at (151.9, -129.7),
// its face "6- Picture" at (0, 5.35) in it, with the numbers (the room's tiles
// only have the clock's case)
#define CLOCK_X 151.9f
#define CLOCK_Y -124.35f

// --- "Peach to Bowser Picture" (C-5, C-13) -------------------------------------
// Peach over Bowser; each frame: distance = |_x + _parent._x - Char._x| * 2 - 70,
// between 0 and 100; peach._alpha = distance. The room's tiles have Peach: Bowser
// is drawn over her, 1 - distance / 100 opaque.
static float pictureX, pictureY, bowserAlpha;
static void drawSprite(int idx, float x, float y, float sx, float sy, float angle, float alpha);

static void pictureUpdate(const Mario *m)
{
	float d = fabsf(pictureX - m->x) * 2 - 70;
	bowserAlpha = 1 - fminf(fmaxf(d, 0), 100) / 100;
}

// a frame of the c1dark atlas, four times bigger
static void drawDark(int idx, float x, float y)
{
	const SpriteFrame *f = &c1dark_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(darkSheet, f->image);
	C2D_DrawParams p = {{x, y, img.subtex->width * 4, img.subtex->height * 4}, {-f->x * 4, -f->y * 4}, 0.5f, 0};
	C2D_DrawImage(img, &p, NULL);
}

static void pictureDraw(float ox, float oy)
{
	if (bowserAlpha > 0 && !viewOutside(pictureX + ox, pictureY + oy, 40, 40, 40, 40))
		drawSprite(castle_anim_bowser_picture[0], pictureX + ox, pictureY + oy, 1, 1, 0, bowserAlpha);
}

// bell._x, bell._y
static float bellX(const Pendulum *p)
{
	return -sinf(p->shown * DEG) * p->distance;
}

static float bellY(const Pendulum *p)
{
	return cosf(p->shown * DEG) * p->distance;
}

static void pendulumsInit(const Room *room)
{
	pendCount = 0;
	for (int i = 0; i < room->entity_count && pendCount < MAX_PENDULUMS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_PENDULUM && e->kind != ENT_PENDULUM_ARROW)
			continue;
		const char *t = e->text;
		Pendulum *p = &pends[pendCount++];
		bool arrow = e->kind == ENT_PENDULUM_ARROW;
		*p = (Pendulum){ e->x - room->origin_x, e->y - room->origin_y, paramNum(t, "distance", 150),
		                 paramNum(t, "angle", 70), paramNum(t, "thickness", 20), paramNum(t, "bellsize", 50),
		                 paramNum(t, "basesize", 30), paramNum(t, "speed", arrow ? 0.8f : 800), 0, 0, 0, 0, 0, 0,
		                 !paramIs(t, "graphic", "true", false), false, -1, arrow };
		if (arrow)
			p->rotspeed = p->speed;
		for (int k = 0, n = arrow ? 0 : (int)paramNum(t, "offstart", 0); k < n; k++) {
			p->rotspeed += -p->angle / p->speed;
			p->angle += p->rotspeed;
		}
		p->shown = p->angle;
		p->oldx = bellX(p);
		p->oldy = bellY(p);
		if (p->ground) {
			p->shape = colAddShape(arrow ? &castle_mask_clock_arrow_ground : &castle_mask_pendulum_ground, false);
			colPlaceShape(p->shape, p->x + bellX(p), p->y + bellY(p), arrow ? p->angle : 0, p->bellsize / 100, p->bellsize / 100);
		}
	}
}

static void pendulumUpdate(Pendulum *p, Mario *m)
{
	// newx = bell._x (where it was put last frame), then the bell put at angle
	float newx = bellX(p), newy = bellY(p);
	p->diffx = newx - p->oldx;
	p->diffy = newy - p->oldy;
	p->oldx = newx;
	p->oldy = newy;
	p->shown = p->angle;
	if (p->ground) {
		colPlaceShape(p->shape, p->x + bellX(p), p->y + bellY(p), p->arrow ? p->angle : 0, p->bellsize / 100, p->bellsize / 100);
		if (colShapeHit(p->shape, m->x, m->y + 3)) {
			m->x += p->diffx + p->rotspeed * p->bellsize / 100;
			m->xspeed = groundFrictionF(m->xspeed, 0.3f, 1.1f);
			if (!p->landed)
				m->xspeed -= p->diffx;
			p->landed = true;
		} else {
			if (p->landed) {
				m->xspeed += p->diffx;
				m->yspeed += p->diffy;
			}
			p->landed = false;
		}
	}
	if (!p->arrow)
		p->rotspeed += -p->angle / p->speed;
	p->angle += p->rotspeed;
	if (p->arrow)
		p->angle = fmodf(p->angle, 360);
}

static void pendulumsDraw(float ox, float oy)
{
	for (int i = 0; i < pendCount; i++) {
		const Pendulum *p = &pends[i];
		float x = p->x + ox, y = p->y + oy, r = p->distance + p->bellsize;
		if (viewOutside(x, y, r, r, r, r))
			continue;
		drawSprite(castle_anim_pendulum_arm[0], x, y, p->thickness / 100, p->distance / 100, p->shown, 1);
		drawSprite(p->arrow ? castle_anim_clock_arrow[0] : castle_anim_pendulum_bell[0], x + bellX(p), y + bellY(p),
		           p->bellsize / 100, p->bellsize / 100, p->arrow ? p->shown : 0, 1);
		drawSprite(castle_anim_pendulum_base[0], x, y, p->basesize / 100, p->basesize / 100, 0, 1);
	}
}

// -----------------------------------------------------------------------------

bool castleFxInit(const Room *room)
{
	which = !strcmp(room->id, "C-8") ? ROOM_C8 : !strcmp(room->id, "C-12") ? ROOM_C12 :
	        !strcmp(room->id, "C-13") ? ROOM_C13 :
	        !strcmp(room->id, "Castle") && game.star[41] ? ROOM_GROUNDS :
	        !strcmp(room->id, "C-5") ? ROOM_C5 : !strcmp(room->id, "C-7") ? ROOM_C7 :
	        !strcmp(room->id, "K-1") ? ROOM_K1 : !strcmp(room->id, "C-1") ? ROOM_C1 :
	        !strcmp(room->id, "C-4-SC1") ? ROOM_C4SC1 : !strcmp(room->id, "C-4") ? ROOM_C4 : ROOM_NONE;
	originX = room->origin_x;
	c4Frame = c4Count = 0;
	originY = room->origin_y;
	bowserAlpha = 0;
	if (which == ROOM_C13) {
		pictureX = 921;
		pictureY = -750.6f;
	} else if (which == ROOM_C5) {
		pictureX = -453.95f;
		pictureY = -86.5f;
	}
	if (which == ROOM_C8) {
		c8Switch = false;
		waterY = 0;
		switches[0] = (Switch){1310.9f, -13.8f, false, 0, true, SW_NONE, 0};
		switches[1] = (Switch){1100.25f, -14.05f, true, 21, false, SW_WATCH, 0}; // gotoAndStop("end")
		static const float at[3][2] = {{182.45f, 7.35f}, {657.95f, -5}, {462.95f, 4}};
		for (int i = 0; i < 3; i++) {
			pls[i] = (WaterPL){at[i][0], at[i][1], 0, 0, 0, false, colAddShape(&castle_mask_water_pl, true)};
			colPlaceShape(pls[i].shape, pls[i].x, pls[i].y, 0, 1, 1);
		}
	} else if (which == ROOM_C13) {
		inroom = played = false;
		coverAlpha = 100;
		roomCount = 0;
		zoomSaved = false;
		block = colAddShape(&castle_mask_c13_block, false);
		colPlaceShape(block, 0, 0, 0, 1, 1);
		// "C-13 WarpPipe" (FrontGFX) and "C-13 Warpipe Ground" (C-13 Ground): only
		// with BowserKey3, the way back to 8-12 (door "8-12-Warp")
		if (game.bowserKey3)
			colAddRect(1050.8f, -201.5f, 1082.8f, -161.5f);
	} else if (which == ROOM_K1) {
		inroom = false;
		coverAlpha = 100;
	} else if (which == ROOM_C5) {
		trapFrame = castleFxTrapOpen ? 57 : -1;
		castleFxTrapOpen = false;
		trapLid = trapFrame < 0 ? colAddRect(-558, 6, -354, 23) : -1;
	} else if (which == ROOM_GROUNDS) {
		colPlaceShape(colAddShape(&castle_mask_grounds_pipe, false), -1130.15f, 86.45f, 0, 1, 1);	} else if (which == ROOM_C7 && game.shines < 20) {
		// "C-7 Ground" (C-7Platforms), frame 1: if (TotalStars < 20) nextFrame():
		// its frame 2 adds a block at the top of the 1-way slide
		colAddRect(519.75f, -115.05f, 543.85f, -56.05f);
	}
	if (!strcmp(room->id, "Castle") && game.shines < 63) {
		// "Castle Ground" (CastlePlatforms): if (TotalStars >= 63) gotoAndStop(3),
		// its frame 3 without the ground over the cannon's hole. The room's mask
		// is frame 3
		colAddRect(1008, 154, 1047, 170);
	}
	if (!strcmp(room->id, "C-4H") && game.shines < 1) {
		// "C-4HPlatforms", frame 0: if (TotalStars >= 1) nextFrame(): its frame 1
		// opens the passage to the left of the house (to 9-03's warp), walled up
		// before the first Shine. The room's mask is frame 1
		colAddRect(-660.95f, -498.95f, -597.05f, -431.95f);
	}
	pendulumsInit(room);
	if (which == ROOM_C1 && !darkSheet)
		darkSheet = C2D_SpriteSheetLoad("romfs:/gfx/c1dark.t3x");
	else if (which != ROOM_C1 && darkSheet) {
		C2D_SpriteSheetFree(darkSheet);
		darkSheet = NULL;
	}
	bool drawn = (which != ROOM_NONE && which != ROOM_C7 && which != ROOM_C1) || pendCount; // C-7: nothing drawn
	if (drawn && !sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/castle.t3x");
	else if (!drawn && sheet) {
		C2D_SpriteSheetFree(sheet);
		sheet = NULL;
	}
	return (!drawn || sheet) && (which != ROOM_C1 || darkSheet);
}

void castleFxExit(void)
{
	// the collision shapes go with the room (colClearShapes)
	which = ROOM_NONE;
	block = -1;
	if (trapLid >= 0)
		colRemoveRect(trapLid);
	trapLid = -1;
}

// "C-4-SC1FrontGFX", Layer 2: frame 0 waits (onEnterFrame) for Mario's
// attackFrame "Star", count++ > 3, then play(): a black rectangle over the room's
// top part, where its Shine is, tweens from 3 % to full (frames 1-9) and stays
// (frame 9: stop()). The Shine's light is taken by the dark.
#define C4_DARK_X0 -159.1f
#define C4_DARK_Y0 -439
#define C4_DARK_X1 400.85f
#define C4_DARK_Y1 -242

static void c4Update(void)
{
	if (c4Frame == 0) {
		if (starsGetting() && c4Count++ > 3)
			c4Frame = 1;
	} else if (c4Frame < 9) {
		c4Frame++;
	}
}

void castleFxUpdate(Mario *m, const MarioInput *in)
{
	switch (which) {
	case ROOM_C8:
		for (int i = 0; i < 2; i++)
			switchUpdate(&switches[i], m, in);
		if (!game.playpause) {
			waterY += c8Switch ? -0.5f : 0.5f;
			waterY = fmaxf(fminf(waterY, 0), -150);
			waterSetLevel(waterY);
		}
		for (int i = 0; i < 3; i++)
			plUpdate(&pls[i], m);
		break;
	case ROOM_C13:
		c13Update(m);
		pictureUpdate(m);
		break;
	case ROOM_C5:
		trapUpdate(m);
		pictureUpdate(m);
		break;
	case ROOM_C7:
		c7Update(m);
		break;
	case ROOM_K1:
		k1Update(m);
		break;
	case ROOM_C4SC1:
		c4Update();
		break;
	}
	if (!game.playpause)
		for (int i = 0; i < pendCount; i++)
			pendulumUpdate(&pends[i], m);
}

static void drawSprite(int idx, float x, float y, float sx, float sy, float angle, float alpha)
{
	const SpriteFrame *f = &castle_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->image);
	C2D_DrawParams p = {{x, y, img.subtex->width * sx, img.subtex->height * sy}, {-f->x * sx, -f->y * sy}, 0.5f, angle * DEG};
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	C2D_DrawImage(img, &p, alpha < 1 ? &tint : NULL);
}

void castleFxDraw(float camX, float camY)
{
	if (!sheet)
		return;
	float ox = originX - camX, oy = originY - camY;
	if (which == ROOM_C8) {
		for (int i = 0; i < 3; i++)
			if (!viewOutside(pls[i].x + ox, pls[i].y + oy, 40, 40, 40, 40))
				drawSprite(castle_anim_water_pl[0], pls[i].x + ox, pls[i].y + oy, 1, 1, pls[i].rot, 1);
		for (int i = 0; i < 2; i++)
			drawSprite(castle_anim_switch[switches[i].frame], switches[i].x + ox, switches[i].y + oy, 1, 1, 0, 1);
		// "M2-Painting" (Wet-Dry World, castle.c) at (552.95, -82.1)
		if (!viewOutside(552.95f + ox, -82.1f + oy, 80, 80, 80, 80))
			drawSprite(castle_anim_m2_painting[0], 552.95f + ox, -82.1f + oy, 1, 1, 0, 1);
		castleDrawFlash(-ox, -oy, true);
	} else if (which == ROOM_C5) {
		trapDraw(ox, oy);
		pictureDraw(ox, oy);
	} else if (which == ROOM_C13) {
		pictureDraw(ox, oy);
	} else if (which == ROOM_C4) { // the Level Designer's paintings (castle.c)
		for (int i = 0; i < 3; i++)
			if (!viewOutside(147.8f + i * 130 + ox, -121.25f + oy, 40, 40, 40, 40))
				drawSprite(castle_anim_ld_painting[0], 147.8f + i * 130 + ox, -121.25f + oy, 1, 1, 0, 1);
		castleDrawFlash(-ox, -oy, true);
	} else if (which == ROOM_C12 && !viewOutside(CLOCK_X + ox, CLOCK_Y + oy, 40, 40, 40, 40)) {
		drawSprite(castle_anim_clock_picture[0], CLOCK_X + ox, CLOCK_Y + oy, 1, 1, 0, 1);
		castleDrawFlash(-ox, -oy, true);
	}
	pendulumsDraw(ox, oy);
}

void castleFxDrawFront(float camX, float camY)
{
	if (sheet && which == ROOM_GROUNDS)
		drawSprite(castle_anim_grounds_pipe[0], PIPE_X + originX - camX, PIPE_Y + originY - camY, 1, 1, 0, 1);
	if (sheet && which == ROOM_C13 && game.bowserKey3) // the same Green WarpPipe
		drawSprite(castle_anim_grounds_pipe[0], 1067.45f + originX - camX, -181.55f + originY - camY, 1, 1, 0, 1);
	if (darkSheet && which == ROOM_C1) {
		int f = c1DarkFrame();
		float x = C1_DARK_X + originX - camX, y = C1_DARK_Y + originY - camY;
		if (f < 7)
			drawDark(castle_anim_c1_dark[f], x, y);
		if (f >= 1 && f < 7)
			drawDark(castle_anim_c1_dark_door[game.starCoins >= 5 || cheatCastleUnlock], x + 471.85f, y - 10.1f);
	}
	if (which == ROOM_C4SC1 && c4Frame > 0) {
		float a = c4Frame >= 9 ? 1 : 0.0314f + (1 - 0.0314f) * (c4Frame - 1) / 8;
		float x = C4_DARK_X0 + originX - camX, y = C4_DARK_Y0 + originY - camY;
		C2D_DrawRectSolid(x, y, 0.5f, C4_DARK_X1 - C4_DARK_X0, C4_DARK_Y1 - C4_DARK_Y0, C2D_Color32(0, 0, 0, (u8)(a * 255)));
	}
	if (sheet && which == ROOM_K1 && coverAlpha > 0)
		drawSprite(castle_anim_k1_cover[0], K1_COVER_X + originX - camX, K1_COVER_Y + originY - camY, 1, 1, 0, coverAlpha / 100);
	if (!sheet || which != ROOM_C13 || coverAlpha <= 0)
		return;
	// drawn at half size: twice as big
	drawSprite(castle_anim_c13_cover[0], COVER_X + originX - camX, COVER_Y + originY - camY, 2, 2, 0, coverAlpha / 100);
}
