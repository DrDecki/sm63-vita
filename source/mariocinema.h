#ifndef MARIOCINEMA_H
#define MARIOCINEMA_H

#include "mario.h"

// "bosscinema" outside Bowser's fights (Bowser's atlas has its own copy)
void marioCinemaDraw(const Mario *m, float camX0, float camY0);

// Luigi's own clips of the boss fights (luigiboss_sprites.h, loaded when first needed):
// frame of "Luigi Grab Spin" (grab) or "Luigi Boss Cinema", at his feet on the screen
// (his charClip isn't moved up like Mario's), turned with facing
void luigiBossDraw(bool grab, int frame, float x, float y, float facing);

#endif
