#ifndef ONEUP_H
#define ONEUP_H

#include <stdbool.h>
#include "room.h"
#include "mario.h"

// The 1-Up mushrooms ("1 Up Code"): one more life, taken for good in the course
// (_root["coindata"...]), like the coins.

bool oneupInit(const Room *room);
void oneupExit(void);
void oneupUpdate(const Mario *m);
void oneupDraw(float camX, float camY);

#endif
