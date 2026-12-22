#ifndef MINIFX_H
#define MINIFX_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

// What the mini courses' rooms do by code:
// - M1-2: the four sand clips of its FrontGFX ("Sand Clip" and "Sand Clip 2"),
//   which scroll forever; the BackGFX zones that slow Mario down in the sand,
//   make him dive down the icy slope, and move where he starts again after a
//   fall (StartClip to restart2, restart3).
// - Tall Tall Mountain: its waterfalls, which fill FLUDD up.
void miniFxInit(const Room *room);
// once per tick, after Mario
void miniFxUpdate(Mario *m);
// under Mario (Tall Tall Mountain's waterfalls of BackGFX)
void miniFxDrawBack(float camX, float camY);
// M2-2's fence, over what is on BackGFX, under Mario
void miniFxDrawFence(float camX, float camY);
// under the FrontGFX's other layers, over Mario
void miniFxDrawFront(float camX, float camY);

#endif
