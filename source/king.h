#ifndef KING_H
#define KING_H

#include "room.h"
#include "mario.h"

// King Bob-omb, the boss of star 1 (his own atlas is loaded with his room)
bool kingInit(const Room *room);
void kingExit(void);
void kingUpdate(Mario *m, const MarioInput *in);
void kingDraw(float camX, float camY);
void kingDrawShockwaves(bool front, float camX, float camY);
// the shockwaves of a landing (also Bowser's, difficulty 2 and up)
void kingAddShockwave(float x, float y);
bool kingFighting(void);
// for the bottom screen
const char *kingStatus(void);
bool kingPosition(float *x, float *y);

#endif
