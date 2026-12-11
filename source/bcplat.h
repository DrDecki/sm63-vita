#ifndef BCPLAT_H
#define BCPLAT_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

// The platforms of Bowser's castle escape (BC-1 to BC-3) that turn and fall by
// their own code (tools/export_bcplat.py): the rooms' tiles and masks leave them
// out, their grounds are collision shapes that carry Mario round. Called by
// castle8.c.
bool bcplatInit(const Room *room);
void bcplatExit(void);
// once per tick, after Mario
void bcplatUpdate(Mario *m);
// the pictures in BackGFX (front false: BC-1) or in FrontGFX (front true: BC-2, BC-3)
void bcplatDraw(float camX, float camY, bool front);

#endif
