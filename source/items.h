#ifndef ITEMS_H
#define ITEMS_H

#include <citro2d.h>
#include "room.h"
#include "mario.h"

// water bottles and nozzle boxes
bool itemsInit(const Room *room);
void itemsExit(void);
// camX, camY: the middle of the screen, in the original code's coordinates
void itemsUpdate(Mario *m, float camX, float camY);
void itemsDraw(float camX, float camY);

#endif
