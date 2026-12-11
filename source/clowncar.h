#ifndef CLOWNCAR_H
#define CLOWNCAR_H

// 8-12 ("8-12 Bowser Clown Car Code" in FrontGFX): Bowser in his Clown Car.
// - once Mario has landed, two messages ("bosscinema"), then the "Boss Music";
// - the fight: the car floats and picks an attack every 64 - 2 diffcounter
//   frames (aicount 0 to 6): fireballs ("BowserFire1" in five colours, more of
//   them as it loses HP), a stomp when Mario is under it, flying to the other
//   side, Goombas and Bob-ombs thrown from the ceiling ("KamekTriangleAttack",
//   kamek.c) with a blue coin, and the fire breath: only then can Mario jump
//   on its head (3 HP);
// - "Hurt 2": the robot blows up, Bowser's messages, BackGFX on frame 2 (a
//   Sling Star, warp1 up to 8-13), then 3 (the pipe back to the castle, with
//   FrontGFX and Platforms on frame 2), the save screen, BowserKey3 and
//   lvl8keyE. With lvl8keyE already true, the room starts that way.
// Places are those of the ActionScript code (the room's origin at 0, 0, where
// BackGFX and FrontGFX are).

#include <stdbool.h>
#include "mario.h"
#include "room.h"

bool clowncarInit(const Room *room);
// its room (cinema.c in use)
bool clowncarOn(void);
void clowncarExit(void);
void clowncarUpdate(Mario *m, const MarioInput *in);
// BackGFX's fireballs (behind Mario)
void clowncarDraw(float camX, float camY);
// FrontGFX: the car, and the pipe once it's there
void clowncarDrawFront(float camX, float camY);
// _root.Camcenter while the car sets it (code coordinates)
bool clowncarCamera(float *x, float *y);
// _root.Controll = false: Mario landing before Bowser talks
bool clowncarHoldMario(void);
// BackGFX's frame (0 the fight, 1 the Sling Star and warp1, 2 the pipe)
int clowncarBackFrame(void);

#endif
