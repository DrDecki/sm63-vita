#ifndef LDCODE_H
#define LDCODE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Level Designer codes, the format of the original (GetCode / LoadCourseFromCode):
//   <w>x<h>~<tiles>~<items>~<music>~<background>~<name>
// A code is only data: nothing in it is ever run. Everything is checked
// against fixed limits before anything is allocated, so a code made to break
// the reader (huge sizes, endless repeats, long texts) is refused.

#define LD_EMPTY_TILE 100
#define LD_MIN_W 24
#define LD_MIN_H 16
#define LD_MAX_W 999
#define LD_MAX_H 999
#define LD_MAX_CODE (4u << 20)   // bytes
#define LD_MAX_ITEMS 8000
#define LD_MAX_FIELDS 32         // per item
#define LD_MAX_TEXT 256          // the name, after unescape
#define LD_MAX_SIGN 1000         // a sign's text
#define LD_MAX_TILE 1023

typedef enum {
	LD_OK = 0,
	LD_ERR_EMPTY,
	LD_ERR_TOO_LONG,
	LD_ERR_SECTIONS,   // not 6 parts split by '~'
	LD_ERR_SIZE,       // "<w>x<h>" missing or out of range
	LD_ERR_TILES,      // bad character, bad repeat count
	LD_ERR_ITEMS,      // too many items or fields
	LD_ERR_MEMORY,
} LdError;

typedef struct {
	int type;          // field 0
	// field 0 isn't written as the number is ("029", "05"): the original compares
	// it as text for all it makes of an item but its picture and its ground
	bool odd;
	float x, y;        // fields 1 and 2
	int first, count;  // its fields in LdLevel.fields (field 0 included)
} LdItem;

typedef struct {
	int w, h;          // in 32 px tiles
	uint16_t *tiles;   // w * h, column by column: tiles[x * h + y]
	LdItem *items;
	int itemCount;
	char **fields;     // every item's fields, raw text (pointers into text)
	int fieldCount;
	char *text;        // the item section, copied and cut at ',' and '|'
	int music, background;
	char name[LD_MAX_TEXT + 1];
	int badTiles;      // tile numbers past LD_MAX_TILE, read as empty
} LdLevel;

LdError ldParse(const char *code, size_t len, LdLevel *out);
void ldFree(LdLevel *l);
const char *ldErrorText(LdError e);

static inline int ldTile(const LdLevel *l, int x, int y)
{
	if (x < 0 || y < 0 || x >= l->w || y >= l->h)
		return LD_EMPTY_TILE;
	return l->tiles[x * l->h + y];
}

// an item's field i as text ("" past its last field) or as a number (Number():
// 0 for text that isn't one, like "Right")
const char *ldField(const LdLevel *l, const LdItem *it, int i);
float ldFieldNum(const LdLevel *l, const LdItem *it, int i);

// Flash's unescape(): %XX and %uXXXX to UTF-8, at most `size` - 1 bytes, control
// characters dropped (a CR, Flash's end of a line, is '\n'). Returns the length written.
size_t ldUnescape(const char *s, size_t n, char *out, size_t size);

// Back to a code, as GetCode() writes it. Returns a malloc'd string, NULL on failure.
char *ldWrite(const LdLevel *l);

#endif
