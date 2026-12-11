#ifndef CANNON_H
#define CANNON_H

#include "room.h"
#include "mario.h"

bool cannonsInit(const Room *room);
void cannonsUpdate(Mario *m, const MarioInput *in);
void cannonsDraw(float camX, float camY);
// 9-03-2: cannonsetup = true (its switch): the lid opens; the cannon floats (_y)
void cannonsSetup(void);
void cannonsFloat(float y);
// _root.Camcenter = the cannon while its lid starts opening (code coordinates)
bool cannonsCamera(float *x, float *y);

#endif
