#ifndef TRAP_H
#define TRAP_H

#include <stdbool.h>
#include "room.h"
#include "mario.h"

// Bullies, Thwomps and 8-E2-1's Thwomp Elevator (trap.c)
bool trapInit(const Room *room);
void trapExit(void);
// frees its pictures (kept from room to room): back to the title
void trapRelease(void);
// 4-10's Switches of King Boo's fight (BackGFX frame 3), "switch=1" in rooms.c
void trapAddSwitched(const Room *room);
// 9-08: BackGFX's frame n brings its Big Bully; FrontGFX's frame n changes its launchers
void trapAddFrame(const Room *room, int n);
void trapFrontFrame(const Room *room, int n);
void trapPause(bool on);
void trapUpdate(Mario *m, const MarioInput *in, float camX, float camY);
void trapDraw(float camX, float camY);
// _root.Camcenter = the Big Bully, while it talks
bool trapCamera(float *x, float *y);

#endif
