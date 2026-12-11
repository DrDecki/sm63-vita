#ifndef SIGNS_H
#define SIGNS_H

#include <citro2d.h>
#include "room.h"
#include "mario.h"

bool signsInit(const Room *room);
void signsExit(void);
// once per tick, after Mario has moved
void signsUpdate(Mario *m, const MarioInput *in);
void signsDraw(float camX, float camY);
// _root.Camcenter while a sign is read, in the ActionScript coordinates
bool signsCamera(float *x, float *y);
// 8-E1-1's first sign holds Mario (no control) until he reads it
bool signsHoldMario(void);
// the message or picture being read, over everything
void signsDrawPopup(void);

// _root.PlayMessage() and StopMessage(): a cutscene's message box
void signsPlayMessage(const char *text);
void signsStopMessage(void);

#endif
