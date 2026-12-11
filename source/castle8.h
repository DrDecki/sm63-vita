#ifndef CASTLE8_H
#define CASTLE8_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

// What Bowser's castle (course 8) does by code:
// - Bowser's keys ("8-Bowsers Keys", one in each of 8-3 to 8-6): _root.lvl8keyA
//   to D, kept until Mario leaves the course by 8-12's warps (not saved);
// - 8-2's cannon, up to the door of 8-7: its Platforms (frame 1) has a block
//   over it, gone (frame 2) once Mario has 2 keys; the cannon itself is locked
//   (cannonsetup = false) until then, its lid opens 12 frames after Mario comes
//   in with 2 keys, and stays open ("coindata", kept like the keys);
// - "8-2LockedCannonGFX" over it: gotoAndStop(keycount + 1);
// - "Triangle Dipping PL" (8-4, 8-9): platforms that bob up and down.
bool castle8Init(const Room *room);
void castle8Exit(void);
// once per tick, after Mario
void castle8Update(Mario *m);
// BC-1 to BC-3: the left side of the lava wall coming from the right, in room
// code x: the view's right side can't go past it (CamEdge)
bool castle8ViewRight(float *x);
// Mario (code coordinates, the middle of him) in the Edge's lava wall
bool castle8SideLavaHit(float x, float y);
// the keys, with the enemies
void castle8Draw(float camX, float camY);
// BC-3's towers, under everything in the room; BC-1's moving platforms (bcplat.c)
void castle8DrawBack(float camX, float camY);
// BC-2's and BC-3's moving platforms, at the bottom of FrontGFX
void castle8DrawFrontGFX(float camX, float camY);
// the cannon's locks (FrontGFX), over the front layer
void castle8DrawFront(float camX, float camY);
// the number of keys got (lvl8keyA to D)
int castle8Keys(void);

#endif
