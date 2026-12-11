#ifndef MESSAGE_H
#define MESSAGE_H

#include <citro2d.h>
#include <stdbool.h>

// shows the Star Coin message and pauses the game until it's closed
void messageShowStarCoin(const char *text);
bool messageActive(void);
// once per tick, even while the game is paused
void messageUpdate(u32 down);
void messageDraw(void);

#endif
