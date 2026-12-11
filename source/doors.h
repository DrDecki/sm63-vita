#ifndef DOORS_H
#define DOORS_H

#include <stdbool.h>
#include "room.h"
#include "mario.h"

// The doors of the castle ("Main Door Clip"), drawn by the game so that they
// open, and Mario's animations for a door ("Door") and a painting ("Painting"),
// from tools/export_doors.py.

// the doors of the room; their pictures are loaded while it has some
void doorsInit(const Room *r);
void doorsExit(void);
// gotoAndPlay("play") on the door standing at (x, y), room pixels
void doorsOpen(int x, int y);
// Bowser's castle's doors ("8-Front Door Animation"): their frame, from 2 (closed)
// to 99 once opened; the sounds on frames 3 ("Door - Creak") and 78 ("BowserStep")
// a tick: the doors that play move on (the door closing sound on their frame 13)
void doorsUpdate(void);
// front: the doors the original puts in front of Mario ("walk=front")
void doorsDraw(int camX, int camY, bool front);

// Mario's own animations, drawn in his place: frame of "Mario (none) door" or
// "Mario (none) Painting", from his feet (camX, camY: the view in the original's
// coordinates, like marioDraw)
typedef enum { MARIO_ANIM_DOOR, MARIO_ANIM_PAINTING, MARIO_ANIM_PIPE, MARIO_ANIM_EXIT, MARIO_ANIM_UNLOCK,
               MARIO_ANIM_BIGDOOR } MarioAnim;
int doorsMarioFrames(MarioAnim a);
// the frame that comes after f: with FLUDD on, the scripts skip the frames where
// Mario turns ("if (_root.Fluddpow !== "") gotoAndPlay(_currentframe + 3)")
int doorsMarioNext(MarioAnim a, int f, bool fludd);
void doorsDrawMario(const Mario *m, MarioAnim a, int frame, float camX, float camY);
// the item Mario holds up while he unlocks a door (castleDoorFirstOpen), -1 none
void doorsUnlockItem(int item);

// loads the atlas if the room didn't (Mario's "Exit Painting" frames are in it)
void doorsNeedSheet(void);

#endif
