#ifndef ORB_H
#define ORB_H

#include "room.h"
#include "mario.h"

// the Shine Sprite Orb (room C-4) and the dark masks of C-4 and C-4H
void orbInit(const Room *room);
void orbUpdate(const Mario *m);
// with the BackGFX (behind Mario), and with the FrontGFX (over him)
void orbDrawBack(float camX, float camY);
void orbDrawFront(const Mario *m, float camX, float camY);

#endif
