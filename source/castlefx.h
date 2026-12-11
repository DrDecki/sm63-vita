#ifndef CASTLEFX_H
#define CASTLEFX_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

// What the upper rooms of the castle do by code:
// - C-8: the two "Switch"es (the Lake Drain floods the room, the Basement Drain
//   empties it: _root.C8Switch), the water that rises or goes down 0.5 a tick,
//   and the three "Water PL" that float on it;
// - C-12: the clock's "Pendulum Code" (graphic = true: only drawn);
// - C-13: the hidden room at the top of the stairs: "inroom" zones, the cover
//   ("C-13 Front GFX Clip") that fades out and the block of Platforms frame 1
//   that goes away while Mario is in it, its music, and its zoom-in zone.
bool castleFxInit(const Room *room);
void castleFxExit(void);
// once per tick, after Mario; pound, spin, fludd: L, X, R (Z, X, SPACE) close the switches' messages
void castleFxUpdate(Mario *m, const MarioInput *in);
// in BackGFX (under Mario), and over the FrontGFX
void castleFxDraw(float camX, float camY);
void castleFxDrawFront(float camX, float camY);

// C-5's trap door starts open (back in the castle with a Bowser key)
extern bool castleFxTrapOpen;

#endif
