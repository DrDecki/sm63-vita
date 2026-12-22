#ifndef LDEDIT_H
#define LDEDIT_H

#include <stdbool.h>
#include <stddef.h>
#include "ldcode.h"

// The level being made in the Level Designer: its tiles and items, what the
// original's designer lets one do with them (DOMDocument's CreateLevelDesigner,
// "LDW - Info Grid Size"), undo and redo (not in the original), and the code it
// makes. No drawing and no buttons here.

typedef struct {
	int type, x, y;
	char odd[8]; // the type as it was written, when that is odd ("029", ldcode.h), else ""
	char *text; // its fields after the first three, as in the code ("" if none)
} LdeItem;

typedef struct {
	int w, h;
	uint16_t *tiles; // tiles[x * h + y]
	LdeItem *items;
	int itemCount;
	int music, background;
	char name[LD_MAX_TEXT + 1];
} LdeLevel;

// _root.EraseLevel(): 50x30, the ground, Mario's start, "My Level". A row
// of earth more than the original's (asked for): it left a gap under the ground
bool ldeNew(void);
LdError ldeLoad(const char *code, size_t len);
void ldeClose(void);
const LdeLevel *ldeLevel(void); // NULL when none is open
// changed since it was opened, or since ldeSaved()
bool ldeChanged(void);
void ldeSaved(void);
// GetCode(): malloc'd, NULL without memory
char *ldeCode(size_t *len);

// What goes between two ldeStep()s is undone at once (a drag of the stylus)
void ldeStep(void);
bool ldeUndo(void);
bool ldeRedo(void);

// a tile, or LD_EMPTY_TILE to erase; false out of the level or already there
bool ldeTile(int x, int y, int tile);
// every tile from one to another, as the stylus goes faster than the ticks
bool ldeTileLine(int x0, int y0, int x1, int y1, int tile);

// A new item with the settings the original gives it; its number, or -1: too many,
// or a "cut" (43) nearer than 600 pixels to an end or to another one. There is one
// start (1): placing it moves it.
int ldeAdd(int type, int x, int y);
bool ldeMove(int item, int x, int y); // not a cut
bool ldeDelete(int item);             // not the start
// a field from the fourth on (3...): letters that would break the code are escaped
// by the caller (ldeEscape); false if it can't be
bool ldeSet(int item, int field, const char *value);
// the field, at most size - 1 letters
void ldeGet(int item, int field, char *out, size_t size);
bool ldeTurns(int type); // ItemNumRotatable
bool ldeFlips(int type); // ItemNumFlippable

// Rows and columns added (or taken away, below 0) on each side; the items and the
// places doors and pipes lead to follow. False if the size can't be
bool ldeResize(int left, int top, int right, int bottom);
void ldeMusic(int n);
void ldeBackground(int n);
void ldeName(const char *utf8);
// a text for a field, as escape() writes it
void ldeEscape(const char *s, char *out, size_t size);

#endif
