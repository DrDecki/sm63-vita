#ifndef STARS_H
#define STARS_H

#include "room.h"
#include "mario.h"

// Shine Sprites, silver stars and hearts of a room
bool starsInit(const Room *room);
void starsExit(void);
void starsUpdate(Mario *m);
void starsDraw(float camX, float camY);
void starsDrawFront(float camX, float camY);
// Mario holding up a Shine, instead of marioDraw
void starsDrawMario(const Mario *m, float camX, float camY);
// a Shine was taken: Mario's "Star" clip plays, then the course ends
bool starsGetting(void);
// Bowser's key picked up: "Mario got Key", then the course ends the same way
void starsGetKey(Mario *m);
bool starsGetDone(void);
void starsReset(void);
// while a hidden Shine appears, the view centres on it (room coordinates of the
// original code)
bool starsCamera(float *x, float *y);
// the screen going black at the end of it, 0 to 1
float starsBlackout(void);

#endif
