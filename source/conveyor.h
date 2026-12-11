#ifndef CONVEYOR_H
#define CONVEYOR_H

// Tick Tock Clock's conveyor belts (M3-2, M3-3): only seen moving, they carry
// nothing (as in the original). Each piece steps its 32-frame stripe loop by
// its "speed" (4 unless set) every frame.

#include <stdbool.h>
#include "rooms.h"

bool conveyorInit(const Room *room);
void conveyorExit(void);
void conveyorUpdate(void);
void conveyorDraw(float camX, float camY);

#endif
