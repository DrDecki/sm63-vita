#ifndef SELECT_H
#define SELECT_H

#include <3ds.h>
#include <citro2d.h>

// the star select screen of Bob-omb Battlefield
// level: _root.Playinglevel, 1 for Bob-omb Battlefield, 9 for the first mini course
void selectOpen(int level);
// returns the star picked once the screen has faded out, -1 to quit, else 0
int selectUpdate(u32 keysDown);
// marioSheet: Mario standing below the stars
void selectDraw(C2D_SpriteSheet marioSheet);
// the star's name and description (_root.StarNameArray, StarDescArray)
const char *selectStarName(int star);
const char *selectStarDescription(int star);
// the course's name for _root.Playinglevel (1 to 11, 8: Bowser's Castle), NULL for the others
const char *selectCourseName(int level);
// Not in the original (asked for): X on the star select chooses whether the
// course starts with the nozzles already found in it (the original's way) or none
// the fade to black once a star is picked, 0 to 1
float selectBlackout(void);
bool selectWithNozzles(void);

#endif
