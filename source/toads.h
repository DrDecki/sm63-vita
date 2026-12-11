#ifndef TOADS_H
#define TOADS_H

#include <stdbool.h>
#include "room.h"
#include "mario.h"

// Talking Toads ("Toad Main Clip"). Standing by one shows a "Z" over it; Z
// (L here) starts its messages, shown at the bottom of the screen by the
// HUD's "Toad Message Clip" (_root.ToadMessage), Z again for the next one.
// What each Toad says, and whether it's there at all, comes from its
// onClipEvent(load), written out in toads.c.

bool toadsInit(const Room *room);
void toadsExit(void);
// once per tick, after Mario has moved
void toadsUpdate(Mario *m, const MarioInput *in);
void toadsDraw(float camX, float camY);
// the message box, over everything
void toadsDrawMessage(void);
// _root.Camcenter: the Toad talking, in the room's coordinates
bool toadsCamera(float *x, float *y);

#endif
