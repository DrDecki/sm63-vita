// The "Controls" screen of Options (remap.h)

#include <citro2d.h>
#include <stdio.h>
#include "remap.h"
#include "controls.h"
#include "menu.h"
#include "lang.h"

typedef enum { RM_LIST, RM_WAIT, RM_TAKE, RM_DEFAULTS } State;

static bool open;
static bool changed;
static State state;
static int row, col;
static u32 wanted;          // the button pressed, while asked whether to take it
static Control fromC;       // where it is now
static int fromS;
static int tick, flashTime;
static char flash[64];
static C2D_TextBuf textBuf;

#define ROW_Y 46.0f
#define ROW_H 15.0f
#define NAME_X 22.0f
#define SLOT_X0 168.0f
#define SLOT_W 104.0f
#define SLOT_GAP 6.0f

void remapOpen(void)
{
	if (!textBuf)
		textBuf = C2D_TextBufNew(2048);
	open = true;
	changed = false;
	state = RM_LIST;
	row = col = 0;
	flashTime = 0;
	tick = 0;
}

bool remapActive(void)
{
	return open;
}

static void say(const char *s)
{
	snprintf(flash, sizeof(flash), "%s", s);
	flashTime = 80;
}

// the first button of the list pressed (the Circle Pad as hidKeysDown has it);
// ZL and ZR only on a New 3DS
static u32 pressed(u32 down)
{
	for (int i = 0; i < controlButtonCount; i++) {
		u32 k = controlButtons[i];
		if ((k == KEY_ZL || k == KEY_ZR) && !controlsNew3DS())
			continue;
		if (down & k)
			return k;
	}
	return 0;
}

static void put(Control c, int s, u32 k)
{
	Control oc;
	int os;
	if (controlFind(k, &oc, &os))
		controlSet(oc, os, 0);
	controlSet(c, s, k);
	changed = true;
}

bool remapUpdate(u32 down)
{
	if (!open)
		return false;
	tick++;
	if (flashTime > 0)
		flashTime--;
	switch (state) {
	case RM_LIST:
		if (down & KEY_UP)
			row = (row + CT_COUNT - 1) % CT_COUNT;
		if (down & KEY_DOWN)
			row = (row + 1) % CT_COUNT;
		if (down & (KEY_LEFT | KEY_RIGHT))
			col ^= 1;
		if (down & KEY_A) {
			state = RM_WAIT;
		} else if (down & KEY_X) {
			if (controlKey(row, col)) {
				controlSet(row, col, 0);
				changed = true;
			}
		} else if (down & KEY_Y) {
			state = RM_DEFAULTS;
		} else if (down & (KEY_B | KEY_START)) {
			open = false;
			if (changed)
				menuSaveOptions();
			return false;
		}
		break;
	case RM_WAIT: {
		if (down & KEY_START) {
			state = RM_LIST;
			break;
		}
		u32 k = pressed(down);
		if (!k)
			break;
		Control oc;
		int os;
		if (controlFind(k, &oc, &os) && oc != (Control)row) {
			// a button does one action: ask before taking it away
			wanted = k;
			fromC = oc;
			fromS = os;
			state = RM_TAKE;
		} else {
			put(row, col, k);
			state = RM_LIST;
		}
		break;
	}
	case RM_TAKE:
		if (down & KEY_A) {
			put(row, col, wanted);
			char s[64];
			snprintf(s, sizeof(s), tr("%s: no button there now"), controlName(fromC));
			if (!controlKey(fromC, 0) && !controlKey(fromC, 1))
				say(s);
			state = RM_LIST;
		} else if (down & (KEY_B | KEY_START)) {
			state = RM_LIST;
		}
		break;
	case RM_DEFAULTS:
		if (down & KEY_A) {
			controlsDefaults();
			changed = true;
			state = RM_LIST;
		} else if (down & (KEY_B | KEY_START)) {
			state = RM_LIST;
		}
		break;
	}
	return true;
}

// white with a black outline, like the menus' texts
static void text(const char *s, float x, float y, float sc, u32 color, u32 flags)
{
	C2D_Text t;
	C2D_TextParse(&t, textBuf, tr(s));
	C2D_TextOptimize(&t);
	u32 shadow = C2D_Color32(0, 0, 0, 220);
	for (int i = 0; i < 4; i++)
		C2D_DrawText(&t, C2D_WithColor | flags, x + (i & 1 ? 1 : -1), y + (i & 2 ? 1 : -1), 0.5f, sc, sc, shadow);
	C2D_DrawText(&t, C2D_WithColor | flags, x, y, 0.5f, sc, sc, color);
}

// the red of the options' "Mute Music" (its radial gradient: #FF5000 to #CC0000)
static void slotBox(float x, float y, float w, float h, bool picked, bool waiting)
{
	if (picked) {
		u32 top = C2D_Color32(255, 80, 0, 255), bottom = C2D_Color32(162, 0, 0, 255);
		if (waiting && (tick / 6) % 2)
			top = bottom = C2D_Color32(255, 34, 34, 255);
		C2D_DrawRectSolid(x - 1, y - 1, 0.5f, w + 2, h + 2, C2D_Color32(0, 0, 0, 255));
		C2D_DrawRectangle(x, y, 0.5f, w, h, top, top, bottom, bottom);
	} else {
		C2D_DrawRectSolid(x, y, 0.5f, w, h, C2D_Color32(255, 255, 255, 40));
	}
}

static void box(const char *line1, const char *line2, const char *line3)
{
	C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, 120));
	float x = 60, y = 78, w = 280, h = 84;
	C2D_DrawRectSolid(x - 2, y - 2, 0.5f, w + 4, h + 4, C2D_Color32(0, 0, 0, 255));
	u32 top = C2D_Color32(255, 80, 0, 255), bottom = C2D_Color32(162, 0, 0, 255);
	C2D_DrawRectangle(x, y, 0.5f, w, h, top, top, bottom, bottom);
	u32 white = C2D_Color32(255, 255, 255, 255);
	text(line1, 200, y + 10, 0.6f, white, C2D_AlignCenter);
	text(line2, 200, y + 32, 0.6f, white, C2D_AlignCenter);
	text(line3, 200, y + 58, 0.5f, C2D_Color32(255, 255, 160, 255), C2D_AlignCenter);
}

void remapDraw(void)
{
	if (!open)
		return;
	C2D_TextBufClear(textBuf);
	C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, 190));
	u32 white = C2D_Color32(255, 255, 255, 255);
	u32 grey = C2D_Color32(190, 190, 190, 255);
	text("Controls", 200, 6, 0.85f, C2D_Color32(255, 210, 40, 255), C2D_AlignCenter);
	text("Button 1", SLOT_X0 + SLOT_W / 2, 30, 0.45f, grey, C2D_AlignCenter);
	text("Button 2", SLOT_X0 + SLOT_W + SLOT_GAP + SLOT_W / 2, 30, 0.45f, grey, C2D_AlignCenter);
	for (int c = 0; c < CT_COUNT; c++) {
		float y = ROW_Y + c * ROW_H;
		text(controlName(c), NAME_X, y, 0.5f, c == row ? C2D_Color32(255, 230, 120, 255) : white, 0);
		for (int s = 0; s < CT_SLOTS; s++) {
			float x = SLOT_X0 + s * (SLOT_W + SLOT_GAP);
			bool picked = c == row && s == col;
			slotBox(x, y + 1, SLOT_W, ROW_H - 2, picked, picked && state == RM_WAIT);
			u32 k = controlKey(c, s);
			const char *n = picked && state == RM_WAIT ? "?" : k ? controlButtonName(k) : "-";
			text(n, x + SLOT_W / 2, y, 0.48f, k || picked ? white : grey, C2D_AlignCenter);
		}
	}
	if (flashTime > 0 && state == RM_LIST)
		text(flash, 200, 220, 0.47f, C2D_Color32(255, 140, 140, 255), C2D_AlignCenter);
	else
		text(state == RM_WAIT ? "Press a button      START: cancel" : "A: change   X: clear   Y: defaults   B: back",
		     200, 220, 0.47f, grey, C2D_AlignCenter);

	if (state == RM_TAKE) {
		char a[64], b[64];
		snprintf(a, sizeof(a), tr("%s is on %s."), controlButtonName(wanted), controlName(fromC));
		snprintf(b, sizeof(b), tr("Give it to %s instead?"), controlName(row));
		box(a, b, "A: yes      B: no");
	} else if (state == RM_DEFAULTS) {
		box("Put every button back", "as it was at first?", "A: yes      B: no");
	}
}
