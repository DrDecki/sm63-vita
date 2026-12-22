#ifndef LDLEVEL_H
#define LDLEVEL_H

#include <stdbool.h>
#include <stddef.h>
#include "ldcode.h"
#include "mario.h"
#include "room.h"

// Playing a Level Designer level (_root.PlayLevelDesignerLevel): the level read
// from a code (ldcode.h) becomes a room, "LevelDesigner<n>", made of its tiles,
// its items given to the port's own objects, and its ways out. An item 43 cuts
// the level in sections: each is a room of its own, as in the original.
//
// The code comes from outside (typed, a QR code, a file): everything taken from
// it is bounded here, and the objects' settings are written by this file from
// numbers and known words only, never copied from the code.

#define LD_ROOM "LevelDesigner"
// first letter of a sign's text that is only words (signs.c)
#define SIGN_LITERAL 1

// reads the code and gets ready to play it; the last level is let go (not while
// one of its rooms is up)
LdError ldOpen(const char *code, size_t len);
void ldClose(void);
// the level's name, "" if none
const char *ldName(void);

// where it starts (TestLevel): the room, and Mario in it
bool ldStart(const char **id, float *x, float *y, int *facing);
// the room of that id, built if need be; NULL when it isn't one of the level's
const Room *ldRoomFind(const char *id);
bool ldRoomThere(const char *id); // without building it: only the last one found is kept
bool ldIs(const Room *r);

// its songs (LDMusic), NULL when it has none
void ldSongs(const char **intro, const char **repeat);

// The room worldLoad() has just started (NULL: another one): its atlases
bool ldEnter(const Room *r);
// a level's room is up
bool ldOn(void);

// collision, in the original's coordinates (collision.c)
bool ldSolid(float x, float y, bool passInvisible);
bool ldSemi(float x, float y);
bool ldIce(float x, float y);
bool ldLava(float x, float y);
bool ldInvisible(float x, float y);
// a breakable box is there or broken (boxes.c); (x, y) is the box's own point
void ldSetBox(float x, float y, bool on);

// CamEdge and Edge, in room pixels (edges.c)
bool ldCamEdge(float x, float y);
bool ldFall(float x, float y);

// what the backgrounds are moved by at the start (xdiff, ydiff)
void ldBackgroundShift(float *x, float *y);

// coins and such already taken (_root["coindata"...]), by entity of the room
bool ldTaken(const Room *r, int entity);
void ldTake(const Room *r, int entity);

// its water, for water.c: WaterDef[count]
const void *ldWaters(const char *room, int *count);

// the switch: _root.OrangeBlockPLCount = 32 * Tduration
void ldSwitchOn(float seconds);
bool ldSwitchRunning(void);

// the Shine waits for the level's red coins or silver stars
bool ldShineShows(void);

// a tick: the switch's timer, and the speed Mario starts with (LDount == 6)
void ldUpdate(Mario *m);
// LDI_BACK..: the tiles and items of one of the two layers
void ldDraw(int layer, int camX, int camY, int viewW, int viewH);

// what the level asks for that the port doesn't have (for the inventory and the
// tests): the number of items left out
int ldSkipped(void);

// song n, for the editor
void ldSong(int n, const char **intro, const char **repeat);
// background n's picture on a layer (room.h's BG_...), NULL: none; for the editor
const RoomBackground *ldBackground(int n, int layer);

#endif
