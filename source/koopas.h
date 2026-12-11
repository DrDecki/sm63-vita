#ifndef KOOPAS_H
#define KOOPAS_H

#include "room.h"
#include "mario.h"

// Koopas, Shy Guys and butterflies
bool koopasInit(const Room *room);
// camX, camY: the middle of the screen, in the original code's coordinates
void koopasUpdate(Mario *m, const MarioInput *in, float camX, float camY);
// _root.playpause
void koopasPause(bool on);
void koopasDraw(float camX, float camY);

void koopasAddSwitched(const Room *room);

#endif
