#ifndef CASTLE_H
#define CASTLE_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

// Peach's Castle between the courses: the paintings lead to their course
// ("1- Painting" in C-2: _root.gotoCourseSelect(1))

// starts a painting when Mario stands in front of it and Up is held;
// returns the course to go to once its animation is over, else 0
// a painting is there for Mario to jump into (it goes before a door under it)
bool castlePaintingHere(const Mario *m);
int castleUpdate(Mario *m, bool up);
// a painting that starts its course right away (StartNewCourse, no star
// select) returns PAINTING_DIRECT + its Shine; castleDirectRoom() names the room
#define PAINTING_DIRECT 1000
// C-4's paintings: _root.StartLevelDesigner(num), the Level Designer's menu
#define PAINTING_LEVELS 2000
const char *castleDirectRoom(int course);
bool castlePainting(void);
// the course of the painting Mario is jumping into, 0 for none
int castlePaintingCourse(void);
// white over the screen while Mario jumps in
float castleWhiteout(void);
// frame of "Mario (none) Painting" while he jumps in, else -1 (he is hidden then)
int castleMarioFrame(void);
// the painting the camera centers on (room coordinates), while Mario jumps in
bool castleCamera(float *x, float *y);
// the painting's white flash (camX, camY: the view in room coordinates)
void castleDrawFlash(float camX, float camY, bool live);
void castleReset(void);
// where Mario comes back after getting a star (_root.PaintingPosition)
void castlePaintingPosition(int course, const char **room, float *x, float *y);

// locked doors (doorlockfunction): false while the player hasn't got enough
// Shine Sprites or Star Coins for the door with these settings
bool castleDoorUnlocked(const char *params);
// Up in front of the door at (x, y) (room pixels): if it is locked, shows why
// and returns true
bool castleDoorLocked(const Room *r, float x, float y, Mario *m);
// port: a door to a room not in the port yet: Mario reads why (x: from the room origin)
void castleDoorMessage(const char *text, float x, Mario *m);
// Boo's Mansion's doors locked for the star played: -1 if not, else the lock's
// picture (keytype - 1), -2 for none
int castleMansionLock(const Room *r, const RoomEntity *e);
// A locked door opened for the first time: marks _root.DoorOpenedArray[n] and
// returns true (Mario plays "UnlockDoor" before going in); *item: the door's
// "unlockitem" (_root.heldItemObtained, held up), DOOR_ITEM_* or -1 for none
bool castleDoorFirstOpen(const Room *r, float x, float y, int *item);
// once per tick: the message of a locked door (z: L, the original's Z key)
void castleDoorsUpdate(Mario *m, bool z);
// C-13's endless staircase (TotalStars < 32, or Luigi): its music, and the loop that
// takes Mario 240 pixels back down the stairs; true when he was moved (the view
// goes with him: camX - 240, camY + 240)
bool castleEndlessStairs(Mario *m);
// "Mario Exit Painting": back in the castle with a Shine
// EXIT_SAVE: open the SaveMessage; EXIT_WARP: changecourse to 8-E3-1 (after Bowser's key)
typedef enum { EXIT_NONE, EXIT_PLAYING, EXIT_HIGHSCORES, EXIT_SAVE, EXIT_WARP } CastleExit;
void castleExitStart(bool oldStar);
// LastItemGot == "BowserKey1": Mario jumps out of C-5's trapdoor with the key
void castleExitStartKey(void);
// LastItemGot == "Exit": out of the painting after the pause menu's Exit
void castleExitStartExit(void);
void castleExitStartGameOver(void);
// once a tick while it plays (z: L, the original's Z key); EXIT_HIGHSCORES: open
// the Highscores Screen, then call castleExitResume() once it's done
CastleExit castleExitUpdate(Mario *m, bool z);
void castleExitResume(void);
void castleExitReset(void);
// its frame, -1 when it isn't playing (Mario is drawn from it then)
int castleExitFrame(void);
// "Mario Bowser Key 1 Warp Clip" (blendMode invert), over the room and Mario
void castleKeyWarpDraw(const Mario *m, float camX, float camY);

#endif
