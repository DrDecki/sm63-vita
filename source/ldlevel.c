// Playing a Level Designer level: see ldlevel.h.
//
// From the original (DOMDocument, Layer 1): PlayLevelDesignerLevel(), which cuts
// the level in sections and draws its edges, LDAttachTile() and LDAttachItems().
// Tile (X, Y) is the square from (32 X - 32, 32 Y - 32) to (32 X, 32 Y).

#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "game.h"
#include "ldlevel.h"
#include "ldtiles.h"
#include "lditems.h"
#include "platform_masks.h"
#include "rooms.h"
#include "sfx.h"
#include "water.h"
#include "world.h"

// the room around the tiles: the walls on the left and the top, the fall below
#define ORIGIN 64
#define BELOW 160
#define MAX_ENTITIES 4096
#define MAX_SECTIONS 64
#define MAX_WATERS 32
#define MAX_POLYGONS 400
#define MAX_CIRCLE 32   // platforms on one "Green Circle Platform" item
#define CELL 128        // grid of the items' grounds
#define NO_NODE 0xFFFF
#define FAR 3200        // pixels around the level

typedef struct {
	const LdItemInfo *info;
	float x, y, cs, sn;
	float xs;           // _xscale / 100
	float x0, y0, x1, y1; // the picture's box
} Decor;

typedef struct {
	u16 decor, next;
} Node;

typedef struct {
	Room room;          // room.id is id[]
	char id[24];
	int number;         // startBlock, 0 when the level isn't cut
	int left, w, h;     // its columns in the level
	RoomEntity *entities;
	u16 *source;        // each entity's item, or MAX_ITEMS + tile order
	RoomWarp *warps;
	char *text;         // the entities' settings
	size_t textUsed, textSize;
	WaterDef waters[MAX_WATERS];
	int waterCount;
	Decor *decor;
	int decorCount;
	u16 *cells;
	Node *nodes;
	int nodeCount, cw, ch;
	float camL, camT, camR, camB, fallY;
	bool cut;
} Section;

static LdLevel level;
static bool open;
static Section sections[2];     // the room up, and the next one while it's got ready
static const Section *cur;      // the one worldLoad() started
static int split[MAX_SECTIONS + 1], splitCount; // LevelSplitX, sorted; 0: not cut
static char sectionNames[MAX_SECTIONS + 1][24];
static int redCoins, silverStars; // _root.LDRedCoin, LDSilverStar
static u8 *boxOn;               // breakable boxes still there, a bit a tile
static u8 *taken;               // a bit an item, then a bit a tile
static size_t takenBits;
static float orangeCount;       // _root.OrangeBlockPLCount
static int skipped;
static int ticks;               // _root.LDount
static float startXspeed, startYspeed;
static C2D_SpriteSheet tileSheets[LD_TILE_SHEETS], itemSheet, oddSheet;

static void freeSection(Section *s)
{
	free(s->entities);
	free(s->source);
	free(s->warps);
	free(s->text);
	free(s->decor);
	free(s->cells);
	free(s->nodes);
	memset(s, 0, sizeof *s);
}

static void freeSheets(void)
{
	for (int k = 0; k < LD_TILE_SHEETS; k++) {
		if (tileSheets[k])
			C2D_SpriteSheetFree(tileSheets[k]);
		tileSheets[k] = NULL;
	}
	if (itemSheet)
		C2D_SpriteSheetFree(itemSheet);
	if (oddSheet)
		C2D_SpriteSheetFree(oddSheet);
	itemSheet = oddSheet = NULL;
}

void ldClose(void)
{
	freeSheets();
	freeSection(&sections[0]);
	freeSection(&sections[1]);
	cur = NULL;
	ldFree(&level);
	free(boxOn);
	free(taken);
	boxOn = taken = NULL;
	open = false;
}

static int byNumber(const void *a, const void *b)
{
	return *(const int *)a - *(const int *)b;
}

LdError ldOpen(const char *code, size_t len)
{
	ldClose();
	LdError e = ldParse(code, len, &level);
	if (e != LD_OK) {
		ldFree(&level);
		return e;
	}
	size_t tiles = (size_t)level.w * level.h;
	takenBits = level.itemCount + tiles;
	boxOn = calloc(1, tiles / 8 + 1);
	taken = calloc(1, takenBits / 8 + 1);
	if (!boxOn || !taken) {
		open = true;
		ldClose();
		return LD_ERR_MEMORY;
	}
	open = true;
	redCoins = silverStars = 0;
	orangeCount = 0;
	splitCount = 0;
	for (int i = 0; i < level.itemCount; i++) {
		if (level.items[i].odd)
			continue;
		redCoins += level.items[i].type == 3;
		silverStars += level.items[i].type == 5;
		if (level.items[i].type == 43 && splitCount < MAX_SECTIONS - 2 &&
		    level.items[i].x >= 32 && level.items[i].x < level.w * 32)
			split[splitCount++] = (int)level.items[i].x;
	}
	if (splitCount) {
		split[splitCount++] = 0;
		split[splitCount++] = level.w * 32;
		qsort(split, splitCount, sizeof split[0], byNumber);
		for (int i = 1; i < splitCount; i++)
			snprintf(sectionNames[i], sizeof sectionNames[i], LD_ROOM "%d", i);
	}
	return LD_OK;
}

const char *ldName(void)
{
	return open ? level.name : "";
}

int ldSkipped(void)
{
	return skipped;
}

// ---- the room of a section -------------------------------------------------

static float bounded(float v)
{
	return isfinite(v) ? fmaxf(-100000, fminf(100000, v)) : 0;
}

static float num(const LdItem *it, int field)
{
	return bounded(ldFieldNum(&level, it, field));
}

// Boolean(Number(field))
static bool flag(const LdItem *it, int field)
{
	return ldFieldNum(&level, it, field) != 0;
}

static bool has(const LdItem *it, int field)
{
	return *ldField(&level, it, field) != 0;
}

// one of the words of a list, the first when the code has something else
static const char *word(const LdItem *it, int field, const char *const *words, int n)
{
	const char *f = ldField(&level, it, field);
	for (int i = 0; i < n; i++)
		if (!strcmp(f, words[i]))
			return words[i];
	return words[0];
}
#define WORD(it, f, ...) word(it, f, (const char *const[]){ __VA_ARGS__ }, sizeof((const char *const[]){ __VA_ARGS__ }) / sizeof(char *))

typedef struct {
	Section *s;
	int count, max;
	int source;
	size_t start;       // of the entity's text
	bool failed;
} Builder;

// adds to the settings of the entity being made
static void put(Builder *b, const char *fmt, ...)
{
	Section *s = b->s;
	va_list a;
	va_start(a, fmt);
	int n = vsnprintf(NULL, 0, fmt, a);
	va_end(a);
	if (n < 0 || b->failed)
		return;
	if (s->textUsed + n + 2 > s->textSize) {
		size_t size = (s->textUsed + n + 2) * 2 + 4096;
		char *t = realloc(s->text, size);
		if (!t) {
			b->failed = true;
			return;
		}
		s->text = t;
		s->textSize = size;
	}
	va_start(a, fmt);
	vsnprintf(s->text + s->textUsed, n + 1, fmt, a);
	va_end(a);
	s->textUsed += n;
}

// Ends the entity whose settings were just put. The text's place is kept as an
// offset until the section is whole (the buffer moves as it grows).
static RoomEntity *add(Builder *b, EntityKind kind, float x, float y)
{
	Section *s = b->s;
	if (b->failed || b->count >= b->max) {
		skipped++;
		s->textUsed = b->start;
		return NULL;
	}
	bool text = s->textUsed > b->start;
	RoomEntity *e = &s->entities[b->count];
	s->source[b->count++] = (u16)b->source;
	*e = (RoomEntity){ .kind = kind, .x = (int)roundf(x) + ORIGIN, .y = (int)roundf(y) + ORIGIN };
	e->text = text ? (const char *)(uintptr_t)(b->start + 1) : NULL;
	if (text)
		s->text[s->textUsed++] = 0;
	b->start = s->textUsed;
	return e;
}

static void turned(RoomEntity *e, float degrees)
{
	if (!e)
		return;
	float r = degrees * (float)M_PI / 180;
	e->m[0] = e->m[3] = cosf(r);
	e->m[1] = sinf(r);
	e->m[2] = -e->m[1];
}

// the settings shared by the items 7 and 9: fields 3 to 12
static void putMoving(Builder *b, const LdItem *it)
{
	put(b, "DirectionX=%s;DirectionY=%s;distanceX=%g;distanceY=%g;accelX=%g;accelY=%g;speedX=%g;speedY=%g;Xoffstart=%g;Yoffstart=%g;scale=%g",
	    WORD(it, 9, "Right", "Left"), WORD(it, 10, "Up", "Down"), num(it, 5), num(it, 6), num(it, 11), num(it, 11),
	    num(it, 3), num(it, 4), num(it, 7), num(it, 8), num(it, 12));
}

static const LdItemInfo *itemInfo(int type, bool odd)
{
	for (int i = 0; odd && i < ldOddInfoCount; i++)
		if (ldOddInfo[i].type == type)
			return &ldOddInfo[i];
	for (int i = 0; i < ldItemInfoCount; i++)
		if (ldItemInfo[i].type == type)
			return &ldItemInfo[i];
	return NULL;
}

// LDItemNumRotatable(), LDItemNumFlippable()
static bool rotatable(int t)
{
	return !(t < 28 || (t >= 50 && t <= 87) || t == 38 || t == 39 || t == 40);
}

static void addDecor(Section *s, const LdItem *it, const LdItemInfo *info)
{
	Decor *d = &s->decor[s->decorCount];
	*d = (Decor){ info, it->x - s->left * 32, it->y, 1, 0, 1 };
	if (rotatable(info->type)) {
		d->xs = flag(it, 3) ? 1 : -1;
		float r = num(it, 4) * (float)M_PI / 180;
		d->cs = cosf(r);
		d->sn = sinf(r);
	}
	const ShapeMask *m = info->mask;
	float x0 = info->x, y0 = info->y, x1 = x0 + info->w, y1 = y0 + info->h;
	if (m) {
		x0 = fminf(x0, m->x);
		y0 = fminf(y0, m->y);
		x1 = fmaxf(x1, m->x + m->w);
		y1 = fmaxf(y1, m->y + m->h);
	}
	d->x0 = d->y0 = INFINITY;
	d->x1 = d->y1 = -INFINITY;
	for (int k = 0; k < 4; k++) {
		float px = (k & 1 ? x1 : x0) * d->xs, py = k & 2 ? y1 : y0;
		float wx = d->x + px * d->cs - py * d->sn, wy = d->y + px * d->sn + py * d->cs;
		d->x0 = fminf(d->x0, wx);
		d->x1 = fmaxf(d->x1, wx);
		d->y0 = fminf(d->y0, wy);
		d->y1 = fmaxf(d->y1, wy);
	}
	s->decorCount++;
}

static void addWater(Section *s, const LdItem *it)
{
	if (s->waterCount >= MAX_WATERS) {
		skipped++;
		return;
	}
	WaterDef *w = &s->waters[s->waterCount++];
	float r = num(it, 3) * (float)M_PI / 180;
	float length = fmaxf(10, fminf(32000, num(it, 4))), deep = fmaxf(0, fminf(32000, num(it, 5)));
	int n = (int)roundf(length / 10) + 1;
	*w = (WaterDef){
		.m = { cosf(r), sinf(r), -sinf(r), cosf(r), it->x - s->left * 32, it->y - 16 },
		.length = (short)length, .deep = (short)deep, .polygons = (short)(n > MAX_POLYGONS ? MAX_POLYGONS : n),
		.randomwave = 1, .strength = 0.3f, .r = 40, .g = 128, .b = 215, .a = 128, .straight = true,
	};
}

// startBlock: the section of a cut level that has x in it
static int sectionAt(float x)
{
	int n = 1;
	for (int i = 1; i < splitCount; i++)
		if (x > split[i - 1] && x < split[i]) {
			n = i;
			break;
		}
	// cuts closer than a tile leave no room between them
	while (n < splitCount - 1 && split[n] / 32 <= split[n - 1] / 32)
		n++;
	return n;
}

// a door or a pipe within the level (doorplace = "XY")
//
// DoorTrasition("XY") puts Mario at the place in the same section, even past its
// ends; the test of the ways beside (LevelDesignerEnterFrame) then takes him to
// PlayLevelDesignerLevel(), which starts the section that has the place in it, however
// far. Here the door leads there at once.
static void addWay(Section *s, const LdItem *it, int flags)
{
	RoomWarp *w = &s->warps[s->room.warp_count++];
	int x = (int)roundf(it->x) - s->left * 32 + ORIGIN, y = (int)roundf(it->y) - 16 + ORIGIN;
	float to = num(it, 3);
	int n = s->number, left = s->left, wide = s->w;
	if (n && ((to - s->left * 32 > s->w * 32 - 64 && n < splitCount - 1) || (to - s->left * 32 < 64 && n > 1))) {
		to = to - s->left * 32 < 64 ? fminf(to, split[n - 1] - 96) : fmaxf(to, split[n] + 96);
		n = sectionAt(to);
		left = split[n - 1] / 32;
		wide = split[n] / 32 - left;
	}
	to -= left * 32;
	if (n != s->number) { // startX, away from the ways beside
		if (n > 1)
			to = fmaxf(to, 96);
		if (n < splitCount - 1)
			to = fminf(to, wide * 32 - 96);
	}
	*w = (RoomWarp){ .kind = WARP_DOOR, .x0 = x, .y0 = y, .x1 = x, .y1 = y, .room = n == s->number ? s->id : sectionNames[n], .in = "StarIn",
	                 .x = fmaxf(-ORIGIN, fminf(wide * 32 + ORIGIN, to)),
	                 .y = fmaxf(-ORIGIN, fminf(s->h * 32 + ORIGIN, num(it, 4))), .flags = flags };
	w->camX = w->x;
	w->camY = w->y;
}

// LDAttachItems(), for one item
static void addItem(Builder *b, const LdItem *it)
{
	Section *s = b->s;
	const float x = it->x - s->left * 32, y = it->y;
	const int t = it->type;
	// far outside the level: never seen
	if (x < -FAR || x > s->w * 32 + FAR || y < -FAR || y > s->h * 32 + FAR) {
		skipped++;
		return;
	}
	switch (it->odd ? 0 : t) { // odd: only a picture, and its ground (LDAttachItems)
	case 1: case 43: // Mario's start, a cut
		return;
	case 2: add(b, ENT_COIN, x, y); return;
	case 3: add(b, ENT_RED_COIN, x, y); return;
	case 4: add(b, ENT_BLUE_COIN, x, y); return;
	case 5: add(b, ENT_SILVER_STAR, x, y); return;
	case 6:
		put(b, "appear=ld%s", redCoins > 0 || silverStars > 0 ? ";invis=true" : "");
		add(b, ENT_SHINE, x, y);
		return;
	case 7:
		putMoving(b, it);
		if (flag(it, 13)) {
			if (has(it, 14))
				put(b, ";disapearcount=%g", num(it, 14));
			add(b, ENT_TOUCH_GREEN, x, y);
		} else {
			add(b, ENT_MOVING_GREEN, x, y);
		}
		return;
	case 8: {
		int n = (int)num(it, 4);
		for (int k = 0; k < n && k < MAX_CIRCLE; k++) {
			put(b, "speed=%g;distance=%g;angle=%g;scale=%g", num(it, 3), num(it, 5), num(it, 6) + k * (360.0f / n), num(it, 7));
			add(b, ENT_GREEN_CIRCLE, x, y);
		}
		return;
	}
	case 9:
		putMoving(b, it);
		put(b, ";blocktype=%g;rotdirection=%s", num(it, 13), WORD(it, 14, "Left", "Right"));
		if (has(it, 15))
			put(b, ";rotspeed=%g", num(it, 15));
		if (has(it, 16)) // "none": never waits, as a number that isn't one
			put(b, strcmp(ldField(&level, it, 16), "none") ? ";rotwait=%g" : ";rotwait=none", num(it, 16));
		add(b, ENT_ROT_BLOCK, x, y);
		return;
	case 11: add(b, ENT_FALLING_LOG, x, y); return;
	case 12: case 13: case 14: case 15:
		put(b, "scale=%d", t - 11);
		add(b, ENT_TIPPING_LOG, x, y);
		return;
	case 16: add(b, ENT_WATER_PL, x, y); return;
	case 17: put(b, "Scale=2"); add(b, ENT_WATER_PL, x, y); return;
	case 18: case 19:
		put(b, "speed=%g;scale=%d", num(it, 3), t - 17);
		turned(add(b, ENT_FLIPPING_PL, x, y), num(it, 4));
		return;
	case 20: add(b, ENT_PENDULUM, x, y); return;
	case 21: put(b, "angle=-70"); add(b, ENT_PENDULUM, x, y); return;
	case 22: add(b, ENT_PENDULUM_ARROW, x, y); return;
	case 23: put(b, "speed=-0.8"); add(b, ENT_PENDULUM_ARROW, x, y); return;
	case 24: add(b, ENT_ROT_TRIANGLE, x, y); return;
	case 25: put(b, "rotdirection=Right"); add(b, ENT_ROT_TRIANGLE, x, y); return;
	case 26: put(b, "rotwait=0"); add(b, ENT_ROT_TRIANGLE, x, y); return;
	case 27: put(b, "rotwait=0;rotdirection=Right"); add(b, ENT_ROT_TRIANGLE, x, y); return;
	case 37: {
		float a = (num(it, 4) + 90) * (float)M_PI / 180, k = num(it, 3);
		put(b, "xblast=%g;yblast=%g", -cosf(a) * k, -sinf(a) * k - k / 4);
		turned(add(b, ENT_SLING, x, y), num(it, 4));
		return;
	}
	case 38: addWater(s, it); return;
	case 39:
		put(b, "doorplace=XY;doortype=%g", num(it, 5));
		add(b, ENT_DOOR, x, y - 16);
		addWay(s, it, 0);
		return;
	case 40: addWay(s, it, WARP_PIPE); break; // and its picture
	case 44:
		// the Thwomps of the May 2012 version, which isn't the one ported (2010): their
		// settings are, in order, those of its "Thwomp Clip" (9-06), whose defaults
		// they have
		put(b, "count=%g;waittime=%g;groundwaittime=%g;fallspeed=%g;fallaccel=%g;Xrange=%g;mariowait=%s", num(it, 3), num(it, 4),
		    num(it, 5), fmaxf(0, fminf(60, num(it, 6))), fmaxf(0, fminf(60, num(it, 7))), num(it, 10), flag(it, 11) ? "true" : "false");
		add(b, ENT_THWOMP, x, y);
		return;
	case 51: add(b, ENT_GOOMBA, x, y); return;
	case 52: put(b, "scale=2"); add(b, ENT_GOOMBA, x, y); return;
	case 53: put(b, "scale=0.5"); add(b, ENT_GOOMBA, x, y); return;
	case 54: add(b, ENT_SHYGUY, x, y); return;
	case 55: put(b, "State=Flying"); add(b, ENT_SHYGUY, x, y); return;
	case 56: put(b, "underwater=true"); add(b, ENT_KOOPA, x, y); return;
	case 57: put(b, "underwater=true;State=Flying"); add(b, ENT_KOOPA, x, y); return;
	case 58: put(b, "underwater=true;State=Shell"); add(b, ENT_KOOPA, x, y); return;
	case 59: add(b, ENT_BOBOMB, x, y); return;
	case 60: case 64: case 65: case 68: case 69: case 70: {
		static const struct { int type; EntityKind kind; const char *more; } flips[] = {
			{ 60, ENT_BULLY, "" }, { 64, ENT_BOO, "" }, { 65, ENT_BOO, ";scale=2" }, { 68, ENT_GOONIE, "" },
			{ 69, ENT_SKELETON, "" }, { 70, ENT_SKELETON, ";frame=run;runspeed=3" },
		};
		for (int i = 0; i < 6; i++)
			if (flips[i].type == t) {
				put(b, "_xscale=%d%s", flag(it, 3) ? -100 : 100, flips[i].more);
				add(b, flips[i].kind, x, y);
			}
		return;
	}
	case 61: put(b, "restart=true;scale=2;Direction=%d", flag(it, 3) ? -1 : 1); add(b, ENT_BIG_BULLY, x, y); return;
	case 62: add(b, ENT_CHEEP, x, y); return;
	case 63: put(b, "scale=2;chasespeed=0.7;idlespeed=3"); add(b, ENT_CHEEP, x, y); return;
	case 66: add(b, ENT_PENGUIN, x, y); return;
	case 67: put(b, "State=Flying;WalkDistance=0;walkspeed=0;movedirection=left"); add(b, ENT_PENGUIN, x, y); return;
	case 71: {
		const char *side = WORD(it, 3, "Both", "Left", "Right");
		put(b, "onlyleft=%s;onlyright=%s;lockedside=true", strcmp(side, "Right") ? "true" : "false", strcmp(side, "Left") ? "true" : "false");
		put(b, ";speed=%g;waittime=%g;offset=%g;frame=%s;chase=%s;eat=%s", num(it, 5), fmaxf(1, num(it, 6)), num(it, 7),
		    WORD(it, 8, "Black", "Red", "Gold", "Green", "Cyan", "Blue", "Purple", "White", "Brown"),
		    flag(it, 9) ? "true" : "false", flag(it, 9) ? "true" : "false");
		turned(add(b, ENT_BULLET_LAUNCHER, x, y), num(it, 4));
		return;
	}
	case 72: add(b, ENT_BUTTERFLY, x, y); return;
	case 73: {
		// SIGN_LITERAL: words to show, whatever they look like (signs.c)
		char words[LD_MAX_SIGN + 1];
		const char *f = ldField(&level, it, 3);
		ldUnescape(f, strlen(f), words, sizeof words);
		put(b, "%c%s", SIGN_LITERAL, words);
		add(b, ENT_SIGN, x, y);
		return;
	}
	case 74: put(b, "Tduration=%g", num(it, 3)); add(b, ENT_SWITCH, x, y); return;
	case 75: add(b, ENT_BOTTLE, x, y); return;
	case 76: add(b, ENT_WATER_BOTTLE, x, y); return;
	case 77: add(b, ENT_ONE_UP, x, y); return;
	case 78: case 79: case 80: case 81: {
		static const char *const caps[] = { "power=WingCap;look=pale;glow=FFFFFF/5/1", "power=Invisible;look=half",
		                                    "power=Metal;music=MetalCap;look=metal", "power=Invincible;glow=FFFF00/7/3" };
		put(b, "%s", caps[t - 78]);
		if (has(it, 3))
			put(b, ";time=%d", (int)fmaxf(0, num(it, 3)));
		add(b, ENT_RAINBOW_STAR, x, y);
		return;
	}
	// _root.PlayingLevelDesigner opens the Rocket and Turbo ones
	case 82: add(b, ENT_NOZZLE_BOX, x, y); return;
	case 83: put(b, "test"); add(b, ENT_ROCKET_BOX, x, y); return;
	case 84: put(b, "test"); add(b, ENT_TURBO_BOX, x, y); return;
	default: break;
	}
	const LdItemInfo *info = itemInfo(t, it->odd);
	if (info && (info->image >= 0 || info->mask))
		addDecor(s, it, info);
	else
		skipped++;
}

// the items' grounds, by the cells their boxes touch
static bool gridItems(Section *s)
{
	s->cw = s->room.width / CELL + 1;
	s->ch = s->room.height / CELL + 1;
	s->cells = malloc(s->cw * s->ch * sizeof(u16));
	int max = 0;
	for (int pass = 0; pass < 2; pass++) {
		if (pass) {
			if (!s->cells || !(s->nodes = malloc((max ? max : 1) * sizeof(Node))))
				return false;
			memset(s->cells, 0xFF, s->cw * s->ch * sizeof(u16));
		}
		for (int i = 0; i < s->decorCount; i++) {
			const Decor *d = &s->decor[i];
			if (!d->info->mask)
				continue;
			int x0 = (int)floorf((d->x0 + ORIGIN) / CELL), x1 = (int)floorf((d->x1 + ORIGIN) / CELL);
			int y0 = (int)floorf((d->y0 + ORIGIN) / CELL), y1 = (int)floorf((d->y1 + ORIGIN) / CELL);
			for (int cy = y0 < 0 ? 0 : y0; cy <= y1 && cy < s->ch; cy++)
				for (int cx = x0 < 0 ? 0 : x0; cx <= x1 && cx < s->cw; cx++) {
					if (!pass) {
						max += max < NO_NODE - 1;
						continue;
					}
					if (s->nodeCount >= max)
						return true;
					u16 *head = &s->cells[cy * s->cw + cx];
					s->nodes[s->nodeCount] = (Node){ (u16)i, *head };
					*head = (u16)s->nodeCount++;
				}
		}
	}
	return true;
}

static const RoomBackground *background(const char *id)
{
	if (!strcmp(id, ldLavaBackground.id))
		return &ldLavaBackground;
	for (int i = 0; i < room_count; i++)
		for (int k = 0; k < BG_COUNT; k++)
			if (rooms[i].backgrounds[k] && !strcmp(rooms[i].backgrounds[k]->id, id))
				return rooms[i].backgrounds[k];
	return NULL;
}

// the switch on LDCourseBG
static const char *const backgrounds[16][BG_COUNT] = {
	[1] = { [BG_BACK] = "GrassandHillsBG", [BG_FAR] = "CloudBackground" },
	[2] = { [BG_BACK] = "GrassandHillsBG", [BG_FAR] = "1-FarBG" },
	[3] = { [BG_FAR] = "SecretLevelBG" },
	[4] = { [BG_FAR] = "MovingCloudsBackground" },
	[5] = { [BG_BACK] = "3-BG", [BG_FAR] = "3-farBG" },
	[6] = { [BG_FAR] = "2-farBG" },
	[7] = { [BG_FAR] = "4-farBG" },
	[8] = { [BG_CLOSE] = "5-5CloseBG", [BG_MID] = "5-5MidBG", [BG_BACK] = "5-5BG", [BG_FAR] = "5-5FarBG" },
	[9] = { [BG_CLOSE] = "M1-1CloseBG", [BG_MID] = "M1-1MidBG", [BG_FAR] = "M1-Background" },
	[10] = { [BG_FAR] = "M1-Background" },
	// (the original asks for a "8-UpperInsideCloseBG" it doesn't have)
	[11] = { [BG_FAR] = "4-farBG", [BG_MID] = "8-UpperInsideMidBG" },
	[12] = { [BG_FAR] = "4-farBG", [BG_MID] = "LD-CastleLavaCloseBG" },
	[13] = { [BG_FAR] = "SpaceFarBG" },
	[14] = { [BG_FAR] = "4-farBG", [BG_CLOSE] = "8-InsideCloseBG", [BG_MID] = "8-InsideFarBG" },
	[15] = { NULL }, // "LD-Black": the stage is black
};

const RoomBackground *ldBackground(int n, int layer)
{
	const char *id = n >= 0 && n < 16 && layer >= 0 && layer < BG_COUNT ? backgrounds[n][layer] : NULL;
	return id ? background(id) : NULL;
}

// a way to the next section: past RightWarpX - 64, or LeftWarpX + 64
static void addSectionWay(Section *s, bool right)
{
	int to = right ? s->number : s->number - 1; // the cut between the two
	float x = right ? split[to] + 96 : split[to] - 96;
	int left = split[right ? to : to - 1] / 32;
	RoomWarp *w = &s->warps[s->room.warp_count++];
	int edge = right ? s->w * 32 - 64 : 64;
	size_t at = s->textUsed;
	s->textUsed += snprintf(s->text + at, s->textSize - at, "%s%d", LD_ROOM, right ? s->number + 1 : s->number - 1) + 1;
	*w = (RoomWarp){ .kind = WARP_ZONE, .x0 = (right ? edge : -400) + ORIGIN, .x1 = (right ? edge + 400 : edge) + ORIGIN,
	                 .y0 = -100000, .y1 = 100000, .room = (const char *)(uintptr_t)(at + 1),
	                 .out = right ? "righttransition" : "lefttransition", .in = right ? "righttransition2" : "lefttransition2",
	                 .camX = x - left * 32, .x = x - left * 32, .rel = REL_CAM_Y | REL_Y };
}

static bool build(Section *s, int number)
{
	freeSection(s);
	s->number = number;
	s->left = number ? split[number - 1] / 32 : 0;
	s->w = (number ? split[number] / 32 : level.w) - s->left;
	s->h = level.h;
	if (s->w < 1)
		return false;
	if (number)
		snprintf(s->id, sizeof s->id, LD_ROOM "%d", number);
	else
		strcpy(s->id, LD_ROOM);
	Room *r = &s->room;
	r->id = s->id;
	r->origin_x = r->origin_y = ORIGIN;
	r->width = s->w * 32 + 2 * ORIGIN;
	r->height = s->h * 32 + ORIGIN + BELOW;

	int wanted = 4 * MAX_CIRCLE;
	for (int i = 0; i < level.itemCount; i++)
		wanted += level.items[i].type == 8 ? MAX_CIRCLE : 1;
	for (int x = s->left; x < s->left + s->w; x++)
		for (int y = 0; y < s->h; y++)
			wanted += (ldTileOf(ldTile(&level, x, y))->flags & (LDT_BOX | LDT_CANNON)) != 0;
	int ways = 2;
	for (int i = 0; i < level.itemCount; i++)
		ways += level.items[i].type == 39 || level.items[i].type == 40;
	Builder b = { .s = s, .max = wanted < MAX_ENTITIES ? wanted : MAX_ENTITIES };
	s->entities = calloc(b.max, sizeof(RoomEntity));
	s->source = calloc(b.max, sizeof(u16));
	s->warps = calloc(ways, sizeof(RoomWarp));
	s->decor = calloc(level.itemCount ? level.itemCount : 1, sizeof(Decor));
	if (!s->entities || !s->source || !s->warps || !s->decor)
		return false;
	skipped = 0;

	// the ways to the sections beside, and the camera's edges with them
	bool more = number && number < splitCount - 1, less = number > 1;
	s->textSize = 4096;
	s->text = malloc(s->textSize);
	if (!s->text)
		return false;
	if (more)
		addSectionWay(s, true);
	if (less)
		addSectionWay(s, false);
	b.start = s->textUsed;
	s->camL = -16 + (less ? 96 : 0);
	s->camT = -16;
	s->camR = s->w * 32 - 48 - (more ? 64 : 0);
	s->camB = s->h * 32 - 48;
	s->fallY = s->h * 32 + 64;

	// LDAttachTile(): the tiles that are objects
	for (int x = 0; x < s->w; x++)
		for (int y = 0; y < s->h; y++) {
			int n = ldTile(&level, x + s->left, y);
			const LdTileInfo *t = ldTileOf(n);
			b.source = NO_NODE;
			if (t->flags & LDT_BOX) {
				static const char *const coins[] = { "none", "3coins", "5coins", "10coins", "30coins" };
				int look = n < 156 ? 1 : n < 161 ? 2 : n < 166 ? 3 : n < 171 ? 4 : n < 176 ? 5 : 6;
				put(&b, "%s;blocknum=%d", coins[(n - 1) % 5], look);
				add(&b, ENT_BOX, x * 32 - 16, y * 32);
			} else if (t->flags & LDT_CANNON) {
				put(&b, "cannonsetup=true;side=Both");
				add(&b, ENT_CANNON, x * 32 - 16, y * 32 - 16);
			}
		}
	// LDAttachItems(); a cut level only takes what is within 100 pixels of the section
	for (int i = 0; i < level.itemCount; i++) {
		const LdItem *it = &level.items[i];
		float x = it->x - s->left * 32;
		if (number && !(x > -100 && x < s->w * 32 + 100))
			continue;
		b.source = i;
		addItem(&b, it);
	}
	if (b.failed)
		return false;
	r->entity_count = b.count;
	// the texts stay where they are from here on
	for (int i = 0; i < b.count; i++)
		if (s->entities[i].text)
			s->entities[i].text = s->text + ((uintptr_t)s->entities[i].text - 1);
	for (int i = 0; i < (int)more + less; i++)
		s->warps[i].room = s->text + ((uintptr_t)s->warps[i].room - 1);
	r->entities = s->entities;
	r->warps = s->warps;
	if (level.background > 0 && level.background < 16)
		for (int k = 0; k < BG_COUNT; k++)
			if (backgrounds[level.background][k])
				r->backgrounds[k] = background(backgrounds[level.background][k]);
	return gridItems(s);
}

// the number of the section called that, -1 for none
static int numberOf(const char *id)
{
	if (!open || strncmp(id, LD_ROOM, sizeof LD_ROOM - 1))
		return -1;
	int number = atoi(id + sizeof LD_ROOM - 1);
	return (splitCount ? number < 1 || number >= splitCount : number != 0) ? -1 : number;
}

bool ldRoomThere(const char *id)
{
	return numberOf(id) >= 0;
}

const Room *ldRoomFind(const char *id)
{
	int number = numberOf(id);
	if (number < 0)
		return NULL;
	for (int i = 0; i < 2; i++)
		if (sections[i].room.id && sections[i].number == number)
			return &sections[i].room;
	// the one that isn't up
	Section *s = cur == &sections[0] ? &sections[1] : &sections[0];
	if (!build(s, number)) {
		freeSection(s);
		return NULL;
	}
	return &s->room;
}

bool ldIs(const Room *r)
{
	return r && open && (r == &sections[0].room || r == &sections[1].room);
}

static const Section *sectionOf(const Room *r)
{
	return ldIs(r) ? r == &sections[0].room ? &sections[0] : &sections[1] : NULL;
}

bool ldStart(const char **id, float *x, float *y, int *facing)
{
	if (!open)
		return false;
	// TestLevel(): (80, 80) without a start; the last one counts
	float sx = 80, sy = 80;
	startXspeed = startYspeed = 0;
	*facing = 1;
	for (int i = 0; i < level.itemCount; i++) {
		const LdItem *it = &level.items[i];
		if (it->type != 1 || it->odd)
			continue;
		sx = bounded(it->x);
		sy = bounded(it->y);
		startXspeed = fmaxf(-50, fminf(50, num(it, 3)));
		startYspeed = fmaxf(-50, fminf(50, num(it, 4)));
		*facing = strcmp(ldField(&level, it, 5), "Right") ? 1 : -1; // CharXscale 100 or -100
	}
	int number = 0;
	if (splitCount) {
		number = sectionAt(sx);
	}
	char name[24];
	snprintf(name, sizeof name, number ? "%s%d" : "%s", LD_ROOM, number);
	const Room *r = ldRoomFind(name);
	if (!r)
		return false;
	const Section *s = sectionOf(r);
	sx -= s->left * 32;
	if (number > 1)
		sx = fmaxf(sx, 96);
	if (number && number < splitCount - 1)
		sx = fminf(sx, s->w * 32 - 96);
	*id = r->id;
	*x = sx;
	*y = sy;
	return true;
}

void ldSong(int song, const char **intro, const char **repeat)
{
	// LDSongIntroArray, LDSongRepeatArray
	static const char *const songs[19][2] = {
		{ NULL, NULL },
		{ "princesspeachescastle_intro", "princesspeachescastle_repeat" },
		{ "bombomb_battlefield_intro", "bombomb_battlefield_repeat" },
		{ "secret_course_intro", "secret_course_repeat" },
		{ "supermariogalaxypurplecoin_intro", "supermariogalaxypurplecoin_repeat" },
		{ "rainbow_ride_intro", "rainbow_ride_repeat" },
		{ "boos_mansion_intro", "boos_mansion_repeat" },
		{ "hazymazecave_intro", "hazymazecave_rock" },
		{ "snowmans_land_intro", "snowmans_land_repeat" },
		{ "melty_molten_galaxy_intro", "melty_molten_galaxy_repeat" },
		{ "gritzy_desert_intro", "gritzy_desert_repeat" },
		{ "bowsertrapintro", "bowsertraprepeat" },
		{ "boss_music_64_intro", "boss_music_64_repeat" },
		{ NULL, "boss_music" }, // the same song as its own intro
		{ "buoybasegalaxy_dry_intro", "buoybasegalaxy_dry_repeat" },
		{ "airship_theme_intro", "airship_theme_repeat" },
		{ "super_mario_galaxy_bowser_battle_2_intro", "super_mario_galaxy_bowser_battle_2_repeat" },
		{ "super_mario_galaxy_bowser_battle_intro", "super_mario_galaxy_bowser_battle_repeat" },
		{ NULL, "insidethecastlewalls" },
	};
	static char paths[2][80];
	int n = song > 0 && song < 19 ? song : 0;
	for (int k = 0; k < 2; k++)
		if (songs[n][k])
			snprintf(paths[k], sizeof paths[k], "romfs:/music/%s.ogg", songs[n][k]);
	*intro = songs[n][0] ? paths[0] : NULL;
	*repeat = songs[n][1] ? paths[1] : NULL;
}

void ldSongs(const char **intro, const char **repeat)
{
	ldSong(open ? level.music : 0, intro, repeat);
}

bool ldEnter(const Room *r)
{
	cur = sectionOf(r);
	if (!cur) {
		ldClose();
		return true;
	}
	ticks = 0;
	bool ok = true;
	bool uses[LD_TILE_SHEETS] = { false }; // by the whole level: they stay from section to section
	for (int i = 0; i < level.w * level.h; i++) {
		const LdTileInfo *t = ldTileOf(level.tiles[i]);
		if (t->sheet >= 0)
			uses[t->sheet] = true;
	}
	for (int k = 0; k < LD_TILE_SHEETS; k++) {
		if (uses[k] && !tileSheets[k]) {
			char path[40];
			snprintf(path, sizeof path, "romfs:/gfx/ldtiles%d.t3x", k);
			tileSheets[k] = C2D_SpriteSheetLoad(path);
		}
		ok &= !uses[k] || tileSheets[k];
	}
	if (cur->decorCount && !itemSheet)
		itemSheet = C2D_SpriteSheetLoad("romfs:/gfx/lditems.t3x");
	for (int i = 0; i < cur->decorCount && !oddSheet; i++)
		if (cur->decor[i].info->flags & LDI_ODD)
			oddSheet = C2D_SpriteSheetLoad("romfs:/gfx/ldodd.t3x");
	return ok && (!cur->decorCount || itemSheet);
}

bool ldOn(void)
{
	return cur != NULL;
}

// ---- collision ---------------------------------------------------------------

// the tile under a point and the pixel in it
static int tileAt(float x, float y, int *px, int *py, size_t *bit)
{
	int ix = (int)floorf(x) + 32, iy = (int)floorf(y) + 32;
	if (!cur || ix < 0 || iy < 0 || ix >= cur->w * 32 || iy >= cur->h * 32)
		return LD_EMPTY_TILE;
	*px = ix & 31;
	*py = iy & 31;
	int tx = ix / 32 + cur->left, ty = iy / 32;
	*bit = (size_t)tx * level.h + ty;
	return level.tiles[*bit];
}

static bool decorHit(float x, float y, bool semi)
{
	if (!cur->cells)
		return false;
	int cx = (int)floorf((x + ORIGIN) / CELL), cy = (int)floorf((y + ORIGIN) / CELL);
	if (cx < 0 || cy < 0 || cx >= cur->cw || cy >= cur->ch)
		return false;
	for (u16 n = cur->cells[cy * cur->cw + cx]; n != NO_NODE; n = cur->nodes[n].next) {
		const Decor *d = &cur->decor[cur->nodes[n].decor];
		if (((d->info->flags & LDI_SEMI) != 0) != semi || x < d->x0 || x > d->x1 || y < d->y0 || y > d->y1)
			continue;
		const ShapeMask *m = d->info->mask;
		float dx = x - d->x, dy = y - d->y;
		int px = (int)floorf((d->cs * dx + d->sn * dy) * d->xs) - m->x, py = (int)floorf(-d->sn * dx + d->cs * dy) - m->y;
		if (px >= 0 && py >= 0 && px < m->w && py < m->h && m->bits[py * ((m->w + 7) / 8) + (px >> 3)] & (0x80 >> (px & 7)))
			return true;
	}
	return false;
}

bool ldSolid(float x, float y, bool passInvisible)
{
	if (!cur)
		return false;
	// the walls around the level ("Platforms": top, left, right)
	float W = cur->w * 32, H = cur->h * 32;
	if ((x >= -32 && x < W && y >= -50 && y < -32) || (y >= -32 && y < H + 64 && ((x >= -50 && x < -32) || (x >= W - 32 && x < W + 28))))
		return true;
	int px, py;
	size_t bit;
	int n = tileAt(x, y, &px, &py, &bit);
	if (n != LD_EMPTY_TILE) {
		int f = ldTileOf(n)->flags;
		if (f & LDT_BOX) {
			// OrangeBlockPL: 31 to 4 above the box's point, the square's bottom
			if (py >= 1 && py < 28 && boxOn[bit >> 3] & 1 << (bit & 7))
				return true;
		} else if (!(f & LDT_INVIS && passInvisible) && !(f & LDT_SWITCH && orangeCount <= 0) && ldTileHit(n, px, py, 0)) {
			return true;
		}
	}
	return decorHit(x, y, false);
}

bool ldSemi(float x, float y)
{
	int px, py;
	size_t bit;
	if (!cur)
		return false;
	int n = tileAt(x, y, &px, &py, &bit);
	return (n != LD_EMPTY_TILE && ldTileHit(n, px, py, 1)) || decorHit(x, y, true);
}

static bool tileFlag(float x, float y, int flag)
{
	int px, py;
	size_t bit;
	int n = tileAt(x, y, &px, &py, &bit);
	return n != LD_EMPTY_TILE && ldTileOf(n)->flags & flag;
}

bool ldIce(float x, float y)
{
	return tileFlag(x, y, LDT_ICE);
}

bool ldLava(float x, float y)
{
	return tileFlag(x, y, LDT_LAVA);
}

bool ldInvisible(float x, float y)
{
	return tileFlag(x, y, LDT_INVIS);
}

void ldSetBox(float x, float y, bool on)
{
	int px, py;
	size_t bit;
	if (!(ldTileOf(tileAt(x, y - 16, &px, &py, &bit))->flags & LDT_BOX))
		return;
	if (on)
		boxOn[bit >> 3] |= 1 << (bit & 7);
	else
		boxOn[bit >> 3] &= ~(1 << (bit & 7));
}

bool ldCamEdge(float x, float y)
{
	if (!cur)
		return false;
	x -= ORIGIN;
	y -= ORIGIN;
	return x < cur->camL || y < cur->camT || x >= cur->camR || y >= cur->camB;
}

bool ldFall(float x, float y)
{
	return cur && y - ORIGIN >= cur->fallY;
}

void ldBackgroundShift(float *x, float *y)
{
	*x = cur ? cur->w * 16 : 0;
	*y = cur ? cur->h * (3 / 4.0f) * 32 : 0;
}

// ---- what was taken, the switch, the water -------------------------------------

// an item is the same one in every section it shows up in; a tile's objects
// (boxes, cannons) keep nothing
static bool takenBit(const Room *r, int entity, size_t *bit)
{
	const Section *s = sectionOf(r);
	if (!s || entity < 0 || entity >= s->room.entity_count || s->source[entity] >= level.itemCount)
		return false;
	*bit = s->source[entity];
	return true;
}

bool ldTaken(const Room *r, int entity)
{
	size_t bit;
	return takenBit(r, entity, &bit) && taken[bit >> 3] & 1 << (bit & 7);
}

void ldTake(const Room *r, int entity)
{
	size_t bit;
	if (takenBit(r, entity, &bit))
		taken[bit >> 3] |= 1 << (bit & 7);
}

bool ldShineShows(void)
{
	return (game.redCoins && game.redCoins >= redCoins) || (game.silverStars && game.silverStars >= silverStars);
}

const void *ldWaters(const char *id, int *count)
{
	for (int i = 0; i < 2; i++)
		if (open && sections[i].room.id && !strcmp(sections[i].id, id)) {
			*count = sections[i].waterCount;
			return sections[i].waters;
		}
	return NULL;
}

void ldSwitchOn(float seconds)
{
	sfxPlay(SFX_TICK);
	orangeCount = 32 * seconds;
}

bool ldSwitchRunning(void)
{
	return orangeCount > 0;
}

void ldUpdate(Mario *m)
{
	if (!cur)
		return;
	if (++ticks == 6) {
		m->xspeed = startXspeed;
		m->yspeed = startYspeed;
		startXspeed = startYspeed = 0; // the next section's: PlayLevelDesignerLevel(newX, newY, 0, 0)
	}
	if (game.paused || orangeCount <= 0)
		return;
	// Math.round(count) % (32 * Math.round(count / 32)) == 0: on each whole second
	int c = (int)roundf(orangeCount), by = 32 * (int)roundf(orangeCount / 32);
	if (by && c % by == 0)
		sfxPlay(SFX_TICK);
	orangeCount--;
}

// ---- drawing -------------------------------------------------------------------

// "LDSwitchControlledBlock": shown while the switch runs, blinking near the end
static bool switchShown(void)
{
	if (orangeCount <= 0)
		return false;
	int by = (int)roundf(orangeCount / 16);
	return orangeCount > 32 * 60 || (by && (int)roundf(orangeCount / by) % 2 == 0);
}

static void drawDecor(int layer, float camX, float camY, int viewW, int viewH)
{
	if (!itemSheet)
		return;
	for (int i = 0; i < cur->decorCount; i++) {
		const Decor *d = &cur->decor[i];
		const LdItemInfo *t = d->info;
		C2D_SpriteSheet sheet = t->flags & LDI_ODD ? oddSheet : itemSheet;
		if (!sheet || t->layer != layer || t->image < 0 || d->x1 < camX || d->x0 > camX + viewW || d->y1 < camY || d->y0 > camY + viewH)
			continue;
		float w = t->w * d->xs;
		C2D_DrawParams p = { { floorf(d->x - camX), floorf(d->y - camY), w, t->h },
		                     { d->xs < 0 ? t->x + t->w : -t->x, -t->y }, 0.5f, atan2f(d->sn, d->cs) };
		C2D_DrawImage(C2D_SpriteSheetGetImage(sheet, t->image), &p, NULL);
	}
}

void ldDraw(int layer, int camX, int camY, int viewW, int viewH)
{
	if (!cur)
		return;
	const int cx = camX - ORIGIN, cy = camY - ORIGIN;
	if (layer == LAYER_FRONT)
		drawDecor(LDI_FRONT_BACK, cx, cy, viewW, viewH);
	// the pictures go a few pixels past their squares
	int x0 = (cx + 32 - 8) / 32 - 1, x1 = (cx + viewW + 32 + 8) / 32 + 1;
	int y0 = (cy + 32 - 8) / 32 - 1, y1 = (cy + viewH + 32 + 8) / 32 + 1;
	x0 = x0 < 0 ? 0 : x0;
	y0 = y0 < 0 ? 0 : y0;
	for (int x = x0; x <= x1 && x < cur->w; x++)
		for (int y = y0; y <= y1 && y < cur->h; y++) {
			int n = ldTile(&level, x + cur->left, y);
			if (n == LD_EMPTY_TILE)
				continue;
			const LdTileInfo *t = ldTileOf(n);
			if (t->flags & LDT_BOX || t->sheet < 0 || !tileSheets[t->sheet] || ((t->flags & LDT_BACK) != 0) != (layer == LAYER_BACK) ||
			    (t->flags & LDT_SWITCH && !switchShown()))
				continue;
			C2D_DrawImageAt(C2D_SpriteSheetGetImage(tileSheets[t->sheet], t->image), x * 32 - 16 + t->x - cx, y * 32 - 16 + t->y - cy, 0.5f, NULL, 1, 1);
		}
	drawDecor(layer == LAYER_FRONT ? LDI_FRONT : LDI_BACK, cx, cy, viewW, viewH);
}
