#ifndef LDEDITOR_H
#define LDEDITOR_H

#include <3ds.h>
#include <stdbool.h>
#include <stddef.h>

// The Level Designer itself. What it can put in a level is the original's; its
// screens are the port's (asked for: made with the stylus as in Super Mario Maker,
// with the look of the original's designer). Bottom screen: the grid, the elements
// used last, the tools; top screen: the same place as the game shows it.

typedef struct {
	u32 down, held;
	int padX, padY;   // the Circle Pad, -160 to 160 (up above 0)
	bool touching;
	int touchX, touchY;
} EditorInput;

// slot: the level's file (ldstore.h), -1: a new one, code NULL then. coins: the
// most Star Coins of a file, which open sets of tiles. False: no memory, or a code
// that can't be read
bool ldeditorOpen(int slot, const char *code, size_t len, int coins);
void ldeditorClose(void);
// its pictures only: freed while the level is played
void ldeditorSleep(void);
bool ldeditorWake(void);

typedef enum { LDE_STAY, LDE_PLAY, LDE_LEAVE, LDE_SHARE } EditorResult;
EditorResult ldeditorUpdate(const EditorInput *in); // a frame
void ldeditorDrawTop(void);
void ldeditorDrawBottom(void);

// LDE_PLAY: the level's code, malloc'd
char *ldeditorCode(size_t *len);
int ldeditorSlot(void);
void ldeditorSay(const char *s);

#endif
