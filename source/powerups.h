#ifndef POWERUPS_H
#define POWERUPS_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

// The power-up stars ("Rainbow Star": the wing cap) and _root.PowerTimer.
bool powerupsInit(const Room *room);
void powerupsExit(void);
// once per tick
void powerupsUpdate(Mario *m);
void powerupsDraw(float camX, float camY);
// StartChar with resetmusic: the power-up is lost
void powerupsReset(void);
// the wings on Mario's cap are shown (the timer blinks them in its last 5 s)
bool powerupsWingsVisible(void);
bool powerupsInvisibleShown(void);
bool powerupsMetalShown(void);
int powerupsGlow(void); // 0 none, 1 blue (the star), 2 white (the star and the metal cap)

bool powerupsAddStars(const Room *room, bool switched);
// debug: power-up 0 WingCap, 1 Invisible, 2 Metal, 3 Invincible, for 30 s
void powerupsGive(int k);

#endif
