#ifndef HUD_H
#define HUD_H

#include <citro2d.h>
#include "mario.h"

bool hudInit(void);
void hudExit(void);
// once per game tick, like the clips' onEnterFrame
void hudUpdate(void);
// the HP meter shows up again, as when a level starts
void hudReset(void);
void hudDraw(const Mario *m, int coins, float screenW, float screenH);
// the counters alone (Shines, Star Coins, coins, red coins, lives), faded, the
// coin at frame spin: the pause's copy of them
void hudDrawCounters(int coins, float screenW, float alpha, int spin);
// the head, "=" and the lives of "Life Lost Animation", around (cx, cy)
void hudDrawLifeLost(float cx, float cy, int lives);

#endif
