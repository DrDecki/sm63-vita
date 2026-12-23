// The game's buttons, and the actions they are given (controls.h)

#include <string.h>
#include "controls.h"
#include "lang.h"

// Circle Pad values go up to about 156; stay clear of the resting drift. Up and
// down want twice as much (doors, dives)
#define PAD_DEADZONE 40
#define CPAD_KEYS (KEY_CPAD_UP | KEY_CPAD_DOWN | KEY_CPAD_LEFT | KEY_CPAD_RIGHT)

#ifdef SM63_VITA
#define TABLE "CTL2"
#else
#define TABLE "CTL1"
#endif

const u32 controlButtons[] = {
	KEY_A, KEY_B, KEY_X, KEY_Y, KEY_L, KEY_R, KEY_ZL, KEY_ZR, KEY_SELECT,
	KEY_DUP, KEY_DDOWN, KEY_DLEFT, KEY_DRIGHT,
	KEY_CPAD_UP, KEY_CPAD_DOWN, KEY_CPAD_LEFT, KEY_CPAD_RIGHT,
};
const int controlButtonCount = sizeof(controlButtons) / sizeof(controlButtons[0]);
static const char *const buttonNames[] = {
#ifdef SM63_VITA
	"\1", "\2", "\3", "\4", "L", "R", "R-Stick ↓", "R-Stick ↑", "SELECT",
#else
	"A", "B", "X", "Y", "L", "R", "ZL", "ZR", "SELECT",
#endif
	"D-Pad Up", "D-Pad Down", "D-Pad Left", "D-Pad Right",
#ifdef SM63_VITA
	"L-Stick ↑", "L-Stick ↓", "L-Stick ←", "L-Stick →",
#else
	"C-Pad Up", "C-Pad Down", "C-Pad Left", "C-Pad Right",
#endif
};
static const char *const names[CT_COUNT] = {
	"Walk left", "Walk right", "Up (doors)", "Down (dive)",
	"Jump", "Spin", "Pound / read", "FLUDD", "Nozzle",
	"Zoom in", "Zoom out",
};

static u32 keys[CT_COUNT][CT_SLOTS];
static bool ready; // the defaults until options.bin is read
static int isNew = -1;

bool controlsNew3DS(void)
{
	if (isNew < 0) {
		bool n = false;
		APT_CheckNew3DS(&n);
		isNew = n;
	}
	return isNew;
}

const char *controlButtonName(u32 key)
{
	for (int i = 0; i < controlButtonCount; i++)
		if (controlButtons[i] == key)
			return tr(buttonNames[i]);
	return "-";
}

const char *controlName(Control c)
{
	return c < CT_COUNT ? tr(names[c]) : "";
}

static void need(void)
{
	if (!ready)
		controlsDefaults();
}

u32 controlKey(Control c, int slot)
{
	need();
	return keys[c][slot];
}

void controlSet(Control c, int slot, u32 key)
{
	need();
	keys[c][slot] = key;
}

bool controlFind(u32 key, Control *c, int *slot)
{
	need();
	for (int i = 0; i < CT_COUNT; i++)
		for (int s = 0; s < CT_SLOTS; s++)
			if (key && keys[i][s] == key) {
				*c = i;
				*slot = s;
				return true;
			}
	return false;
}

// the port's controls up to v1.0.1: walking on the Circle Pad, A and B jump, X
// spins, L takes the place of Z (ground pound, signs), R sprays like in Sunshine.
// The nozzles go round with one button, as SHIFT in the original (D-Pad Up). The
// original zooms with + and - (PAGE UP and PAGE DOWN): ZR and ZL, else the D-Pad
void controlsDefaults(void)
{
	ready = true;
	memset(keys, 0, sizeof(keys));
	keys[CT_LEFT][0] = KEY_CPAD_LEFT;
	keys[CT_RIGHT][0] = KEY_CPAD_RIGHT;
	keys[CT_UP][0] = KEY_CPAD_UP;
	keys[CT_DOWN][0] = KEY_CPAD_DOWN;
	keys[CT_JUMP][0] = KEY_A;
	keys[CT_JUMP][1] = KEY_B;
	keys[CT_SPIN][0] = KEY_X;
	keys[CT_POUND][0] = KEY_L;
	keys[CT_FLUDD][0] = KEY_R;
#ifdef SM63_VITA
	keys[CT_LEFT][1] = KEY_DLEFT;
	keys[CT_RIGHT][1] = KEY_DRIGHT;
	keys[CT_UP][1] = KEY_DUP;
	keys[CT_DOWN][1] = KEY_DDOWN;
	keys[CT_NOZZLE][0] = KEY_Y;
#else
	keys[CT_NOZZLE][0] = KEY_DUP;
#endif
	keys[CT_ZOOM_IN][0] = controlsNew3DS() ? KEY_ZR : KEY_DRIGHT;
	keys[CT_ZOOM_OUT][0] = controlsNew3DS() ? KEY_ZL : KEY_DLEFT;
}

u32 controlsHeld(void)
{
	u32 held = hidKeysHeld() & ~CPAD_KEYS;
	circlePosition cp;
	hidCircleRead(&cp);
	if (cp.dx < -PAD_DEADZONE)
		held |= KEY_CPAD_LEFT;
	if (cp.dx > PAD_DEADZONE)
		held |= KEY_CPAD_RIGHT;
	if (cp.dy < -PAD_DEADZONE * 2)
		held |= KEY_CPAD_DOWN;
	if (cp.dy > PAD_DEADZONE * 2)
		held |= KEY_CPAD_UP;
	return held;
}

bool controlOn(u32 held, Control c)
{
	need();
	return held & (keys[c][0] | keys[c][1]);
}

MarioInput controlsInput(int *zoom)
{
	u32 held = controlsHeld();
	MarioInput in = {
		.left = controlOn(held, CT_LEFT),
		.right = controlOn(held, CT_RIGHT),
		.jump = controlOn(held, CT_JUMP),
		.down = controlOn(held, CT_DOWN),
		.spin = controlOn(held, CT_SPIN),
		.pound = controlOn(held, CT_POUND),
		.fludd = controlOn(held, CT_FLUDD),
		.switchFludd = controlOn(held, CT_NOZZLE),
		.up = controlOn(held, CT_UP),
	};
	if (zoom)
		*zoom = controlOn(held, CT_ZOOM_IN) - controlOn(held, CT_ZOOM_OUT);
	return in;
}

static bool known(u32 key)
{
	if (!key)
		return true;
	for (int i = 0; i < controlButtonCount; i++)
		if (controlButtons[i] == key)
			return true;
	return false;
}

void controlsWrite(unsigned char *out)
{
	need();
	memcpy(out, TABLE, 4);
	out[4] = CT_COUNT;
	out[5] = CT_SLOTS;
	out[6] = out[7] = 0;
	unsigned char *p = out + 8;
	for (int c = 0; c < CT_COUNT; c++)
		for (int s = 0; s < CT_SLOTS; s++, p += 4) {
			u32 k = keys[c][s];
			p[0] = k;
			p[1] = k >> 8;
			p[2] = k >> 16;
			p[3] = k >> 24;
		}
}

// anything that doesn't read as a whole table (an older options.bin): the defaults
void controlsRead(const unsigned char *in, int len)
{
	controlsDefaults();
	if (len < 8 || memcmp(in, TABLE, 4) || in[5] != CT_SLOTS)
		return;
	int count = in[4] < CT_COUNT ? in[4] : CT_COUNT;
	if (len < 8 + in[4] * CT_SLOTS * 4)
		return;
	u32 got[CT_COUNT][CT_SLOTS];
	memcpy(got, keys, sizeof(got)); // actions added since keep their defaults
	const unsigned char *p = in + 8;
	for (int c = 0; c < count; c++)
		for (int s = 0; s < CT_SLOTS; s++, p += 4) {
			u32 k = p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24;
			if (!known(k))
				return;
			got[c][s] = k;
		}
	// a button on two actions (a damaged file): the defaults
	for (int i = 0; i < CT_COUNT * CT_SLOTS; i++)
		for (int j = i + 1; j < CT_COUNT * CT_SLOTS; j++)
			if (got[i / CT_SLOTS][i % CT_SLOTS] && got[i / CT_SLOTS][i % CT_SLOTS] == got[j / CT_SLOTS][j % CT_SLOTS])
				return;
	memcpy(keys, got, sizeof(keys));
}
