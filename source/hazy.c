// Hazy Maze Cave (see hazy.h). Places are those of the ActionScript code (the
// room's origin at 0, 0).
#include <math.h>
#include <string.h>
#include <citro2d.h>
#include "sheets.h"
#include "hazy.h"
#include "params.h"
#include "lavaland.h"
#include "hazy_data.h"
#include "path_table.h"
#include "camera.h"
#include "collision.h"
#include "game.h"
#include "ice.h"
#include "music.h"
#include "powerups.h"
#include "sfx.h"
#include "water.h"

#define MUSIC_HAZY_ROCK "romfs:/music/hazymazecave_rock.ogg"
#define MUSIC_HAZY_HAZE "romfs:/music/hazymazecave_haze.ogg"

extern const IceMask haze_mask; // haze_table.c, from tools/export_haze.py

static char prevRoom[16];
static C2D_SpriteSheet sheet;
static int originX, originY;
static bool r32, r33, r35, r36;

// 3-8's BackGFX, frame 0: count < 48: Camcenter = star (the Shine, starnum 15, at
// (2474.8, 764.4)), Camspeed 2; count < 150: back on Mario (CharCode sets Camcenter
// to Char again every frame), Camspeed 30, MaxCamspeed 35; playpause all along;
// then nextFrame(), playpause = false
// 4-11's BackGFX, frame 1: the same, on the Shine of the library (833.8, -1985.5);
// 1-5's BackGFX, frame 0: the same, on the Shine of the mountain ("secretstar",
// starnum 5, at (2524.75, -853.05))
static int lakeIntro = -1;
static float lakeStarX, lakeStarY;

// 3-3's BackGFX: hit = true on load
static bool hit;
// 3-6's gas: its count of ticks in it
static int hazeCount;

// 3-2: "3-2 Cave-in" at (716.4, 2123.75) in the BackGFX, "3-2 Cave in ground"
// at (693.35, 2056.25) in Platforms
#define CAVEIN_X 716.4f
#define CAVEIN_Y 2123.75f
#define CAVEIN_GROUND_X 693.35f
#define CAVEIN_GROUND_Y 2056.25f
static bool cavein;
static int caveinShape = -1;

// 3-5: "3-5 Carpet" at (-1213.6, -112.55) in the BackGFX. Frame 0: stop(),
// played = landedon = false; while the game isn't paused or held, played once
// the carpet is landed on, then it plays on to its last frame and back to 0.
#define CARPET_X -1213.6f
#define CARPET_Y -112.55f
static struct {
	bool on;
	int frame;        // of the path clip
	bool played, landedon;
	float x, y;       // "Rainbow Carpet Code"
	float oldx, oldy, diffx, diffy, olderx, oldery, accelx, accely;
	float plx, ply;   // the RainbowCarpetPL it attached to BPlatforms
	float px, py;     // where it was a tick ago: drawn in between (the screen is ~60 Hz)
	int shape;
	int pic;          // "Rainbow Carpet Clip": 9 pictures, 2 frames each
} carpet;

// 3-3: "Water PL" (Scale 1) in the FrontGFX at (0, 0)
#define MAX_WATER_PL 32
typedef struct {
	float x, y, rot, yspeed, diffy, weightY;
	float scale;      // "Scale": 1, or 2 (6-1-2's second one): twice as wide
	bool landedon;
	int shape;
} WaterPL;
static WaterPL pls[MAX_WATER_PL];
static int plCount;

static void songChange(int a)
{
	// _root.HazymazeCaveSongChange(a): Invincible, Metal, Invisible, WingCap
	// false, PowerTimer 0; SongIntro "None"; the other loop from timeinsong
	powerupsReset();
	musicSwitchLoop(a ? MUSIC_HAZY_HAZE : MUSIC_HAZY_ROCK);
}

static bool powered(void)
{
	return game.metal || game.invincible || game.invisible;
}

bool hazyInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	r32 = !strcmp(room->id, "3-2");
	r33 = !strcmp(room->id, "3-3");
	r35 = !strcmp(room->id, "3-5");
	r36 = !strcmp(room->id, "3-6");
	lakeIntro = -1;
	if (!strcmp(room->id, "3-8")) {
		lakeIntro = 0;
		lakeStarX = 2474.8f;
		lakeStarY = 764.4f;
	} else if (!strcmp(room->id, "4-11")) {
		lakeIntro = 0;
		lakeStarX = 833.8f;
		lakeStarY = -1985.5f;
	} else if (!strcmp(room->id, "1-5")) {
		lakeIntro = 0;
		lakeStarX = 2524.75f;
		lakeStarY = -853.05f;
	}
	// the warps between 3-5 and 3-6 change the song before changecourse
	if (r36 && !strcmp(prevRoom, "3-5"))
		songChange(1);
	if (r35 && !strcmp(prevRoom, "3-6"))
		songChange(0);
	strncpy(prevRoom, room->id, sizeof(prevRoom) - 1);
	hit = true;
	hazeCount = 0;

	// both clips: stop(); if (_root.Starnum >= 3) nextFrame() (empty)
	cavein = r32 && game.starnum < 3;
	caveinShape = -1;
	if (cavein) {
		caveinShape = colAddShape(&mask_cavein_ground, false);
		colPlaceShape(caveinShape, CAVEIN_GROUND_X, CAVEIN_GROUND_Y, 0, 1, 1);
	}

	memset(&carpet, 0, sizeof(carpet));
	carpet.shape = -1;
	if (r35) {
		carpet.on = true;
		carpet.x = carpet.oldx = carpet.plx = CARPET_X + path_3_5_carpet[0].x / PATH_UNIT;
		carpet.y = carpet.oldy = carpet.ply = CARPET_Y + path_3_5_carpet[0].y / PATH_UNIT;
		carpet.px = carpet.x;
		carpet.py = carpet.y;
		carpet.shape = colAddShape(&mask_carpet, true);
		colPlaceShape(carpet.shape, carpet.plx, carpet.ply, 0, 1, 1);
	}

	plCount = 0;
	for (int i = 0; i < room->entity_count && plCount < MAX_WATER_PL; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_WATER_PL)
			continue;
		WaterPL *p = &pls[plCount++];
		*p = (WaterPL){0};
		p->scale = paramNum(e->text, "Scale", 1) == 2 ? 2 : 1;
		p->x = e->x - originX;
		p->y = lavalandWaterPlStart(room->id, p->x, e->y - originY); // Wet-Dry World: on the water
		p->shape = colAddShape(&mask_water_pl, true);
		colPlaceShape(p->shape, p->x, p->y, 0, p->scale, 1);
	}

	bool need = cavein || carpet.on || plCount;
	return sheetKeep(&sheet, need, "romfs:/gfx/hazy.t3x");
}

void hazyExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
}

static void updateCarpet(Mario *m)
{
	carpet.px = carpet.x;
	carpet.py = carpet.y;
	if (!game.paused) {
		// the path clip (its onEnterFrame, then the frame's own stop())
		if (!game.playpause) {
			if (carpet.landedon)
				carpet.played = true;
			if (carpet.played && ++carpet.frame >= PATH_3_5_CARPET_COUNT) {
				carpet.frame = 0; // frame 0 again: stop(), played = landedon = false
				carpet.played = false;
				carpet.landedon = false;
			}
		}
		const PathFrame *f = &path_3_5_carpet[carpet.frame];
		carpet.x = CARPET_X + f->x / PATH_UNIT;
		carpet.y = CARPET_Y + f->y / PATH_UNIT;
		if (fabsf(carpet.x - carpet.px) > 16 || fabsf(carpet.y - carpet.py) > 16) {
			carpet.px = carpet.x; // back to the start: no sliding across
			carpet.py = carpet.y;
		}
		// "Rainbow Carpet Code": carries Mario on its ground (last tick's place)
		float dx = carpet.diffx + carpet.accelx, dy = carpet.diffy + carpet.accely;
		// (port: already on it, his feet inside the ground do too, see rainbow.c)
		if (colShapeHit(carpet.shape, m->x + dx, m->y + dy + 3) || (carpet.landedon && colShapeHit(carpet.shape, m->x + dx, m->y + 3))) {
			m->x += dx;
			m->y += carpet.diffy;
			m->xspeed = groundFrictionF(m->xspeed, 0.3f, 1.1f);
			if (colShapeHit(carpet.shape, m->x + dx, m->y + dy - 3))
				m->y--;
			if (!carpet.landedon)
				m->xspeed -= carpet.diffx;
			carpet.landedon = true;
		} else {
			if (carpet.landedon) {
				m->xspeed += carpet.diffx;
				m->yspeed += carpet.diffy / 2;
			}
			carpet.landedon = false;
		}
		carpet.plx = carpet.x;
		carpet.ply = carpet.y;
		colPlaceShape(carpet.shape, carpet.plx, carpet.ply, 0, 1, 1);
		carpet.diffx = carpet.x - carpet.oldx;
		carpet.diffy = carpet.y - carpet.oldy;
		carpet.oldx = carpet.x;
		carpet.oldy = carpet.y;
		carpet.accelx = carpet.diffx - carpet.olderx;
		carpet.accely = carpet.diffy - carpet.oldery;
		carpet.olderx = carpet.diffx;
		carpet.oldery = carpet.diffy;
	}
	carpet.pic = (carpet.pic + 1) % 18;
}

// "Water PL": floats up while under the surface, sinks while above it, tilts
// as the water rises at either end, and is pushed down by Mario landing on it
static void updateWaterPL(WaterPL *p, Mario *m)
{
	if (game.paused)
		return;
	float olddiffy = p->y;
	int count = 0;
	while (waterHit(p->x, p->y - count + 5) && ++count <= 7)
		;
	if (count > 7)
		count = 8;
	if (!colSolid(p->x, p->y - 8))
		p->yspeed -= count / 15.0f;
	count = 0;
	while (!waterHit(p->x, p->y + count + 5) && ++count <= 7)
		;
	if (count > 7)
		count = 8;
	if (!colSolid(p->x, p->y + 8))
		p->yspeed += count / 15.0f;
	p->rot *= 0.7f;
	count = 0;
	while (waterHit(p->x + 25 * p->scale, p->y - count + 5) && ++count <= 9)
		;
	if (count > 9)
		count = 10;
	p->rot += count / p->scale;
	count = 0;
	while (waterHit(p->x - 25 * p->scale, p->y - count + 5) && ++count <= 9)
		;
	if (count > 9)
		count = 10;
	p->rot -= count / p->scale;
	p->y += p->yspeed;
	p->yspeed *= 0.8f;
	p->yspeed = fmaxf(p->yspeed, -3);
	p->yspeed = fminf(p->yspeed, 3);
	for (int k = 0; k < 64 && colSolid(p->x, p->y - 7); k++)
		p->y++;
	for (int k = 0; k < 64 && colSolid(p->x, p->y + 7); k++)
		p->y--;
	p->diffy = olddiffy - p->y;
	// its WaterPLGround, placed where the plank is
	colPlaceShape(p->shape, p->x, p->y, p->rot, p->scale, 1);
	if (colShapeHit(p->shape, m->x, m->y + p->diffy + 3) && m->yspeed > -3) {
		m->y -= p->yspeed;
		float distance = fmaxf(-60, fminf(60, (m->x - p->x) / p->scale));
		p->rot += distance / 15;
		if (!p->landedon)
			p->yspeed += m->yspeed / 3 / p->scale;
		p->landedon = true;
	} else {
		p->weightY *= 0.3f;
		if (p->landedon) {
			p->yspeed -= m->yspeed / 5 / p->scale;
			float distance = fmaxf(-60, fminf(60, (m->x - p->x) / p->scale));
			p->rot += distance * fabsf(m->yspeed / 5) / 25;
		}
		p->landedon = false;
	}
	colPlaceShape(p->shape, p->x, p->y, p->rot, p->scale, 1);
}

static bool inHaze(float x, float y)
{
	const IceMask *k = &haze_mask;
	int px = (int)floorf(x) - k->x, py = (int)floorf(y) - k->y;
	if (px < 0 || py < 0 || px >= k->w || py >= k->h)
		return false;
	return k->bits[py * ((k->w + 7) / 8) + (px >> 3)] & (0x80 >> (px & 7));
}

bool hazyCamera(float *x, float *y)
{
	if (lakeIntro < 0 || lakeIntro >= 48)
		return false;
	*x = lakeStarX;
	*y = lakeStarY;
	return true;
}

bool hazyCameraSpeed(float *div, float *maxStep)
{
	if (lakeIntro < 0)
		return false;
	// the camera moves 1/Camspeed of the way a tick (32 a second), here a frame (60)
	*div = (lakeIntro < 48 ? 2 : 30) * 59.831f / 32;
	*maxStep = lakeIntro < 48 ? 0 : 35 * 32 / 59.831f;
	return true;
}

void hazyUpdate(Mario *m)
{
	if (lakeIntro >= 0 && !game.paused) {
		if (lakeIntro < 150) {
			game.playpause = true;
			lakeIntro++;
		} else {
			game.playpause = false;
			lakeIntro = -1;
		}
	}
	// 3-3's BackGFX: Char._y - _y < 1600 is the cave, the rest the lake below
	if (r33 && !game.paused) {
		if (m->y < 1600) {
			if (!powered()) {
				if (!hit)
					songChange(0);
				hit = true;
			}
		} else if (!powered()) {
			if (hit)
				songChange(1);
			hit = false;
		}
	}
	// "Hazy Maze Cave - Haze": box.hitTest(Char._x, Char._y - 7, true) && Metal !== true
	if (r36 && !game.paused) {
		if (inHaze(m->x, m->y - 7) && !game.metal) {
			// (its "Coure.Char.xspeed *= 0.97" misses Char: no slowing down)
			if (++hazeCount > 32 * 1.5f) {
				sfxPlay(SFX_DRAIN);
				game.hp--;
				if (game.hp <= 0 && m->action != ACT_DROWN)
					m->action = ACT_DROWN; // attack = true, attackFrame = "Drown"
				hazeCount = 0;
			}
		} else {
			hazeCount = 0;
		}
	}
	if (carpet.on)
		updateCarpet(m);
	for (int i = 0; i < plCount; i++)
		updateWaterPL(&pls[i], m);
}

static void drawPic(int pic, float x, float y, float rot, float camX, float camY)
{
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, pic);
	float w = img.subtex->width, h = img.subtex->height;
	if (viewOutside(x + originX - camX, y + originY - camY, w + 64, h + 64, w + 64, h + 64))
		return;
	static const struct { short x, y; } at[] = {
		{HAZY_CAVEIN_X, HAZY_CAVEIN_Y}, {HAZY_CARPET0_X, HAZY_CARPET0_Y}, {HAZY_CARPET1_X, HAZY_CARPET1_Y},
		{HAZY_CARPET2_X, HAZY_CARPET2_Y}, {HAZY_CARPET3_X, HAZY_CARPET3_Y}, {HAZY_CARPET4_X, HAZY_CARPET4_Y},
		{HAZY_CARPET5_X, HAZY_CARPET5_Y}, {HAZY_CARPET6_X, HAZY_CARPET6_Y}, {HAZY_CARPET7_X, HAZY_CARPET7_Y},
		{HAZY_CARPET8_X, HAZY_CARPET8_Y}, {HAZY_WATERPL_X, HAZY_WATERPL_Y},
		{HAZY_WATERPL2_X, HAZY_WATERPL2_Y},
	};
	C2D_DrawParams p = {{x + originX - camX, y + originY - camY, w, h}, {-at[pic].x, -at[pic].y}, 0.5f, rot * (float)M_PI / 180};
	C2D_DrawImage(img, &p, NULL);
}

void hazyDraw(float camX, float camY, float tick)
{
	if (!sheet)
		return;
	if (cavein)
		drawPic(HAZY_CAVEIN, CAVEIN_X, CAVEIN_Y, 0, camX, camY);
	if (carpet.on)
		drawPic(HAZY_CARPET0 + carpet.pic / 2, carpet.px + (carpet.x - carpet.px) * tick, carpet.py + (carpet.y - carpet.py) * tick, 0, camX, camY);
	for (int i = 0; i < plCount; i++)
		drawPic(pls[i].scale == 2 ? HAZY_WATERPL2 : HAZY_WATERPL, pls[i].x, pls[i].y, pls[i].rot, camX, camY);
}
