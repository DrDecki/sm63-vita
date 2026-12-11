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

#endif
