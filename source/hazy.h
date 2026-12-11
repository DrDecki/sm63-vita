#ifndef HAZY_H
#define HAZY_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

// What Hazy Maze Cave's rooms do by code:
// - _root.HazymazeCaveSongChange(a): the loop switches between "HazyMazeCave-Rock"
//   (0) and "HazyMazeCave-Haze" (1) where it is, and the power-ups end: 3-3's
//   BackGFX (Mario lower than 1600: Haze, higher: Rock, only without a power-up),
//   and the warps between 3-5 and 3-6;
// - 3-6's toxic gas ("Hazy Maze Cave - Haze"): a point of health every 48 ticks
//   in it, without the metal cap;
// - 3-2's "Cave-in" and its ground, there for the first two stars;
// - 3-5's "Carpet": a Rainbow Carpet that follows its guide once Mario is on it;
// - 3-3's "Water PL": planks that float on the lake;
// - 3-8's BackGFX, frame 0: the view goes to the Shine for 150 ticks (game held)
//   before the room starts.
bool hazyInit(const Room *room);
void hazyExit(void);
// once per tick, after Mario
void hazyUpdate(Mario *m);
// _root.Camcenter = the Shine at the start of 3-8
bool hazyCamera(float *x, float *y);
// how fast the camera goes meanwhile (its moves divided by div, at most maxStep)
bool hazyCameraSpeed(float *div, float *maxStep);
// in the BackGFX, under the objects
// tick: how far the next tick is (0 to 1), as Mario is drawn
void hazyDraw(float camX, float camY, float tick);

#endif
