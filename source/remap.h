#ifndef REMAP_H
#define REMAP_H

#include <3ds.h>
#include <stdbool.h>

// Not in the original (asked for): the "Controls" screen of Options, on the
// title's menus and in the pause menu. A picks an action's place, then the next
// button pressed goes there (taken from another action after a yes); X clears
// the place, Y puts every button back as it was, B goes back. Saved in
// options.bin when it closes (menuSaveOptions).

void remapOpen(void);
bool remapActive(void);
// one tick (32 a second); false once it has closed
bool remapUpdate(u32 down);
// over the whole top screen
void remapDraw(void);

#endif
