#ifndef C13BG_H
#define C13BG_H

#include <stdbool.h>
#include "mario.h"

// C-13's sling star cinema: "C-13 BG" (_root.BGCourse.BG.play(), from frame 64
// of "C-13 Sling Star Path") and "C-13 Far BG" (_root.FarBackground.play()).

// "C-13FarBG"'s pillars (drawn by c13bgDraw), loaded with it
bool c13bgPillars(bool on);
// BG.play(); false if its pictures couldn't be loaded
bool c13bgStart(void);
void c13bgStop(void);
bool c13bgPlaying(void);
// a tick; true once the clip has reached its changecourse to "8-1" (frame 275)
bool c13bgUpdate(const Mario *m);
// _alpha of the room's BackGFX and FrontGFX ("C-13 Sling Star Path" frame 106 on)
float c13bgRoomAlpha(void);
// how far the tiles of a background (BG_FAR...) are moved down
float c13bgTilesY(int bg);
// what the clips draw on a background, behind its tiles (over false) or over
// them; (ox, oy): the clip's origin on the screen
void c13bgDraw(int bg, bool over, float ox, float oy);

#endif
