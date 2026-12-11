#ifndef PLATFORMS_H
#define PLATFORMS_H

#include "room.h"
#include "mario.h"

bool platformsInit(const Room *room);
// once per tick after Mario: they move, and carry him along
void platformsUpdate(Mario *m, float camX, float camY);
// _root.playpause: some platforms stop during a cutscene
void platformsPause(bool on);
void platformsDraw(float camX, float camY);

void platformsAddSwitched(const Room *room);
// _root.Course.BackGFX.gotoAndStop(frame): the platforms only on that frame come in
void platformsBackFrame(int frame);

// the Moving Green Platform placed at (x, y) (room coordinates from the origin):
// where it is now, and its currentspeedY (C-4H's elevators carry Toads)
bool platformsMovingGreen(float x, float y, float *nowY, float *speedY);

#endif
