#ifndef CONTROLS_H
#define CONTROLS_H

#include <3ds.h>
#include <stdbool.h>
#include "mario.h"

// Not in the original (asked for): the game's controls can be given to other
// buttons, from Options (on the title's menus and in the pause menu). START
// stays on the pause menu and the menus keep their own buttons.
// Each action has two places for a button; a button does one action at most.

typedef enum {
	CT_LEFT, CT_RIGHT, CT_UP, CT_DOWN,
	CT_JUMP, CT_SPIN, CT_POUND, CT_FLUDD, CT_NOZZLE,
	CT_ZOOM_IN, CT_ZOOM_OUT,
	CT_COUNT
} Control;
#define CT_SLOTS 2

// the buttons, as bits of hidKeysHeld() (the Circle Pad's as KEY_CPAD_*)
extern const u32 controlButtons[];
extern const int controlButtonCount;
const char *controlButtonName(u32 key);
const char *controlName(Control c);

// the buttons of an action (0: none)
u32 controlKey(Control c, int slot);
void controlSet(Control c, int slot, u32 key);
// the action and place a button is on (false: none)
bool controlFind(u32 key, Control *c, int *slot);
void controlsDefaults(void);
bool controlsNew3DS(void); // ZL and ZR

// the buttons held now, the Circle Pad read with the dead zones the game used
u32 controlsHeld(void);
bool controlOn(u32 keys, Control c);
// Mario's input; zoom: +1 zoom in held, -1 zoom out, 0 neither (or both)
MarioInput controlsInput(int *zoom);

// options.bin after the "Mute Music" byte
#define CONTROLS_SAVE_SIZE (8 + CT_COUNT * CT_SLOTS * 4)
void controlsWrite(unsigned char *out);
void controlsRead(const unsigned char *in, int len);

#endif
