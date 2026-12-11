#ifndef SLING_H
#define SLING_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

// The Sling Stars ("Sling Star BackGFX", with its front half in FrontGFX):
// Mario jumps or spins into one, it holds him, and the spin attack throws him.
bool slingInit(const Room *room);
void slingExit(void);
// once per tick, after Mario
void slingUpdate(Mario *m);
// the frame of the star's "trackclip" (sst1) while it carries Mario, else 0
int slingPathFrame(void);
// Mario comes back after a life lost ("Respawn"): 8-E5-3's and 8-13 to 8-15's paths
// don't take him (in 8-E5-3 he falls back to 8-E5-2)
void slingRespawn(void);
// the halves behind Mario (front = false) and over him
void slingDraw(float camX, float camY, bool front);
// while a star throws Mario it sets _root.CamXchange and CamYchange: where
// Mario is from the middle of the view. False the rest of the time.
bool slingCameraChange(float *x, float *y);
// _root.Camcenter = BackGFX.target1, at the end of C-13's path
bool slingCamera(float *x, float *y);

#endif
