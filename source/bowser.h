#ifndef BOWSER_H
#define BOWSER_H

#include <stdbool.h>
#include "room.h"
#include "mario.h"

// Bowser's fights in 8-E2-2 and 8-16 (bowser.c)
bool bowserInit(const Room *room);
void bowserExit(void);
// Bowser's room: his atlases, loaded before the rest of the room
bool bowserPreload(const Room *room);
// in his room, the atlases that couldn't be loaded, tried again
bool bowserReload(void);
// out of his room for good (the debug teleport, Save & Exit): his atlases freed too
void bowserRelease(void);
void bowserUpdate(Mario *m, const MarioInput *in);
void bowserDraw(float camX, float camY);
// Mario's "DiveSpin" and "bosscinema" clips, drawn in his place
void bowserDrawMario(const Mario *m, float camX, float camY);
// the key in Mario's hand, while he holds it up
void bowserDrawKey(float x, float y, float scale);
// _root.Camcenter: Bowser, the middle of him and Mario, or the key coming down
bool bowserCamera(float *x, float *y);
// Bowser is in this room (his atlases loaded)
bool bowserOn(void);
// 8-16: Bowser out of HP for 12 frames, BackGFX's gotoAndStop("Ending") (once)
bool bowserTakeEnding(void);
// 8-E5-4: Bowser beaten 51 frames ago, once: the "BowserBattle2" film
bool bowserTakeBattle2(void);
// Controll = false: Mario landing before Bowser talks
bool bowserHoldMario(void);

#endif
