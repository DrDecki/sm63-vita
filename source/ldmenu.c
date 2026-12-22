// The Level Designer's screen of Extras (ldmenu.h)

#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "lang.h"
#include "ldcam.h"
#include "ldcode.h"
#include "ldmenu.h"
#include "ldmenu_sprites.h"
#include "ldshare.h"
#include "ldstore.h"
#include "qr/qrcodegen.h"
#include "sfx.h"

#define ROWS 7
#define ROW_H 21
#define LIST_X 12
#define LIST_Y 58
#define LIST_W 236
#define SIDE_X 262
#define SIDE_W 126
#define SIDE_Y 58
#define SIDE_STEP 38
#define TYPED_MAX 2000 // letters the keyboard takes

// QR codes shown: version 8 (49 modules), 4 pixels each on the 240 lines of the
// screen: what another 3DS's camera still reads at 15 cm
#define SHOW_VERSION 8
#define SHOW_ROOM 192
#define SHOW_PIXELS 4
#define SHOW_TICKS 26 // each, when there are several

typedef enum { ST_LIST, ST_LEVEL, ST_DELETE, ST_SCAN, ST_SHOW } State;
enum { SIDE_CODE, SIDE_QR, SIDE_BACK, SIDE_COUNT };
enum { LV_PLAY, LV_QR, LV_DELETE, LV_CANCEL, LV_COUNT };

static C2D_SpriteSheet sheet;
static C2D_TextBuf textBuf;
static State state;
static LdSlot *slots;
static int order[LDS_SLOTS], count; // the slots taken
static int row, top, side, action;
static bool onSide;
static char *code;                  // the level picked
static size_t codeLen;
static char message[128];
static int messageTime;
static LdsReader reader;
static uint8_t *pack;
static size_t packLen;
static int parts, part, partTicks;
static bool held; // the QR codes don't change by themselves
static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(SHOW_VERSION)];
static bool qrOk;

static u32 grey(int v)
{
	return C2D_Color32(v, v, v, 255);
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

void ldmenuSay(const char *s)
{
	snprintf(message, sizeof message, "%s", tr(s));
	messageTime = *s ? 140 : 0;
}

static void readList(void)
{
	ldStoreList(slots);
	count = 0;
	for (int i = 0; i < LDS_SLOTS; i++)
		if (slots[i].used)
			order[count++] = i;
	if (row >= count)
		row = count ? count - 1 : 0;
	if (!count)
		onSide = true;
}

static void showRow(void)
{
	if (row < top)
		top = row;
	if (row >= top + ROWS)
		top = row - ROWS + 1;
	if (top > count - ROWS)
		top = count - ROWS;
	if (top < 0)
		top = 0;
}

bool ldmenuOpen(void)
{
	if (!sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/ldmenu.t3x");
	if (!textBuf)
		textBuf = C2D_TextBufNew(2048);
	if (!slots)
		slots = calloc(LDS_SLOTS, sizeof *slots);
	if (!sheet || !textBuf || !slots)
		return false;
	state = ST_LIST;
	side = action = 0;
	onSide = false;
	messageTime = 0;
	readList();
	showRow();
	return true;
}

static void stopShow(void)
{
	free(pack);
	pack = NULL;
}

void ldmenuClose(void)
{
	if (state == ST_SCAN)
		ldcamClose();
	state = ST_LIST;
	ldsReset(&reader);
	stopShow();
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	if (textBuf)
		C2D_TextBufDelete(textBuf);
	textBuf = NULL;
	free(slots);
	slots = NULL;
}

const char *ldmenuCode(size_t *len)
{
	*len = codeLen;
	return code;
}

// a level that has just come in, from the keyboard or the camera: checked, then kept
static void newLevel(const char *s, size_t len)
{
	while (len && (unsigned char)*s <= ' ')
		s++, len--;
	while (len && (unsigned char)s[len - 1] <= ' ')
		len--;
	LdLevel l;
	LdError e = ldParse(s, len, &l);
	if (e != LD_OK) {
		ldmenuSay(ldErrorText(e));
		return;
	}
	ldFree(&l);
	int slot = ldStoreAdd(s, len);
	if (slot < 0) {
		ldmenuSay(slot == -1 ? "The list is full: delete a level first." : "The level could not be saved on the SD card.");
		return;
	}
	sfxPlay(SFX_ONE_UP);
	readList();
	for (int i = 0; i < count; i++)
		if (order[i] == slot)
			row = i;
	onSide = false;
	showRow();
	ldmenuSay("Level saved!");
}

static void typeCode(void)
{
	SwkbdState kbd;
	size_t size = TYPED_MAX * 3 + 1;
	char *s = calloc(size, 1);
	if (!s)
		return;
	swkbdInit(&kbd, SWKBD_TYPE_WESTERN, 2, TYPED_MAX);
	swkbdSetHintText(&kbd, tr("Level code"));
	swkbdSetValidation(&kbd, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
	if (swkbdInputText(&kbd, s, size) == SWKBD_BUTTON_CONFIRM)
		newLevel(s, strnlen(s, size - 1));
	free(s);
}

static void startScan(void)
{
	ldsReset(&reader);
	if (!ldcamOpen()) {
		ldmenuSay("The camera can't be used.");
		return;
	}
	state = ST_SCAN;
	messageTime = 0;
}

static void makeQr(void)
{
	static uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(SHOW_VERSION)];
	size_t n = ldsPart(pack, packLen, SHOW_ROOM, part, tmp);
	qrOk = n && qrcodegen_encodeBinary(tmp, n, qr, qrcodegen_Ecc_LOW, SHOW_VERSION, SHOW_VERSION, qrcodegen_Mask_0, true);
	partTicks = 0;
}

static void startShow(void)
{
	stopShow();
	pack = ldsPack(code, codeLen, &packLen);
	parts = pack ? ldsParts(packLen, SHOW_ROOM) : 0;
	if (!parts) {
		stopShow();
		ldmenuSay("This level is too big for QR codes.");
		return;
	}
	part = 0;
	held = false;
	makeQr();
	state = ST_SHOW;
}

static bool pick(int slot)
{
	free(code);
	code = ldStoreRead(slot, &codeLen);
	if (!code)
		codeLen = 0;
	return code != NULL;
}

static LdmenuResult listUpdate(u32 down)
{
	if (down & KEY_B)
		return LDM_BACK;
	if ((down & KEY_RIGHT) && !onSide) {
		onSide = true;
	} else if ((down & KEY_LEFT) && onSide && count) {
		onSide = false;
	} else if (onSide) {
		if (down & KEY_UP)
			side = (side + SIDE_COUNT - 1) % SIDE_COUNT;
		if (down & KEY_DOWN)
			side = (side + 1) % SIDE_COUNT;
	} else {
		if (down & KEY_UP)
			row = row ? row - 1 : count - 1;
		if (down & KEY_DOWN)
			row = row + 1 < count ? row + 1 : 0;
		if (down & KEY_L)
			row = row > ROWS ? row - ROWS : 0;
		if (down & KEY_R)
			row = row + ROWS < count ? row + ROWS : count - 1;
		showRow();
	}
	if (!(down & KEY_A))
		return LDM_STAY;
	if (!onSide) {
		if (pick(order[row])) {
			state = ST_LEVEL;
			action = LV_PLAY;
		} else {
			ldmenuSay("This level can't be read.");
		}
	} else if (side == SIDE_CODE) {
		typeCode();
	} else if (side == SIDE_QR) {
		startScan();
	} else {
		return LDM_BACK;
	}
	return LDM_STAY;
}

static LdmenuResult levelUpdate(u32 down)
{
	if (down & KEY_UP)
		action = (action + LV_COUNT - 1) % LV_COUNT;
	if (down & KEY_DOWN)
		action = (action + 1) % LV_COUNT;
	if (down & KEY_B) {
		state = ST_LIST;
		return LDM_STAY;
	}
	if (!(down & KEY_A))
		return LDM_STAY;
	switch (action) {
	case LV_PLAY: {
		LdLevel l; // a file changed on a PC may be broken
		LdError e = ldParse(code, codeLen, &l);
		if (e == LD_OK) {
			ldFree(&l);
			return LDM_PLAY;
		}
		ldmenuSay(ldErrorText(e));
		break;
	}
	case LV_QR:
		startShow();
		break;
	case LV_DELETE:
		state = ST_DELETE;
		break;
	default:
		state = ST_LIST;
	}
	return LDM_STAY;
}

static void scanUpdate(u32 down)
{
	static uint8_t data[LDS_MAX_PART];
	char *s = NULL;
	size_t len = ldcamTake(data, sizeof data), n = 0;
	LdsResult r = len ? ldsRead(&reader, data, len, &s, &n) : LDS_NOTHING;
	switch (r) {
	case LDS_NEW:
		sfxPlay(SFX_COIN);
		messageTime = 0;
		break;
	case LDS_BROKEN:
		ldmenuSay("The level is damaged. Scan it again.");
		break;
	case LDS_NOTHING:
		if (len && !messageTime)
			ldmenuSay("This QR code is not a level.");
		break;
	default:
		break;
	}
	if (r == LDS_DONE || (down & KEY_B)) {
		ldcamClose();
		ldsReset(&reader);
		state = ST_LIST;
		messageTime = 0;
	}
	if (r == LDS_DONE) {
		newLevel(s, n);
		free(s);
	}
}

static void showUpdate(u32 down)
{
	if (down & KEY_B) {
		stopShow();
		state = ST_LEVEL;
		return;
	}
	if (parts < 2)
		return;
	if (down & KEY_A)
		held = !held;
	int step = (down & (KEY_RIGHT | KEY_R) ? 1 : 0) - (down & (KEY_LEFT | KEY_L) ? 1 : 0);
	if (step)
		held = true;
	else if (!held && ++partTicks >= SHOW_TICKS)
		step = 1;
	if (step) {
		part = (part + step + parts) % parts;
		makeQr();
	}
}

LdmenuResult ldmenuUpdate(u32 down)
{
	if (messageTime > 0)
		messageTime--;
	switch (state) {
	case ST_LIST:
		return listUpdate(down);
	case ST_LEVEL:
		return levelUpdate(down);
	case ST_DELETE:
		if (down & KEY_A) {
			ldStoreDelete(order[row]);
			readList();
			showRow();
			state = ST_LIST;
		} else if (down & KEY_B) {
			state = ST_LEVEL;
		}
		break;
	case ST_SCAN:
		scanUpdate(down);
		break;
	case ST_SHOW:
		showUpdate(down);
		break;
	}
	return LDM_STAY;
}

void ldmenuButton(bool open, float x, float y, float scale, float rot)
{
	int id = open ? LM_BTN : LM_BTN_OFF;
	if (sheet)
		animDrawPiece(sheet, id, ldmenu_sprite_info[id], x, y, scale, scale, rot, 1);
}

// the designer's windows: its paper ("Window (Large)") with a black line around
static void paper(float x, float y, float w, float h)
{
	C2D_DrawRectSolid(x - 1, y - 1, 0.5f, w + 2, h + 2, grey(0));
	C2D_DrawRectangle(x, y, 0.5f, w, h, C2D_Color32(214, 201, 166, 255), C2D_Color32(230, 223, 203, 255),
	                  C2D_Color32(240, 236, 224, 255), C2D_Color32(228, 215, 203, 255));
}

// its grey boxes, the blue line of "LDSB Tile HL" around the one picked
static void button(const char *s, float x, float y, float w, float h, bool hl)
{
	if (hl)
		C2D_DrawRectSolid(x - 3, y - 3, 0.5f, w + 6, h + 6, C2D_Color32(20, 20, 230, 255));
	C2D_DrawRectSolid(x - 1, y - 1, 0.5f, w + 2, h + 2, grey(0x26));
	C2D_DrawRectangle(x, y, 0.5f, w, h, grey(0x55), grey(0x66), grey(0x66), grey(0x77));
	text(s, x + w / 2, y + h / 2 - 8, 0.52f, grey(255), 1, w - 8);
}

static const char *nameOf(int i)
{
	const LdSlot *s = &slots[order[i]];
	return *s->name ? s->name : tr("(no name)");
}

static void drawList(void)
{
	paper(LIST_X, LIST_Y, LIST_W, ROWS * ROW_H + 6);
	if (!count)
		text(tr("No levels yet."), LIST_X + LIST_W / 2, LIST_Y + 64, 0.6f, grey(0x20), 1, LIST_W - 16);
	for (int i = top; i < count && i < top + ROWS; i++) {
		float y = LIST_Y + 3 + (i - top) * ROW_H;
		bool hl = i == row && !onSide;
		if (hl)
			C2D_DrawRectSolid(LIST_X + 3, y, 0.5f, LIST_W - 6 - (count > ROWS ? 8 : 0), ROW_H, C2D_Color32(20, 20, 230, 255));
		u32 c = hl ? grey(255) : grey(0x20);
		text(nameOf(i), LIST_X + 8, y + 2, 0.52f, c, 0, 160);
		char size[16];
		const LdSlot *s = &slots[order[i]];
		snprintf(size, sizeof size, "%dx%d", s->w, s->h);
		text(size, LIST_X + LIST_W - (count > ROWS ? 16 : 8), y + 3, 0.46f, c, 2, 52);
	}
	if (count > ROWS) {
		float h = ROWS * ROW_H, bar = h * ROWS / count;
		C2D_DrawRectSolid(LIST_X + LIST_W - 9, LIST_Y + 3, 0.5f, 6, h, grey(255));
		C2D_DrawRectSolid(LIST_X + LIST_W - 9, LIST_Y + 3 + (h - bar) * top / (count - ROWS), 0.5f, 6, bar, grey(0x66));
	}
}

static void drawScan(void)
{
	C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, grey(0));
	ldcamDraw(40, 0);
	C2D_DrawRectSolid(0, 204, 0.5f, 400, 36, C2D_Color32(0, 0, 0, 170));
	char s[96];
	if (messageTime > 0)
		snprintf(s, sizeof s, "%s", message);
	else if (reader.total > 1)
		snprintf(s, sizeof s, tr("QR codes read: %d of %d"), reader.got, reader.total);
	else
		snprintf(s, sizeof s, "%s", tr("Point the outer camera at the level's QR code."));
	text(s, 200, 206, 0.5f, grey(255), 1, 390);
	text(tr("B: Cancel"), 200, 221, 0.45f, grey(200), 1, 390);
	if (reader.total > 1) { // a box for each, filled as they are read
		float w = 320.0f / reader.total;
		for (int i = 0; i < reader.total; i++)
			C2D_DrawRectSolid(40 + i * w, 196, 0.5f, w > 3 ? w - 1 : w, 6,
			                  reader.part[i] ? C2D_Color32(40, 230, 40, 255) : grey(90));
	}
}

static void drawShow(void)
{
	C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, grey(255));
	if (qrOk) {
		int s = qrcodegen_getSize(qr), y0 = (240 - s * SHOW_PIXELS) / 2, x0 = y0 + 6;
		// a rectangle for each run of black
		for (int y = 0; y < s; y++)
			for (int x = 0, e; x < s; x = e + 1) {
				for (e = x; e < s && qrcodegen_getModule(qr, e, y); e++)
					;
				if (e > x)
					C2D_DrawRectSolid(x0 + x * SHOW_PIXELS, y0 + y * SHOW_PIXELS, 0.5f, (e - x) * SHOW_PIXELS, SHOW_PIXELS, grey(0));
			}
	}
	const float x = 316, w = 150;
	char s[64];
	text(nameOf(row), x, 24, 0.6f, grey(0), 1, w);
	if (parts > 1) {
		snprintf(s, sizeof s, "%d / %d", part + 1, parts);
		text(s, x, 84, 1.0f, grey(0), 1, w);
		text(held ? tr("A: Go on") : tr("A: Hold"), x, 150, 0.5f, grey(0x40), 1, w);
		text(tr("Left, Right: Change"), x, 168, 0.5f, grey(0x40), 1, w);
	}
	text(tr("B: Back"), x, 204, 0.5f, grey(0x40), 1, w);
}

void ldmenuDraw(void)
{
	if (!sheet || !textBuf)
		return;
	C2D_TextBufClear(textBuf);
	if (state == ST_SCAN) {
		drawScan();
		return;
	}
	if (state == ST_SHOW) {
		drawShow();
		return;
	}
	ldmenuButton(true, (LIST_X + LIST_W / 2.0f - 200) / MENU_K, (28 - 120) / MENU_K, 0.85f, 0);
	drawList();
	if (state == ST_LIST) {
		const char *const label[SIDE_COUNT] = { "Enter a Code", "Scan a QR Code", "Back" };
		for (int i = 0; i < SIDE_COUNT; i++)
			button(tr(label[i]), SIDE_X, SIDE_Y + i * SIDE_STEP, SIDE_W, 28, onSide && side == i);
	} else {
		const char *const label[LV_COUNT] = { "", "Show as QR", "Delete", "Cancel" };
		for (int i = 0; i < LV_COUNT; i++)
			if (i != LV_PLAY)
				button(tr(label[i]), SIDE_X, SIDE_Y + i * SIDE_STEP, SIDE_W, 28, action == i);
		if (action == LV_PLAY)
			C2D_DrawRectSolid(SIDE_X + 8, SIDE_Y - 4, 0.5f, 110, 36, C2D_Color32(20, 20, 230, 255));
		animDrawPiece(sheet, LM_PLAY, ldmenu_sprite_info[LM_PLAY], (SIDE_X + 63 - 200) / MENU_K, (SIDE_Y + 14 - 120) / MENU_K,
		              1 / MENU_K, 1 / MENU_K, 0, 1);
	}
	if (state == ST_DELETE) {
		C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, 120));
		paper(60, 80, 280, 84);
		text(tr("Delete this level?"), 200, 88, 0.6f, grey(0x20), 1, 268);
		text(nameOf(row), 200, 110, 0.55f, C2D_Color32(20, 20, 160, 255), 1, 268);
		text(tr("A: Delete    B: Keep"), 200, 138, 0.5f, grey(0x20), 1, 268);
	} else if (messageTime > 0) {
		paper(12, 216, 376, 20);
		text(message, 200, 218, 0.5f, C2D_Color32(20, 20, 120, 255), 1, 368);
	}
}
