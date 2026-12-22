#ifndef BOTTOM_H
#define BOTTOM_H

#include <3ds.h>
#include <citro2d.h>
#include <stdbool.h>
#include "mario.h"

// The bottom screen (not in the original, which has one screen): pictures
// drawn with citro2d on the ground of the menus, and in a course a HUD with
// what the pause menu shows (the course and the star, its Star Coins, the
// nozzles, which can be touched to put one on, the silver stars, red coins,
// coins and the course's record). The console (debug screen, errors) takes
// the screen back while the debug menu is on, and for a few seconds after an
// error.

typedef enum {
	BOTTOM_GROUND, // the ground alone (menus, films)
	BOTTOM_TITLE,  // the title: "Press Start!", the version and the build
	BOTTOM_WHITE,  // the star select: white, like the top screen
	BOTTOM_HUD,    // in a course
	BOTTOM_BLACK,  // black (the preloader, the disclaimer and the logo)
} BottomScreen;

// after C2D_Prepare() and consoleInit(GFX_BOTTOM)
bool bottomInit(void);
// the console instead of the pictures (the debug screen)
void bottomUseConsole(bool on);
// the console is on the screen: cprintf() and consoleClear() can write to it
bool bottomConsole(void);
// consoleClear(), only while the console is on the screen
void bottomClear(void);
// inside C3D_FrameBegin / C3D_FrameEnd; nothing while the console is shown.
// m: Mario in a course (BOTTOM_HUD), else NULL
void bottomDraw(BottomScreen s, const Mario *m);
// instead of bottomDraw(): the screen is the caller's to draw this frame (the Level
// Designer); false while the console is on it
bool bottomBegin(void);
// before bottomDraw(): the top screen's cover this frame, black and white (0 to
// 1), shown over the bottom screen too (it fades in more slowly when the top
// screen jumps from covered to clear)
void bottomCover(float black, float white);
// in a course, not paused: a nozzle box touched puts that nozzle on
void bottomTouch(Mario *m, u32 down);

#endif
