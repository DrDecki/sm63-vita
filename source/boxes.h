#ifndef BOXES_H
#define BOXES_H

#include <citro2d.h>
#include "room.h"
#include "mario.h"

// breakable boxes ("Breakable Orange Box")
bool boxesInit(const Room *room);
void boxesExit(void);
// camX, camY: the middle of the screen, in the original code's coordinates
void boxesUpdate(Mario *m, float camX, float camY);
void boxesDraw(float camX, float camY);

#endif
