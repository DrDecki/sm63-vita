#ifndef HINTS_H
#define HINTS_H

#include <stdbool.h>
#include "room.h"
#include "mario.h"

// when a hint zone works
typedef enum {
	HINT_ALWAYS,
	HINT_WALL,      // while 8-E1-1's wall is up (Platforms on frame 1)
	HINT_NO_STAR,   // TotalStars <= 0 and Star[39] false
} HintCond;

// a zone that shows _root.TextHint while Mario's body touches it,
// in the ActionScript coordinates
typedef struct {
	const char *room;
	float x0, y0, x1, y1;
	HintCond cond;
	const char *text;   // HTML, as in the original
} Hint;

extern const Hint hints[];
extern const int hint_count;

void hintsInit(const Room *room);
// once per tick, after Mario has moved
void hintsUpdate(const Mario *m);
// _root.TextHint, at the top left of the screen
void hintsDraw(void);
// _root.TextHint set by an object's code (NULL for ""), and what it is now
void hintsSet(const char *text);
const char *hintsGet(void);

#endif
