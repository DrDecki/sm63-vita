// The Level Designer (ldeditor.h): what is on its two screens and what the stylus
// does. The level itself, its undo and its code are ldedit.c's.

#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lang.h"
#include "ldedit.h"
#include "ldeditor.h"
#include "lditems.h"
#include "ldlevel.h"
#include "ldmenu.h"
#include "ldstore.h"
#include "ldtiles.h"
#include "ldui_sprites.h"
#include "music.h"
#include "sfx.h"

#ifdef SM63_VITA
#include <port.h>
#define WINDOW_X 52
#define W (320 + 2 * WINDOW_X)
#define RECENTS 10
#else
#define WINDOW_X 0
#define W 320 // the bottom screen
#define RECENTS 7
#endif
#define H 240
#define TOP_W 400
#define Z 0.5f         // both screens show the level at half its size
#define BAR_H 41       // the elements, above the grid
#define LOW_Y 201      // the buttons, under it
#define LEFT_W 38      // the tools
#define SNAP 8         // items are put on a grid of 8 pixels
#define MOVE_MIN 6     // pixels of the stylus before an item follows it
#define SEEN 512       // items drawn at once
#define BG_TILES 64
#define SAY_FRAMES 150
#define HOLD_FRAMES 24 // before a + or a - held goes on by itself

typedef enum { T_PUT, T_SELECT, T_ERASE } Tool;
typedef enum { WIN_NONE, WIN_PALETTE, WIN_SETTINGS, WIN_ITEM, WIN_LEAVE } Window;
typedef struct {
	bool item;
	short n;
} Element;

static C2D_SpriteSheet tileSheets[LD_TILE_SHEETS], itemSheet, oddSheet, iconSheet, uiSheet;
static C2D_TextBuf textBuf;
static C2D_SpriteSheet bgSheets[BG_COUNT][BG_TILES];
static const RoomBackground *bg[BG_COUNT];
static int bgOf = -1;
static const LdItemInfo *infos[LDI_TYPES];

static int slot, coins;
static int camX, camY; // the level's pixel in the bottom screen's top-left corner
static Tool tool;
static Window win;
static Element recent[RECENTS], element;
static int item = -1;             // the one selected
static char message[128];
static int messageTime;

// the stylus
static bool was;                  // on the screen the frame before
static int px, py, startX, startY; // where it was, and where it came down
static enum { D_NONE, D_TILES, D_ERASE_TILES, D_ERASE_ITEMS, D_ITEM, D_SCROLL, D_BUTTON } drag;
static bool moved, wasSelected;
static int grabX, grabY;          // from the stylus to the item's origin
static int heldTime;              // of a + or a -
static bool placing;              // the next touch is where a door or a pipe leads

// the palette
static int kind;                  // 0: tiles, 1 to 3: the original's tabs of items
static int set, setTop, page;
static int rowTop;                // first row shown of a window's list

static const char *const setNames[12] = { "Jungle", "Breakable blocks", "Blue bricks", "Red bricks", "Grass", "Cave",
	                                  "Snow", "Snow ledge", "Volcano", "Sand", "Evil bricks", "Grey bricks" };
// the Star Coins a set of tiles takes ("LDSB Tab Clips": the most of any file)
static const unsigned char setCoins[12] = { 0, 0, 0, 0, 10, 13, 21, 21, 25, 28, 38, 43 };
static const unsigned char kindCount[4] = { 0, 43, 34, 45 }; // _root.ItemCountArray
static const char *const kindNames[4] = { "Tiles", "Items", "Enemies and objects", "Scenery" };

// "LDW - Info Background", "LDW - Info Music"
static const char *const backNames[16] = { "None", "Hills and Clouds", "Hills and Ocean", "Secret Course", "Sky", "Underground", "Snow",
	"Fire Field", "Volcano", "Desert and Hills", "Desert", "Fire Castle", "Fire Castle (Outside)", "Space", "Bowser's Castle", "Black" };
static const char *const songNames[19] = { "None", "Mushroom Kingdom", "Bob-Omb Battlefield", "Secret Course #1", "Secret Course #2",
	"Rainbow Ride", "Boo's Mansion", "Hazy Maze Cave", "Snowman's Land", "Lethal Lava Land", "Shifting Sand Land", "Bowser's Castle",
	"Boss Fight 1", "Boss Fight 2", "Floater Land", "Airship", "Bowser Battle 2", "Bowser Battle 1", "Inside the Castle Walls" };

// ---- an item's settings: the fields its window shows ------------------------------

enum { K_NUM, K_WORD, K_TEXT, K_PLACE };
typedef struct {
	const char *label;
	unsigned char field, kind;
	float step, lo, hi;       // K_NUM; lo > hi: no number under 0 but "none"
	const char *values, *names; // K_WORD, cut at '|'
} Setting;

#define NUMBER(label, field, step, lo, hi) { label, field, K_NUM, step, lo, hi, NULL, NULL }
#define WORDS(label, field, values, names) { label, field, K_WORD, 0, 0, 0, values, names }
#define MOVING \
	NUMBER("Speed, sideways", 3, 0.5f, -50, 50), NUMBER("Speed, up and down", 4, 0.5f, -50, 50), \
	NUMBER("Distance, sideways", 5, 10, 0, 9999), NUMBER("Distance, up and down", 6, 10, 0, 9999), \
	NUMBER("Start, sideways", 7, 10, -9999, 9999), NUMBER("Start, up and down", 8, 10, -9999, 9999), \
	WORDS("First goes", 9, "Right|Left", "Right|Left"), WORDS("First goes", 10, "Up|Down", "Up|Down"), \
	NUMBER("Acceleration", 11, 0.1f, 0, 50)

static const Setting sStart[] = { WORDS("Facing", 5, "Right|Left", "Right|Left"), NUMBER("Speed, sideways", 3, 1, -50, 50),
	                          NUMBER("Speed, up and down", 4, 1, -50, 50) };
static const Setting sMoving[] = { MOVING, NUMBER("Size", 12, 0.1f, 0.1f, 10), WORDS("Vanishes when touched", 13, "0|1", "No|Yes"),
	                           NUMBER("Vanishes after", 14, 5, 0, 9999) };
static const Setting sCircle[] = { NUMBER("Speed", 3, 0.5f, -50, 50), NUMBER("Platforms", 4, 1, 1, 32), NUMBER("Distance", 5, 10, 0, 9999),
	                           NUMBER("Angle", 6, 15, -360, 360), NUMBER("Size", 7, 0.1f, 0.1f, 10) };
static const Setting sBlock[] = { MOVING, NUMBER("Size (%)", 12, 5, 5, 1000), NUMBER("Look", 13, 1, 1, 23),
	                          WORDS("Turns", 14, "Left|Right", "Left|Right"), NUMBER("Turning speed", 15, 0.5f, 0, 90),
	                          NUMBER("Wait between turns", 16, 4, 1, 0) };
static const Setting sFlip[] = { NUMBER("Speed", 3, 0.5f, -50, 50), NUMBER("Angle", 4, 15, -360, 360) };
static const Setting sSling[] = { NUMBER("Power", 3, 1, 0, 100), NUMBER("Angle", 4, 15, -360, 360) };
static const Setting sWater[] = { NUMBER("Width", 4, 32, 10, 32000), NUMBER("Height", 5, 32, 0, 32000), NUMBER("Angle", 3, 15, -360, 360) };
static const Setting sDoor[] = { { "Leads to", 3, K_PLACE }, NUMBER("Look", 5, 1, 1, 8) };
static const Setting sPipe[] = { { "Leads to", 3, K_PLACE } };
static const Setting sThwomp[] = { NUMBER("First wait", 3, 5, 0, 9999), NUMBER("Wait at the top", 4, 1, 0, 9999),
	                           NUMBER("Wait on the ground", 5, 1, 0, 9999), NUMBER("Falling speed", 6, 1, 0, 60),
	                           NUMBER("Acceleration", 7, 0.5f, 0, 60), NUMBER("Sees Mario from", 10, 10, 0, 9999),
	                           WORDS("Waits for Mario", 11, "0|1", "No|Yes") };
static const Setting sBullet[] = { WORDS("Shoots", 3, "Both|Left|Right", "Both sides|Left|Right"),
	                           WORDS("Colour", 8, "Black|Red|Gold|Green|Cyan|Blue|Purple|White|Brown",
	                                 "Black|Red|Gold|Green|Cyan|Blue|Purple|White|Brown"),
	                           WORDS("Chases Mario", 9, "0|1", "No|Yes"), NUMBER("Speed", 5, 0.5f, 0, 50),
	                           NUMBER("Wait", 6, 10, 1, 9999), NUMBER("First wait", 7, 10, 0, 9999), NUMBER("Angle", 4, 15, -360, 360) };
static const Setting sSign[] = { { "Text", 3, K_TEXT } };
static const Setting sTime[] = { NUMBER("Seconds", 3, 1, 1, 999) };
static const Setting sTurns[] = { WORDS("Mirrored", 3, "1|0", "No|Yes"), NUMBER("Angle", 4, 15, -360, 360) };
static const Setting sFlips[] = { WORDS("Mirrored", 3, "0|1", "No|Yes") };

static const Setting *settingsOf(const LdeItem *it, int *n)
{
#define SET(s) return *n = sizeof s / sizeof *s, s
	*n = 0;
	switch (*it->odd ? 0 : it->type) {
	case 0: break; // oddly written: nothing but a picture
	case 1: SET(sStart);
	case 7: SET(sMoving);
	case 8: SET(sCircle);
	case 9: SET(sBlock);
	case 18: case 19: SET(sFlip);
	case 37: SET(sSling);
	case 38: SET(sWater);
	case 39: SET(sDoor);
	case 40: SET(sPipe);
	case 44: SET(sThwomp);
	case 71: SET(sBullet);
	case 73: SET(sSign);
	case 74: case 78: case 79: case 80: case 81: SET(sTime);
	default: break;
	}
	if (it->type == 43)
		return NULL;
	if (ldeTurns(it->type))
		SET(sTurns);
	if (ldeFlips(it->type) && !*it->odd)
		SET(sFlips);
	return NULL;
#undef SET
}

// ---- small things ------------------------------------------------------------------

static u32 grey(int v)
{
	return C2D_Color32(v, v, v, 255);
}
#define BLUE C2D_Color32(20, 20, 230, 255)
#define INK grey(0x20)

static void rect(float x, float y, float w, float h, u32 c)
{
	C2D_DrawRectSolid(x, y, 0.5f, w, h, c);
}

static void frame(float x, float y, float w, float h, float t, u32 c)
{
	rect(x, y, w, t, c);
	rect(x, y + h - t, w, t, c);
	rect(x, y + t, t, h - 2 * t, c);
	rect(x + w - t, y + t, t, h - 2 * t, c);
}

// align: 0 left, 1 middle, 2 right; no wider than maxW
static void text(const char *s, float x, float y, float scale, u32 color, int align, float maxW)
{
	C2D_Text t;
	float w, h, sx = scale;
	C2D_TextParse(&t, textBuf, s);
	C2D_TextOptimize(&t);
	C2D_TextGetDimensions(&t, scale, scale, &w, &h);
	if (w > maxW) {
		sx *= maxW / w;
		w = maxW;
	}
	C2D_DrawText(&t, C2D_WithColor, x - w * align / 2, y, 0.5f, sx, scale, color);
}

// the designer's windows and grey boxes, as in ldmenu.c
static void paper(float x, float y, float w, float h)
{
	rect(x - 1, y - 1, w + 2, h + 2, grey(0));
	C2D_DrawRectangle(x, y, 0.5f, w, h, C2D_Color32(214, 201, 166, 255), C2D_Color32(230, 223, 203, 255),
	                  C2D_Color32(240, 236, 224, 255), C2D_Color32(228, 215, 203, 255));
}

typedef struct {
	short x, y, w, h;
} Box;

static bool in(const Box *b, int x, int y)
{
	return x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h;
}

static void button(const char *s, Box b, bool on)
{
	rect(b.x, b.y, b.w, b.h, grey(0x26));
	if (on)
		C2D_DrawRectangle(b.x + 1, b.y + 1, 0.5f, b.w - 2, b.h - 2, grey(0x55), grey(0x66), grey(0x66), grey(0x77));
	else
		rect(b.x + 1, b.y + 1, b.w - 2, b.h - 2, grey(0xA8));
	float k = b.h < 24 ? 0.44f : 0.5f;
	text(s, b.x + b.w / 2.0f, b.y + b.h / 2.0f - 15 * k, k, on ? grey(255) : grey(0xD8), 1, b.w - 6);
}

static void ui(int id, float x, float y)
{
	if (uiSheet)
		C2D_DrawImageAt(C2D_SpriteSheetGetImage(uiSheet, id), x, y, 0.5f, NULL, 1, 1);
}

// a picture in a square
static void fit(C2D_Image im, float x, float y, float size)
{
	float w = im.subtex->width, h = im.subtex->height, k = size / fmaxf(w, h);
	C2D_DrawImageAt(im, x + (size - w * k) / 2, y + (size - h * k) / 2, 0.5f, NULL, k, k);
}

static void drawElement(Element e, float x, float y, float size)
{
	rect(x, y, size, size, grey(0x8A));
	if (e.item) {
		if (iconSheet && e.n < LDI_TYPES && ldIcons[e.n] >= 0)
			fit(C2D_SpriteSheetGetImage(iconSheet, ldIcons[e.n]), x, y, size);
		return;
	}
	const LdTileInfo *t = ldTileOf(e.n);
	if (t->sheet >= 0 && tileSheets[t->sheet])
		fit(C2D_SpriteSheetGetImage(tileSheets[t->sheet], t->image), x, y, size);
}

void ldeditorSay(const char *s)
{
	snprintf(message, sizeof message, "%s", tr(s));
	messageTime = *s ? SAY_FRAMES : 0;
}

static int floorDiv(int a, int b)
{
	return a >= 0 ? a / b : -((b - 1 - a) / b);
}

// the tile under a pixel of the level: tile 0 ends at pixel 0 (LDAttachTile)
static int tileAt(int v)
{
	return floorDiv(v, 32) + 1;
}

static int levelX(int x)
{
	return camX + x * 2;
}

static int levelY(int y)
{
	return camY + y * 2;
}

static void clampCam(void)
{
	const LdeLevel *l = ldeLevel();
	// every tile can be brought out from under the bars
	int x0 = -32 - (LEFT_W + 4) * 2, x1 = (l->w - 1) * 32 - W * 2 + 16;
	int y0 = -32 - (BAR_H + 4) * 2, y1 = (l->h - 1) * 32 - LOW_Y * 2 + 16;
	camX = camX > x1 ? x1 : camX;
	camX = camX < x0 ? x0 : camX;
	camY = camY > y1 ? y1 : camY;
	camY = camY < y0 ? y0 : camY;
	camX &= ~1;
	camY &= ~1;
}

// what the less plain items do, said when one is picked
static const char *hintOf(int type)
{
	switch (type) {
	case 3: return "The Shine Sprite comes once every Red Coin is taken.";
	case 5: return "The Shine Sprite comes once every Silver Star is taken.";
	case 38: return "Water: its settings make it wider and deeper.";
	case 39: return "Door: touch it twice with the arrow to choose where it leads.";
	case 40: return "Pipe: touch it twice with the arrow to choose where it leads.";
	case 41: case 42: return "Only a picture: the other pipe, with settings, leads somewhere.";
	case 43: return "Cut: the level goes on in a new part from here.";
	case 74: return "Switch: the switch blocks are there while its time runs.";
	default: return "";
	}
}

static bool setOpen(int s)
{
	return coins >= setCoins[s];
}

static void useElement(Element e)
{
	element = e;
	tool = T_PUT;
	item = -1;
	int at = RECENTS - 1;
	for (int i = 0; i < RECENTS; i++)
		if (recent[i].item == e.item && recent[i].n == e.n)
			return; // it stays where it is
	memmove(recent + 1, recent, at * sizeof *recent);
	recent[0] = e;
}

static float field(int i, int f)
{
	char s[32];
	ldeGet(i, f, s, sizeof s);
	float v = strtof(s, NULL);
	return v > -100000 && v < 100000 ? v : 0;
}

static void playSong(void)
{
	const char *intro, *repeat;
	ldSong(ldeLevel()->music, &intro, &repeat);
	if (repeat)
		musicPlay(intro, repeat);
	else
		musicStop();
}

// ---- opening ----------------------------------------------------------------------

static void freeBackgrounds(void)
{
	for (int k = 0; k < BG_COUNT; k++)
		for (int i = 0; i < BG_TILES; i++) {
			if (bgSheets[k][i])
				C2D_SpriteSheetFree(bgSheets[k][i]);
			bgSheets[k][i] = NULL;
		}
	bgOf = -1;
}

static void drop(C2D_SpriteSheet *s)
{
	if (*s)
		C2D_SpriteSheetFree(*s);
	*s = NULL;
}

void ldeditorSleep(void)
{
	freeBackgrounds();
	for (int k = 0; k < LD_TILE_SHEETS; k++)
		drop(&tileSheets[k]);
	drop(&itemSheet);
	drop(&oddSheet);
	drop(&iconSheet);
	drop(&uiSheet);
	if (textBuf)
		C2D_TextBufDelete(textBuf);
	textBuf = NULL;
}

bool ldeditorWake(void)
{
	ldeditorSleep();
	bool ok = true;
	for (int k = 0; k < LD_TILE_SHEETS; k++) {
		char path[40];
		snprintf(path, sizeof path, "romfs:/gfx/ldtiles%d.t3x", k);
		tileSheets[k] = C2D_SpriteSheetLoad(path);
		ok &= tileSheets[k] != NULL;
	}
	itemSheet = C2D_SpriteSheetLoad("romfs:/gfx/lditems.t3x");
	oddSheet = C2D_SpriteSheetLoad("romfs:/gfx/ldodd.t3x");
	iconSheet = C2D_SpriteSheetLoad("romfs:/gfx/ldicons.t3x");
	uiSheet = C2D_SpriteSheetLoad("romfs:/gfx/ldui.t3x");
	textBuf = C2D_TextBufNew(2048);
	was = true; // a touch from the screen before does nothing
	drag = D_NONE;
	placing = false;
	win = WIN_NONE;
	messageTime = 0;
	if (ldeLevel())
		playSong();
	return ok && itemSheet && oddSheet && iconSheet && uiSheet && textBuf && ldeLevel();
}

bool ldeditorOpen(int s, const char *code, size_t len, int starCoins)
{
	static const Element first[RECENTS] = { { false, 101 }, { false, 103 }, { false, 151 }, { false, 171 }, { true, 51 }, { true, 2 }, { true, 6 },
#ifdef SM63_VITA
		                                { true, 3 }, { true, 39 }, { true, 40 },
#endif
	};
	slot = s;
	coins = starCoins;
	if (code ? ldeLoad(code, len) != LD_OK : !ldeNew())
		return false;
	memset(infos, 0, sizeof infos);
	for (int i = 0; i < ldOddInfoCount; i++)
		if (ldOddInfo[i].type < LDI_TYPES)
			infos[ldOddInfo[i].type] = &ldOddInfo[i];
	for (int i = 0; i < ldItemInfoCount; i++)
		if (ldItemInfo[i].type < LDI_TYPES && ldItemInfo[i].image >= 0)
			infos[ldItemInfo[i].type] = &ldItemInfo[i];
	memcpy(recent, first, sizeof recent);
	element = recent[0];
	tool = T_PUT;
	item = -1;
	kind = set = setTop = page = 0;
	// Mario's start in the middle
	const LdeLevel *l = ldeLevel();
	camX = camY = 0;
	for (int i = 0; i < l->itemCount; i++)
		if (l->items[i].type == 1 && !*l->items[i].odd) {
			camX = l->items[i].x - W;
			camY = l->items[i].y - H;
			break;
		}
	clampCam();
	if (ldeditorWake())
		return true;
	ldeditorClose();
	return false;
}

void ldeditorClose(void)
{
	ldeditorSleep();
	ldeClose();
}

char *ldeditorCode(size_t *len)
{
	return ldeCode(len);
}

int ldeditorSlot(void)
{
	return slot;
}

static bool save(void)
{
	size_t len = 0;
	char *s = ldeCode(&len);
	int r = !s ? -2 : slot < 0 ? ldStoreAdd(s, len) : ldStoreReplace(slot, s, len) ? slot : -2;
	free(s);
	if (r < 0) {
		ldeditorSay(r == -1 ? "The list is full: delete a level first." : "The level could not be saved on the SD card.");
		return false;
	}
	slot = r;
	ldeSaved();
	sfxPlay(SFX_ONE_UP);
	ldeditorSay("Level saved!");
	return true;
}

// ---- items on the screen -----------------------------------------------------------

typedef struct {
	const LdItemInfo *info;
	float xs, ys, angle;
	bool big;             // drawn as a surface (water, a cut)
	int x0, y0, x1, y1;   // its box in the level
} Look;

static Look lookOf(int i)
{
	const LdeItem *it = &ldeLevel()->items[i];
	Look k = { .info = it->type > 0 && it->type < LDI_TYPES ? infos[it->type] : NULL, .xs = 1, .ys = 1 };
	if (*it->odd) {
		for (int j = 0; j < ldOddInfoCount; j++)
			if (ldOddInfo[j].type == it->type)
				k.info = &ldOddInfo[j];
	} else if (it->type == 38) {
		k = (Look){ NULL, 1, 1, 0, true, it->x, it->y - 16, it->x + (int)fmaxf(16, field(i, 4)), it->y - 16 + (int)fmaxf(16, field(i, 5)) };
		return k;
	} else if (it->type == 43) {
		k = (Look){ NULL, 1, 1, 0, true, it->x - 48, -32, it->x + 48, (ldeLevel()->h - 1) * 32 };
		return k;
	} else if (it->type == 18 || it->type == 19 || it->type == 37 || it->type == 71) {
		k.angle = field(i, 4) * (float)M_PI / 180;
	} else if (it->type >= 7 && it->type <= 9) { // their size
		k.xs = k.ys = fmaxf(0.1f, fminf(10, field(i, it->type == 8 ? 7 : 12) / (it->type == 9 ? 100 : 1)));
	} else if (it->type == 1) {
		char s[8];
		ldeGet(i, 5, s, sizeof s);
		k.xs = strcmp(s, "Left") ? 1 : -1;
	} else if (ldeTurns(it->type)) {
		k.xs = field(i, 3) != 0 ? 1 : -1;
		k.angle = field(i, 4) * (float)M_PI / 180;
	} else if (ldeFlips(it->type)) {
		k.xs = field(i, 3) != 0 ? -1 : 1;
	}
	float x0 = -16, y0 = -16, x1 = 16, y1 = 16; // no picture: its icon
	if (k.info && k.info->image >= 0) {
		x0 = k.info->x;
		y0 = k.info->y;
		x1 = x0 + k.info->w;
		y1 = y0 + k.info->h;
		if (it->type == 5 || it->type == 77) { // without the light around it
			x0 = y0 = -16;
			x1 = y1 = 16;
		}
	} else {
		k.info = NULL;
	}
	float c = cosf(k.angle), s = sinf(k.angle), l = 1e6f, t = 1e6f, r = -1e6f, b = -1e6f;
	for (int j = 0; j < 4; j++) {
		float x = (j & 1 ? x1 : x0) * k.xs, y = (j & 2 ? y1 : y0) * k.ys;
		l = fminf(l, x * c - y * s);
		r = fmaxf(r, x * c - y * s);
		t = fminf(t, x * s + y * c);
		b = fmaxf(b, x * s + y * c);
	}
	k.x0 = it->x + (int)floorf(l);
	k.x1 = it->x + (int)ceilf(r);
	k.y0 = it->y + (int)floorf(t);
	k.y1 = it->y + (int)ceilf(b);
	return k;
}

// the item at a point: the smallest one there, a few pixels around the small ones
static int itemAt(int x, int y)
{
	const LdeLevel *l = ldeLevel();
	int best = -1;
	float area = 1e12f;
	for (int i = 0; i < l->itemCount; i++) {
		if (abs(l->items[i].x - x) > 40000 || (l->items[i].type != 38 && l->items[i].type != 43 && abs(l->items[i].x - x) > 700))
			continue;
		Look k = lookOf(i);
		if (l->items[i].type == 38 && !*l->items[i].odd) // water: held by its top
			k.y1 = k.y0 + 32;
		if (l->items[i].type == 43 && !*l->items[i].odd) {
			k.x0 += 28;
			k.x1 -= 28;
		}
		int mx = (36 - (k.x1 - k.x0)) / 2, my = (36 - (k.y1 - k.y0)) / 2;
		mx = mx < 0 ? 0 : mx;
		my = my < 0 ? 0 : my;
		if (x < k.x0 - mx || x > k.x1 + mx || y < k.y0 - my || y > k.y1 + my)
			continue;
		float a = (float)(k.x1 - k.x0 + 1) * (k.y1 - k.y0 + 1);
		if (a <= area) {
			area = a;
			best = i;
		}
	}
	return best;
}

static int snap(int v)
{
	return floorDiv(v + SNAP / 2, SNAP) * SNAP;
}

// ---- the grid -----------------------------------------------------------------------

static void eraseTile(int x0, int y0, int x1, int y1)
{
	ldeTileLine(tileAt(levelX(x0)), tileAt(levelY(y0)), tileAt(levelX(x1)), tileAt(levelY(y1)), LD_EMPTY_TILE);
}

static void eraseItem(int x, int y)
{
	int i = itemAt(levelX(x), levelY(y));
	if (i < 0)
		return;
	if (ldeDelete(i))
		sfxPlay(SFX_BOX);
	else if (ldeLevel()->items[i].type == 1)
		ldeditorSay("Mario's start can be moved, not erased.");
}

static void grab(int i, int x, int y)
{
	const LdeItem *it = &ldeLevel()->items[i];
	wasSelected = i == item;
	item = i;
	grabX = it->x - levelX(x);
	grabY = it->y - levelY(y);
	moved = false;
	drag = D_ITEM;
}

static void gridDown(int x, int y)
{
	int lx = levelX(x), ly = levelY(y);
	if (placing) {
		placing = false;
		messageTime = 0;
		char a[16];
		snprintf(a, sizeof a, "%d", snap(lx));
		if (item >= 0 && ldeSet(item, 3, a)) {
			snprintf(a, sizeof a, "%d", snap(ly));
			ldeSet(item, 4, a);
			sfxPlay(SFX_WARP_PIPE);
		}
		ldeStep();
		drag = D_BUTTON;
		return;
	}
	if (tool == T_ERASE) {
		item = -1;
		if (itemAt(lx, ly) >= 0) {
			drag = D_ERASE_ITEMS;
			eraseItem(x, y);
		} else {
			drag = D_ERASE_TILES;
			eraseTile(x, y, x, y);
		}
		return;
	}
	if (tool == T_SELECT) {
		int i = itemAt(lx, ly);
		if (i >= 0) {
			grab(i, x, y);
		} else {
			item = -1;
			drag = D_SCROLL;
		}
		return;
	}
	if (!element.item) {
		item = -1;
		drag = D_TILES;
		ldeTile(tileAt(lx), tileAt(ly), element.n);
		return;
	}
	int i = itemAt(lx, ly);
	if (i >= 0 && ldeLevel()->items[i].type == element.n) { // one like it: taken, not doubled
		grab(i, x, y);
		return;
	}
	i = ldeAdd(element.n, snap(lx), snap(ly));
	if (i < 0) {
		ldeditorSay(element.n == 43 ? "Cuts are 600 pixels away from the ends and from each other." : "There is no room for more items.");
		drag = D_BUTTON;
		return;
	}
	sfxPlay(SFX_COIN_SMALL);
	grab(i, x, y);
	moved = true; // it isn't opened by the same touch
}

static void gridMove(int x, int y)
{
	switch (drag) {
	case D_TILES:
		ldeTileLine(tileAt(levelX(px)), tileAt(levelY(py)), tileAt(levelX(x)), tileAt(levelY(y)), element.n);
		break;
	case D_ERASE_TILES:
		eraseTile(px, py, x, y);
		break;
	case D_ERASE_ITEMS:
		eraseItem(x, y);
		break;
	case D_ITEM:
		if (!moved && abs(x - startX) < MOVE_MIN && abs(y - startY) < MOVE_MIN)
			break;
		moved = true;
		// near an edge, the level goes by
		camX += x > W - 14 ? 8 : x < LEFT_W + 10 ? -8 : 0;
		camY += y > LOW_Y - 10 ? 8 : y < BAR_H + 10 ? -8 : 0;
		clampCam();
		if (item >= 0)
			ldeMove(item, snap(levelX(x) + grabX), snap(levelY(y) + grabY));
		break;
	case D_SCROLL:
		camX -= (x - px) * 2;
		camY -= (y - py) * 2;
		clampCam();
		break;
	default:
		break;
	}
}

static void gridUp(void)
{
	ldeStep();
	// a touch on an item already selected: its settings
	if (drag == D_ITEM && !moved && wasSelected && win == WIN_NONE) {
		win = WIN_ITEM;
		rowTop = 0;
	}
	drag = D_NONE;
}

// ---- windows -----------------------------------------------------------------------

#define ROWS 6
#define ROW_Y 38
#define ROW_H 28
static const Box closeBox = { 288, 11, 21, 21 };
static const Box leftBox = { 10, 208, 96, 24 }, midBox = { 112, 208, 96, 24 }, rightBox = { 214, 208, 96, 24 };

static Box rowBox(int r, int part) // 0: -, 1: the value, 2: +
{
	static const short x[3] = { 144, 172, 284 }, w[3] = { 26, 110, 26 };
	return (Box){ x[part], ROW_Y + r * ROW_H, w[part], 24 };
}

static bool askText(const char *hint, char *s, size_t size, int letters)
{
	SwkbdState kbd;
	swkbdInit(&kbd, SWKBD_TYPE_NORMAL, 2, letters);
	swkbdSetHintText(&kbd, tr(hint));
	swkbdSetInitialText(&kbd, s);
	swkbdSetFeatures(&kbd, SWKBD_DEFAULT_QWERTY);
	was = true;
	return swkbdInputText(&kbd, s, size) == SWKBD_BUTTON_CONFIRM;
}

static bool askNumber(const char *hint, float *v)
{
	SwkbdState kbd;
	char s[16], *end;
	snprintf(s, sizeof s, "%g", *v);
	swkbdInit(&kbd, SWKBD_TYPE_NUMPAD, 2, 9);
	swkbdSetHintText(&kbd, tr(hint));
	swkbdSetInitialText(&kbd, s);
	swkbdSetNumpadKeys(&kbd, '-', '.');
	swkbdSetValidation(&kbd, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
	was = true;
	if (swkbdInputText(&kbd, s, sizeof s) != SWKBD_BUTTON_CONFIRM)
		return false;
	float f = strtof(s, &end);
	if (end == s || !(f > -1e6f && f < 1e6f))
		return false;
	*v = f;
	return true;
}

// the level's settings
enum { SR_NAME, SR_BACK, SR_MUSIC, SR_LEFT, SR_RIGHT, SR_TOP, SR_BOTTOM, SR_COUNT };
static const char *const srLabels[SR_COUNT] = { "Name", "Background", "Music", "Columns, left", "Columns, right", "Rows, top", "Rows, bottom" };

static void settingRow(int r, int part)
{
	const LdeLevel *l = ldeLevel();
	int d = part - 1;
	switch (r) {
	case SR_NAME: {
		char s[LD_MAX_TEXT + 1];
		snprintf(s, sizeof s, "%s", l->name);
		if (askText("Name", s, sizeof s, 60)) {
			for (char *c = s; *c; c++)
				if ((unsigned char)*c < ' ')
					*c = ' ';
			ldeName(s);
		}
		break;
	}
	case SR_BACK:
		ldeBackground(((l->background < 16 ? l->background : 0) + (d ? d : 1) + 16) % 16);
		break;
	case SR_MUSIC:
		ldeMusic(((l->music < 19 ? l->music : 0) + (d ? d : 1) + 19) % 19);
		playSong();
		break;
	default:
		if (!d) { // the size typed: what is missing or too much, on that side
			float n = r < SR_TOP ? l->w : l->h;
			if (!askNumber(r < SR_TOP ? "Columns" : "Rows", &n))
				return;
			d = (int)fmaxf(-999, fminf(999, n)) - (r < SR_TOP ? l->w : l->h);
			if (!d)
				return;
		}
		if (!ldeResize(r == SR_LEFT ? d : 0, r == SR_TOP ? d : 0, r == SR_RIGHT ? d : 0, r == SR_BOTTOM ? d : 0)) {
			ldeditorSay("A level is 24 to 999 columns wide and 16 to 999 rows high.");
			return;
		}
		// what is seen stays in place
		camX += r == SR_LEFT ? d * 32 : 0;
		camY += r == SR_TOP ? d * 32 : 0;
		clampCam();
	}
}

static const char *part(const char *list, int n, char *out, size_t size)
{
	for (; n > 0 && list; n--) {
		list = strchr(list, '|');
		list = list ? list + 1 : NULL;
	}
	size_t k = list ? strcspn(list, "|") : 0;
	if (k > size - 1)
		k = size - 1;
	if (k)
		memcpy(out, list, k);
	out[k] = 0;
	return out;
}

static int partCount(const char *list)
{
	int n = 1;
	for (; *list; list++)
		n += *list == '|';
	return n;
}

// which of its words a field is: the first when it is something else
static int wordOf(int i, const Setting *s)
{
	char v[32], p[32];
	ldeGet(i, s->field, v, sizeof v);
	for (int k = 0; k < partCount(s->values); k++)
		if (!strcmp(v, part(s->values, k, p, sizeof p)))
			return k;
	return 0;
}

static void valueOf(int i, const Setting *s, char *out, size_t size)
{
	char v[LD_MAX_SIGN * 6 + 1];
	switch (s->kind) {
	case K_WORD:
		snprintf(out, size, "%s", tr(part(s->names, wordOf(i, s), v, sizeof v)));
		break;
	case K_TEXT:
		ldeGet(i, s->field, v, sizeof v);
		ldUnescape(v, strlen(v), out, size);
		out[strcspn(out, "\n")] = 0;
		break;
	case K_PLACE:
		snprintf(out, size, "%s", tr("Show the place"));
		break;
	default:
		ldeGet(i, s->field, v, 16);
		if (s->lo > s->hi && !strcmp(v, "none"))
			snprintf(out, size, "%s", tr("None"));
		else
			snprintf(out, size, "%g", field(i, s->field));
	}
}

static void itemRow(const Setting *s, int p)
{
	int d = p - 1;
	char v[LD_MAX_SIGN * 6 + 1];
	switch (s->kind) {
	case K_WORD: {
		int n = partCount(s->values);
		ldeSet(item, s->field, part(s->values, (wordOf(item, s) + (d ? d : 1) + n) % n, v, sizeof v));
		break;
	}
	case K_TEXT: {
		char t[LD_MAX_SIGN + 1];
		ldeGet(item, s->field, v, sizeof v);
		ldUnescape(v, strlen(v), t, sizeof t);
		if (askText(s->label, t, sizeof t, 300)) {
			ldeEscape(t, v, sizeof v);
			ldeSet(item, s->field, v);
		}
		break;
	}
	case K_PLACE:
		win = WIN_NONE;
		placing = true;
		tool = T_SELECT;
		ldeditorSay("Touch the place it leads to.");
		messageTime = 0x7FFFFFFF;
		break;
	default: {
		bool none = s->lo > s->hi;
		float f = field(item, s->field), hi = none ? 9999 : s->hi, lo = none ? 0 : s->lo;
		ldeGet(item, s->field, v, 16);
		if (!d) {
			if (!askNumber(s->label, &f))
				return;
		} else if (none && !strcmp(v, "none")) {
			f = d > 0 ? 0 : -1;
		} else {
			f = roundf((f + d * s->step) * 100) / 100;
		}
		if (none && f < 0) {
			ldeSet(item, s->field, "none");
			break;
		}
		snprintf(v, sizeof v, "%g", fmaxf(lo, fminf(hi, f)));
		ldeSet(item, s->field, v);
	}
	}
}

// the row and the part of it under the stylus, -1: none
static int rowAt(int x, int y, int count, int *p)
{
	for (int r = 0; r < ROWS && rowTop + r < count; r++)
		for (int k = 0; k < 3; k++) {
			Box b = rowBox(r, k);
			if (in(&b, x, y)) {
				*p = k;
				return rowTop + r;
			}
		}
	return -1;
}

static void nextRows(int count)
{
	rowTop = rowTop + ROWS < count ? rowTop + ROWS : 0;
}

// a touch in the window's list; again: a + or a - held. True when there was one
static bool rowsTouch(int x, int y, bool again)
{
	int n = SR_COUNT, p = 0;
	const Setting *s = win == WIN_ITEM ? settingsOf(&ldeLevel()->items[item], &n) : NULL;
	int r = rowAt(x, y, n, &p);
	if (r < 0)
		return false;
	if (again && (p == 1 || (win == WIN_ITEM ? s[r].kind != K_NUM : r < SR_LEFT)))
		return true;
	if (win == WIN_ITEM)
		itemRow(&s[r], p);
	else
		settingRow(r, p);
	return true;
}

// the palette's tiles or items that can be shown, in order
#define COLS 8
#define LINES 4
#define CELL 34
#define CELLS_X 11
#define CELLS_Y 92
static int paletteList(Element *out)
{
	int n = 0;
	if (kind) {
		for (int i = 1; i <= kindCount[kind]; i++)
			if (ldIcons[(kind - 1) * 50 + i] >= 0)
				out[n++] = (Element){ true, (kind - 1) * 50 + i };
		if (kind == 1 && ldIcons[44] >= 0) // the 2012 version's Thwomp
			out[n++] = (Element){ true, 44 };
	} else {
		for (int i = 1; i <= 50; i++)
			if (ldTileOf(100 + set * 50 + i)->sheet >= 0)
				out[n++] = (Element){ false, 100 + set * 50 + i };
	}
	return n;
}

static const Box setLeft = { 8, 48, 16, 38 }, setRight = { 296, 48, 16, 38 };
static const Box pageUp = { 288, 92, 24, 60 }, pageDown = { 288, 166, 24, 60 };
static const Box tilesBox = { 12, 10, 60, 32 };

static void paletteDown(int x, int y)
{
	if (in(&closeBox, x, y)) {
		win = WIN_NONE;
		return;
	}
	if (in(&tilesBox, x, y)) {
		kind = page = 0;
		return;
	}
	for (int k = 0; k < 3; k++) {
		Box b = { 82 + k * 40, 10, 34, 34 };
		if (in(&b, x, y)) {
			kind = k + 1;
			page = 0;
			return;
		}
	}
	if (!kind) {
		if (in(&setLeft, x, y))
			setTop = setTop ? setTop - 4 : 8;
		if (in(&setRight, x, y))
			setTop = setTop < 8 ? setTop + 4 : 0;
		for (int i = 0; i < 4; i++) {
			Box b = { 26 + i * 67, 49, 66, 35 };
			if (in(&b, x, y)) {
				set = setTop + i;
				page = 0;
				return;
			}
		}
	}
	if (!kind && !setOpen(set))
		return;
	Element list[64];
	int n = paletteList(list), pages = (n + COLS * LINES - 1) / (COLS * LINES);
	if (in(&pageUp, x, y) && page > 0)
		page--;
	else if (in(&pageDown, x, y) && page + 1 < pages)
		page++;
	x -= CELLS_X;
	y -= CELLS_Y;
	if (x < 0 || y < 0 || x >= COLS * CELL || y >= LINES * CELL)
		return;
	int i = page * COLS * LINES + y / CELL * COLS + x / CELL;
	if (i < n) {
		useElement(list[i]);
		ldeditorSay(list[i].item ? hintOf(list[i].n) : "");
		sfxPlay(SFX_COIN_SMALL);
		win = WIN_NONE;
	}
}

static EditorResult windowDown(int x, int y)
{
	x -= WINDOW_X;
	int n = SR_COUNT;
	if (win == WIN_LEAVE) {
		if (in(&leftBox, x, y)) {
			if (save())
				return LDE_LEAVE;
			win = WIN_NONE;
		} else if (in(&midBox, x, y)) {
			return LDE_LEAVE;
		} else if (in(&rightBox, x, y)) {
			win = WIN_NONE;
		}
		return LDE_STAY;
	}
	if (win == WIN_PALETTE) {
		paletteDown(x, y);
		return LDE_STAY;
	}
	if (in(&closeBox, x, y) || in(&rightBox, x, y)) {
		win = WIN_NONE;
		ldeStep();
		return LDE_STAY;
	}
	if (win == WIN_ITEM)
		settingsOf(&ldeLevel()->items[item], &n);
	if (in(&midBox, x, y) && n > ROWS) {
		nextRows(n);
	} else if (in(&leftBox, x, y)) {
		if (win == WIN_SETTINGS) {
			ldeStep();
			win = WIN_LEAVE;
			if (!ldeChanged())
				return LDE_LEAVE;
		} else if (ldeDelete(item)) {
			ldeStep();
			sfxPlay(SFX_BOX);
			item = -1;
			win = WIN_NONE;
		} else {
			ldeditorSay("Mario's start can be moved, not erased.");
		}
	} else {
		rowsTouch(x, y, false);
	}
	return LDE_STAY;
}

// ---- the main screen's buttons ------------------------------------------------------

static const Box moreBox = { W - 57, 4, 53, 33 };
static const Box arrowBox = { 2, 45, 34, 34 }, eraserBox = { 2, 83, 34, 34 }, undoBox = { 2, 122, 34, 34 }, redoBox = { 2, 160, 34, 34 };
static const Box settingsBox = { 4, 207, 68, 27 }, shareBox = { 76, 207, 58, 27 }, saveBox = { 138, 207, 58, 27 }, playBox = { W - 104, 206, 98, 29 };

static Box recentBox(int i)
{
	return (Box){ 5 + i * 36, 4, 33, 33 };
}

static void undo(bool back)
{
	item = -1; // it may be gone, or another one
	placing = false;
	int song = ldeLevel()->music;
	if (!(back ? ldeUndo() : ldeRedo()))
		return;
	clampCam();
	if (ldeLevel()->music != song)
		playSong();
	sfxPlay(SFX_COIN_SMALL);
}

static bool inGrid(int x, int y)
{
	return y >= BAR_H && y < LOW_Y && x < W;
}

static EditorResult mainDown(int x, int y)
{
	drag = D_BUTTON;
	if (in(&arrowBox, x, y)) {
		tool = T_SELECT;
	} else if (in(&eraserBox, x, y)) {
		tool = T_ERASE;
		item = -1;
	} else if (in(&undoBox, x, y)) {
		undo(true);
	} else if (in(&redoBox, x, y)) {
		undo(false);
	} else if (inGrid(x, y)) {
		gridDown(x, y);
		return LDE_STAY;
	} else if (in(&moreBox, x, y)) {
		win = WIN_PALETTE;
		if (!element.item) { // where the element in hand is
			kind = 0;
			set = (element.n - 101) / 50;
			setTop = set / 4 * 4;
		} else {
			kind = (element.n - 1) / 50 + 1;
		}
		page = 0;
	} else if (in(&settingsBox, x, y)) {
		win = WIN_SETTINGS;
		rowTop = 0;
	} else if (in(&saveBox, x, y)) {
		save();
	} else if (in(&shareBox, x, y)) {
		// from the card, as the list shows it: saved first
		if ((slot >= 0 && !ldeChanged()) || save())
			return LDE_SHARE;
	} else if (in(&playBox, x, y)) {
		return LDE_PLAY;
	} else {
		for (int i = 0; i < RECENTS; i++) {
			Box b = recentBox(i);
			if (in(&b, x, y))
				useElement(recent[i]);
		}
	}
	if (placing) {
		placing = false;
		messageTime = 0;
	}
	return LDE_STAY;
}

static EditorResult keys(const EditorInput *in)
{
	if (in->down & KEY_B) {
		if (win == WIN_LEAVE || win == WIN_NONE) {
			if (placing) {
				placing = false;
				messageTime = 0;
			} else if (win == WIN_NONE && item >= 0) {
				item = -1;
			} else if (win == WIN_NONE && !ldeChanged()) {
				return LDE_LEAVE;
			} else {
				win = win == WIN_NONE ? WIN_LEAVE : WIN_NONE;
			}
		} else {
			win = WIN_NONE;
			ldeStep();
		}
		return LDE_STAY;
	}
	if (win != WIN_NONE)
		return LDE_STAY;
	if (in->down & KEY_L)
		undo(true);
	if (in->down & KEY_R)
		undo(false);
	if (in->down & KEY_Y)
		tool = tool == T_SELECT ? T_PUT : T_SELECT;
	if (in->down & KEY_X)
		tool = tool == T_ERASE ? T_PUT : T_ERASE;
	if (in->down & KEY_START)
		return LDE_PLAY;
	if (in->down & KEY_SELECT) {
		win = WIN_SETTINGS;
		rowTop = 0;
	}
	int dx = (in->held & KEY_DRIGHT ? 1 : 0) - (in->held & KEY_DLEFT ? 1 : 0);
	int dy = (in->held & KEY_DDOWN ? 1 : 0) - (in->held & KEY_DUP ? 1 : 0);
	static int nudge;
	if (item >= 0) { // the item selected, pixel by pixel
		if (dx || dy) {
			if (nudge == 0 || nudge > HOLD_FRAMES) {
				const LdeItem *it = &ldeLevel()->items[item];
				ldeMove(item, it->x + dx, it->y + dy);
			}
			nudge++;
		} else if (nudge) {
			nudge = 0;
			ldeStep();
		}
	} else {
		nudge = 0;
		camX += dx * 16;
		camY += dy * 16;
	}
	if (abs(in->padX) > 20)
		camX += in->padX / 8;
	if (abs(in->padY) > 20)
		camY -= in->padY / 8;
	clampCam();
	return LDE_STAY;
}

EditorResult ldeditorUpdate(const EditorInput *in)
{
	if (!ldeLevel())
		return LDE_LEAVE;
	if (messageTime > 0)
		messageTime--;
	EditorResult r = LDE_STAY;
	if (drag == D_NONE || drag == D_SCROLL || drag == D_TILES || drag == D_ERASE_TILES)
		r = keys(in);
	int x = in->touchX, y = in->touchY;
	x = x < 0 ? 0 : x >= W ? W - 1 : x;
	y = y < 0 ? 0 : y >= H ? H - 1 : y;
	if (r == LDE_STAY && in->touching && !was) {
		was = true;
		startX = px = x;
		startY = py = y;
		heldTime = 0;
		if (win != WIN_NONE) {
			drag = D_BUTTON;
			r = windowDown(x, y);
		} else {
			r = mainDown(x, y);
		}
	} else if (r == LDE_STAY && in->touching) {
		if (drag != D_NONE && drag != D_BUTTON) {
			gridMove(x, y);
		} else if (drag == D_BUTTON && (win == WIN_SETTINGS || win == WIN_ITEM)) {
			if (++heldTime > HOLD_FRAMES && heldTime % 4 == 0)
				rowsTouch(x - WINDOW_X, y, true);
		}
	} else if (!in->touching) {
		if (was)
			gridUp();
		was = false;
	}
	px = x;
	py = y;
	return r;
}

// ---- drawing ------------------------------------------------------------------------

// the backgrounds as worldDrawBackgrounds() places them when the view is twice as
// wide; mid: the middle of the screen drawn, load: it may load tiles
static void drawBackgrounds(float mid, int w, bool load)
{
	static const float divide[BG_COUNT] = { 0, 10, 5, 2 }, zoom[BG_COUNT] = { 0, 0.2f, 0.5f, 1 };
	const LdeLevel *l = ldeLevel();
	if (bgOf != l->background) {
		freeBackgrounds();
		bgOf = l->background;
		for (int k = 0; k < BG_COUNT; k++)
			bg[k] = ldBackground(bgOf, k);
	}
	float midX = camX + W - l->w * 16, midY = camY + H - l->h * 24;
	int loads = load ? 2 : 0;
	for (int k = 0; k < BG_COUNT; k++) {
		if (!bg[k])
			continue;
		float s = 1 + (Z - 1) * zoom[k], ox = 0, oy = 0;
		if (divide[k] > 0) {
			ox = -midX / divide[k];
			oy = -midY / divide[k];
		}
		ox = floorf(ox) - bg[k]->origin_x;
		oy = floorf(oy) - bg[k]->origin_y;
		for (int i = 0; i < bg[k]->tile_count && i < BG_TILES; i++) {
			float x = mid + (ox + bg[k]->tiles[i].x) * s, y = H / 2 + (oy + bg[k]->tiles[i].y) * s, e = 256 * s;
			C2D_SpriteSheet *sheet = &bgSheets[k][i];
			if (load && *sheet && (x > w + 300 || x + e < -300 || y > H + 300 || y + e < -300)) {
				C2D_SpriteSheetFree(*sheet);
				*sheet = NULL;
			}
			if (x >= w || x + e <= 0 || y >= H || y + e <= 0)
				continue;
			if (!*sheet && loads > 0) {
				char path[96];
				snprintf(path, sizeof path, "romfs:/gfx/%s.t3x", bg[k]->tiles[i].name);
				*sheet = C2D_SpriteSheetLoad(path);
				loads--;
				if (*sheet) {
					C3D_Tex *t = C2D_SpriteSheetGetImage(*sheet, 0).tex;
					C3D_TexSetWrap(t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
				}
			}
			if (*sheet)
				C2D_DrawImageAt(C2D_SpriteSheetGetImage(*sheet, 0), x, y, 0.5f, NULL, s, s);
		}
	}
}

static void drawTiles(float left, int w, bool back)
{
	const LdeLevel *l = ldeLevel();
	float ox = left - camX * Z, oy = -camY * Z;
	int x0 = (int)((-ox) / 16) - 1, x1 = (int)((w - ox) / 16) + 2, y0 = (int)((-oy) / 16) - 1, y1 = (int)((H - oy) / 16) + 2;
	x0 = x0 < 0 ? 0 : x0;
	y0 = y0 < 0 ? 0 : y0;
	for (int x = x0; x <= x1 && x < l->w; x++)
		for (int y = y0; y <= y1 && y < l->h; y++) {
			int n = l->tiles[x * l->h + y];
			if (n == LD_EMPTY_TILE)
				continue;
			const LdTileInfo *t = ldTileOf(n);
			if (t->sheet < 0 || !tileSheets[t->sheet] || ((t->flags & LDT_BACK) != 0) != back)
				continue;
			C2D_DrawImageAt(C2D_SpriteSheetGetImage(tileSheets[t->sheet], t->image), ox + (x * 32 - 16 + t->x) * Z, oy + (y * 32 - 16 + t->y) * Z, 0.5f,
			                NULL, Z, Z);
		}
}

static short seen[SEEN];
static Look looks[SEEN];
static int seenCount;

static void findItems(float left, int w)
{
	const LdeLevel *l = ldeLevel();
	int x0 = camX - (int)(left * 2), x1 = x0 + w * 2, y0 = camY, y1 = camY + H * 2;
	seenCount = 0;
	for (int i = 0; i < l->itemCount && seenCount < SEEN; i++) {
		const LdeItem *it = &l->items[i];
		if (it->type != 38 && it->type != 43 && (it->x < x0 - 700 || it->x > x1 + 700 || it->y < y0 - 700 || it->y > y1 + 700))
			continue;
		Look k = lookOf(i);
		if (k.x1 < x0 - 64 || k.x0 > x1 + 64 || k.y1 < y0 - 64 || k.y0 > y1 + 64)
			continue;
		seen[seenCount] = i;
		looks[seenCount++] = k;
	}
}

static void drawItems(float left, int layer)
{
	const LdeLevel *l = ldeLevel();
	float ox = left - camX * Z, oy = -camY * Z;
	for (int j = 0; j < seenCount; j++) {
		const Look *k = &looks[j];
		const LdeItem *it = &l->items[seen[j]];
		if ((k->info ? k->info->layer : LDI_FRONT) != layer)
			continue;
		if (k->big && it->type == 38) {
			rect(ox + k->x0 * Z, oy + k->y0 * Z, (k->x1 - k->x0) * Z, (k->y1 - k->y0) * Z, C2D_Color32(40, 128, 215, 110));
			rect(ox + k->x0 * Z, oy + k->y0 * Z, (k->x1 - k->x0) * Z, 2, C2D_Color32(200, 230, 255, 220));
		} else if (k->big) { // a cut: the dark band of its picture, and where it is
			rect(ox + k->x0 * Z, oy + k->y0 * Z, (k->x1 - k->x0) * Z, (k->y1 - k->y0) * Z, C2D_Color32(0, 0, 0, 90));
			rect(ox + it->x * Z - 1, oy + k->y0 * Z, 2, (k->y1 - k->y0) * Z, grey(0));
		} else if (!k->info) {
			if (iconSheet && it->type > 0 && it->type < LDI_TYPES && ldIcons[it->type] >= 0)
				C2D_DrawImageAt(C2D_SpriteSheetGetImage(iconSheet, ldIcons[it->type]), ox + (it->x - 16) * Z, oy + (it->y - 16) * Z, 0.5f, NULL, Z, Z);
		} else {
			const LdItemInfo *t = k->info;
			C2D_SpriteSheet sheet = t->flags & LDI_ODD ? oddSheet : itemSheet;
			if (!sheet)
				continue;
			C2D_DrawParams p = { { ox + it->x * Z, oy + it->y * Z, t->w * k->xs * Z, t->h * k->ys * Z },
			                     { (k->xs < 0 ? t->x + t->w : -t->x) * fabsf(k->xs) * Z, -t->y * k->ys * Z }, 0.5f, k->angle };
			C2D_DrawImage(C2D_SpriteSheetGetImage(sheet, t->image), &p, NULL);
		}
	}
}

// the place where the level's pixel (0, 0) of the bottom screen's view is: left
static void drawLevel(float left, int w)
{
	const LdeLevel *l = ldeLevel();
	drawBackgrounds(left + W / 2, w, w >= TOP_W);
	findItems(left, w);
	drawTiles(left, w, true);
	drawItems(left, LDI_BACK);
	drawItems(left, LDI_FRONT_BACK);
	drawTiles(left, w, false);
	drawItems(left, LDI_FRONT);
	// out of the level
	float ox = left - camX * Z, oy = -camY * Z, x0 = ox - 16, x1 = ox + (l->w - 1) * 16, y0 = oy - 16, y1 = oy + (l->h - 1) * 16;
	u32 dark = C2D_Color32(30, 30, 40, 190);
	if (x0 > 0)
		rect(0, 0, x0, H, dark);
	if (x1 < w)
		rect(x1, 0, w - x1, H, dark);
	x0 = fmaxf(x0, 0);
	x1 = fminf(x1, w);
	if (y0 > 0)
		rect(x0, 0, x1 - x0, y0, dark);
	if (y1 < H)
		rect(x0, y1, x1 - x0, H - y1, dark);
	if (item < 0 || item >= l->itemCount)
		return;
	const LdeItem *it = &l->items[item];
	Look k = lookOf(item);
	frame(ox + k.x0 * Z - 2, oy + k.y0 * Z - 2, (k.x1 - k.x0) * Z + 4, (k.y1 - k.y0) * Z + 4, 2, BLUE);
	if ((it->type == 39 || it->type == 40) && !*it->odd) {
		float x = ox + field(item, 3) * Z, y = oy + field(item, 4) * Z;
		C2D_DrawLine(ox + it->x * Z, oy + it->y * Z, BLUE, x, y, BLUE, 2, 0.5f);
		frame(x - 7, y - 7, 14, 14, 3, BLUE);
	}
}

void ldeditorDrawTop(void)
{
	const LdeLevel *l = ldeLevel();
	if (!l || !textBuf)
		return;
	C2D_TextBufClear(textBuf);
	drawLevel((TOP_W - W) / 2, TOP_W);
	frame((TOP_W - W) / 2 + LEFT_W, BAR_H, W - LEFT_W, LOW_Y - BAR_H, 2, BLUE); // what the stylus can touch
	char s[LD_MAX_TEXT + 40];
	paper(6, 6, 150, 18);
	snprintf(s, sizeof s, "%s%s", *l->name ? l->name : tr("(no name)"), ldeChanged() ? " *" : "");
	text(s, 81, 7, 0.5f, INK, 1, 144);
	paper(334, 6, 60, 18);
	snprintf(s, sizeof s, "%dx%d", l->w, l->h);
	text(s, 364, 7, 0.46f, INK, 1, 56);
	// where the view is in the whole level
	const float mw = 200, vx = (float)(camX + 32) / (l->w * 32), vw = W * 2.0f / (l->w * 32);
	float a = fmaxf(0, fminf(1, vx)), b = fmaxf(a, fminf(1, vx + vw));
	rect(99, 229, mw + 2, 7, grey(0));
	rect(100, 230, mw, 5, grey(230));
	rect(100 + a * mw, 230, fmaxf(3, (b - a) * mw), 5, BLUE);
}

static void drawGrid(void)
{
	const LdeLevel *l = ldeLevel();
	u32 c = C2D_Color32(20, 20, 40, 60);
	float x0 = fmaxf(0, (-32 - camX) * Z), x1 = fminf(W, ((l->w - 1) * 32 - camX) * Z);
	float y0 = fmaxf(0, (-32 - camY) * Z), y1 = fminf(H, ((l->h - 1) * 32 - camY) * Z);
	for (int x = (floorDiv(camX, 32) * 32 - camX) / 2; x <= W; x += 16)
		if (x >= x0 && x <= x1)
			rect(x, y0, 1, y1 - y0, c);
	for (int y = (floorDiv(camY, 32) * 32 - camY) / 2; y <= H; y += 16)
		if (y >= y0 && y <= y1)
			rect(x0, y, x1 - x0, 1, c);
}

static void highlight(Box b)
{
	frame(b.x - 2, b.y - 2, b.w + 4, b.h + 4, 3, BLUE);
}

static void drawPalette(void)
{
	Element list[64];
	int n = paletteList(list), pages = (n + COLS * LINES - 1) / (COLS * LINES);
	paper(4, 4, 312, 232);
	button(tr("Tiles"), tilesBox, true);
	if (!kind)
		highlight(tilesBox);
	for (int k = 0; k < 3; k++) {
		ui(LU_KIND0 + k, 83 + k * 40, 11);
		if (kind == k + 1)
			highlight((Box){ 83 + k * 40, 11, 32, 32 });
	}
	ui(LU_CLOSE, closeBox.x + 1, closeBox.y + 1);
	if (kind) {
		text(tr(kindNames[kind]), 160, 58, 0.6f, INK, 1, 290);
	} else {
		button("<", setLeft, true);
		button(">", setRight, true);
		for (int i = 0; i < 4; i++) {
			int s = setTop + i;
			float x = 26 + i * 67, y = 50;
			ui(LU_TAB0 + s, x, y);
			if (!setOpen(s)) {
				char t[8];
				rect(x, y, 66, 34, C2D_Color32(0, 0, 0, 170));
				snprintf(t, sizeof t, "%d", setCoins[s]);
				text(t, x + 33, y + 6, 0.7f, C2D_Color32(255, 230, 90, 255), 1, 60);
			}
			if (s == set)
				highlight((Box){ x + 1, y + 1, 64, 32 });
		}
		if (!setOpen(set)) {
			char t[96];
			text(tr(setNames[set]), 160, 112, 0.6f, INK, 1, 290);
			snprintf(t, sizeof t, tr("Find %d Star Coins to open these tiles"), setCoins[set]);
			text(t, 160, 140, 0.55f, INK, 1, 290);
			return;
		}
	}
	for (int i = 0; i < COLS * LINES; i++) {
		int j = page * COLS * LINES + i;
		if (j >= n)
			break;
		float x = CELLS_X + i % COLS * CELL, y = CELLS_Y + i / COLS * CELL;
		drawElement(list[j], x, y, 32);
		if (list[j].item == element.item && list[j].n == element.n)
			highlight((Box){ x + 1, y + 1, 30, 30 });
	}
	if (pages > 1) {
		char t[16];
		button("^", pageUp, page > 0);
		button("v", pageDown, page + 1 < pages);
		snprintf(t, sizeof t, "%d/%d", page + 1, pages);
		text(t, 300, 152, 0.42f, INK, 1, 26);
	}
}

static void drawRow(int r, const char *label, const char *value, bool arrows, bool words)
{
	text(tr(label), 12, ROW_Y + r * ROW_H + 4, 0.5f, INK, 0, 128);
	Box v = rowBox(r, 1);
	if (arrows) {
		button(words ? "<" : "-", rowBox(r, 0), true);
		button(words ? ">" : "+", rowBox(r, 2), true);
	} else {
		v.x = rowBox(r, 0).x;
		v.w = rowBox(r, 2).x + rowBox(r, 2).w - v.x;
	}
	rect(v.x, v.y, v.w, v.h, grey(0x26));
	rect(v.x + 1, v.y + 1, v.w - 2, v.h - 2, grey(255));
	text(value, v.x + v.w / 2.0f, v.y + 4, 0.48f, INK, 1, v.w - 6);
}

static void drawWindow(void)
{
	const LdeLevel *l = ldeLevel();
	char v[LD_MAX_SIGN + 1];
	if (win == WIN_PALETTE) {
		drawPalette();
		return;
	}
	if (win == WIN_LEAVE) {
		paper(4, 120, 312, 116);
		text(tr("Save the changes?"), 160, 136, 0.65f, INK, 1, 296);
		text(*l->name ? l->name : tr("(no name)"), 160, 164, 0.55f, C2D_Color32(20, 20, 160, 255), 1, 296);
		button(tr("Save"), leftBox, true);
		button(tr("Don't save"), midBox, true);
		button(tr("Cancel"), rightBox, true);
		return;
	}
	paper(4, 4, 312, 232);
	ui(LU_CLOSE, closeBox.x + 1, closeBox.y + 1);
	int n = SR_COUNT;
	if (win == WIN_SETTINGS) {
		text(tr("Settings"), 12, 11, 0.62f, INK, 0, 270);
		for (int r = 0; r < ROWS && rowTop + r < n; r++) {
			int k = rowTop + r;
			if (k == SR_NAME)
				snprintf(v, sizeof v, "%s", *l->name ? l->name : tr("(no name)"));
			else if (k == SR_BACK)
				snprintf(v, sizeof v, "%s", tr(backNames[l->background < 16 ? l->background : 0]));
			else if (k == SR_MUSIC)
				snprintf(v, sizeof v, "%s", tr(songNames[l->music < 19 ? l->music : 0]));
			else
				snprintf(v, sizeof v, "%d", k < SR_TOP ? l->w : l->h);
			drawRow(r, srLabels[k], v, k != SR_NAME, k < SR_LEFT);
		}
	} else {
		const LdeItem *it = &l->items[item];
		const Setting *s = settingsOf(it, &n);
		if (it->type > 0 && it->type < LDI_TYPES)
			drawElement((Element){ true, it->type }, 10, 8, 26);
		snprintf(v, sizeof v, "x %d   y %d", it->x, it->y);
		text(v, 46, 12, 0.5f, INK, 0, 230);
		for (int r = 0; r < ROWS && rowTop + r < n; r++) {
			const Setting *k = &s[rowTop + r];
			valueOf(item, k, v, sizeof v);
			drawRow(r, k->label, v, k->kind == K_NUM || k->kind == K_WORD, k->kind == K_WORD);
		}
		if (!n)
			text(tr("Nothing to set."), 160, 100, 0.6f, INK, 1, 290);
	}
	button(tr(win == WIN_SETTINGS ? "Leave" : "Delete"), leftBox, true);
	if (n > ROWS) {
		snprintf(v, sizeof v, tr("More (%d/%d)"), rowTop / ROWS + 1, (n + ROWS - 1) / ROWS);
		button(v, midBox, true);
	}
	button(tr("OK"), rightBox, true);
}

#ifdef SM63_VITA
static void drawPlace(void)
{
	const LdeLevel *l = ldeLevel();
	const float x = 204, w = W - 112 - x;
	char s[LD_MAX_TEXT + 40];
	snprintf(s, sizeof s, "%s%s", *l->name ? l->name : tr("(no name)"), ldeChanged() ? " *" : "");
	text(s, x + w / 2, 203, 0.46f, INK, 1, w);
	snprintf(s, sizeof s, "%dx%d", l->w, l->h);
	text(s, x + w / 2, 215, 0.4f, INK, 1, w);
	float a = fmaxf(0, fminf(1, (camX + 32) / (l->w * 32.0f))), b = fmaxf(a, fminf(1, (camX + 32 + W * 2) / (l->w * 32.0f)));
	rect(x, 230, w, 5, grey(0));
	rect(x + 1, 231, w - 2, 3, grey(230));
	rect(x + 1 + a * (w - 2), 231, fmaxf(3, (b - a) * (w - 2)), 3, BLUE);
}
#endif

void ldeditorDrawBottom(void)
{
	if (!ldeLevel() || !textBuf)
		return;
#ifdef SM63_VITA
	C2D_TextBufClear(textBuf);
#endif
	drawLevel(0, W);
	drawGrid();
	paper(-1, -1, W + 2, BAR_H);
	bool shown = false;
	for (int i = 0; i < RECENTS; i++) {
		Box b = recentBox(i);
		drawElement(recent[i], b.x, b.y, b.w);
		if (tool == T_PUT && recent[i].item == element.item && recent[i].n == element.n && !shown) {
			shown = true;
			highlight(b);
		}
	}
	button(tr("More"), moreBox, true);
	ui(LU_ARROW, arrowBox.x, arrowBox.y);
	ui(LU_ERASER, eraserBox.x, eraserBox.y);
	button(tr("Undo"), undoBox, true);
	button(tr("Redo"), redoBox, true);
	if (tool != T_PUT)
		highlight(tool == T_SELECT ? arrowBox : eraserBox);
	paper(-1, LOW_Y, W + 2, H - LOW_Y + 1);
	button(tr("Settings"), settingsBox, true);
	button(tr("Share"), shareBox, true);
	button(tr("Save"), saveBox, true);
	if (gameLang == LANG_EN)
		ui(LU_PLAY, playBox.x + 2, playBox.y + 1);
	else
		ldPlayButton(textBuf, playBox.x + 2, playBox.y + 1, playBox.w - 4, playBox.h - 2);
#ifdef SM63_VITA
	drawPlace();
#endif
	if (win != WIN_NONE) {
		rect(0, 0, W, H, C2D_Color32(40, 40, 40, 140));
		C2D_ViewTranslate(WINDOW_X, 0);
		drawWindow();
		C2D_ViewTranslate(-WINDOW_X, 0);
	}
	if (messageTime > 0) {
		float x = win == WIN_NONE ? 42 : WINDOW_X + 4, w = win == WIN_NONE ? W - 46 : 312;
		paper(x, win == WIN_NONE ? 178 : 182, w, 20);
		text(message, x + w / 2, win == WIN_NONE ? 180 : 184, 0.48f, C2D_Color32(20, 20, 120, 255), 1, w - 6);
	}
#ifdef SM63_VITA
	int x, y;
	if (portPointer(&x, &y)) {
		C2D_DrawTriangle(x - 1, y - 2, grey(0), x - 1, y + 15, grey(0), x + 12, y + 11, grey(0), 0.5f);
		C2D_DrawTriangle(x, y, grey(255), x, y + 13, grey(255), x + 10, y + 10, grey(255), 0.5f);
	}
#endif
}
