#ifndef COINS_H
#define COINS_H

#include <citro2d.h>
#include "room.h"
#include "mario.h"

bool coinsInit(const Room *room);
void coinsExit(void);
// once per tick, after Mario has moved
void coinsUpdate(Mario *m);
void coinsDraw(float camX, float camY);
// the spinning coin next to the counter, at screen coordinates
void coinsDrawIcon(float x, float y);
// the same at a frame of its own (the pause's counters: the game is stopped)
void coinsDrawIconFrame(float x, float y, int tick, float alpha);
// the bottom screen's: the same spinning coin, scaled, and its picture now
void coinsDrawIconScaled(float x, float y, float scale);
int coinsIconFrame(void);
// _root.Coins
int coinsCollected(void);
// a coin that bounces out of a defeated enemy, at the original code's coordinates
void coinsDrop(float x, float y);
// the same with its own starting speed (boxes throw their coins around)
void coinsDropSpeed(float x, float y, float xspeed, float yspeed);
// a blue one (Kamek's BlueCoinSummon)
void coinsDropBlue(float x, float y);

#endif
