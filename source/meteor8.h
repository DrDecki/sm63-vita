#ifndef METEOR8_H
#define METEOR8_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

// The meteors of 8-13 to 8-16 and BC-1 to BC-3 ("8-Randomized Metoer", 8 to 16 a
// room): each falls from 500 to 1000 above the course's origin, around it, towards
// where Mario was, hurts him (1 HP) unless he is in a Sling Star or Bowser's Jump
// Spin, and explodes on him or after 100 to 1100 frames, leaving three bits; then
// a new one starts.
bool meteor8Init(const Room *room);
void meteor8Exit(void);
void meteor8Update(Mario *m);
void meteor8Draw(float camX, float camY);
// the small meteors of 8-13 to 8-15's backgrounds ("8-13BG", "8-14BG", "8-15BG"),
// drawn by world.c with the "Background" layer, whose clip is at (ox, oy) on the screen
bool meteor8BgOn(void);
void meteor8DrawBg(float ox, float oy);

#endif
