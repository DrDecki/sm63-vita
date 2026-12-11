#ifndef AMBIENT_H
#define AMBIENT_H

#include "room.h"

// "Sound FX Clip": sounds heard near some places of a room, looping
void ambientInit(const Room *room);
void ambientUpdate(float camX, float camY);
void ambientSilence(void);
// the birds: their onEnterFrame doesn't look at PauseGame (main.c calls it while
// the pause menu is open too)
void ambientBirds(void);

#endif
