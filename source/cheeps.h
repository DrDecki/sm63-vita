#ifndef CHEEPS_H
#define CHEEPS_H

#include "room.h"
#include "mario.h"

// Cheep Cheeps
bool cheepsInit(const Room *room);
// camX, camY: the middle of the screen, in the original code's coordinates
void cheepsUpdate(Mario *m, float camX, float camY);
void cheepsDraw(float camX, float camY);

#endif
