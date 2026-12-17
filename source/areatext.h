#ifndef AREATEXT_H
#define AREATEXT_H

#include <stdbool.h>
#include "rooms.h"
#include "mario.h"

// The area names ("HUD Area Text Clip", _root.AreaTextClipF): a red band with
// the name in the middle of the top of the screen, for about 3 seconds.

// StartChar(): _root.AreaTextAppear = true while Starnamenum is 0 (the castle),
// before the new room's own changes
void areaTextStartChar(void);
// the room's BackGFX calls, each on its frame (the room has just been loaded)
void areaTextRoom(const Room *r);
// _root.AreaTextClipF(txt): the clip, gone at once in a course after the first
// (AreaTextAppear false and Starnamenum not 0)
void areaTextCall(const char *txt);
void areaTextUpdate(const Mario *m);
void areaTextDraw(float screenW);
void areaTextClear(void);
// the last name asked for by a room, even one the clip didn't show (the bottom
// screen's band; not in the original), "" before the first
const char *areaTextPlace(void);
// the name a room's own BackGFX calls for (prefix > 0: the first call of a room
// whose id starts with the same prefix characters), NULL if none (the bottom screen)
const char *areaTextRoomName(const char *id, int prefix);

#endif
