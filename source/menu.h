#ifndef MENU_H
#define MENU_H

#include <3ds.h>
#include <stdbool.h>

// The title screen and the menus before the game: "Title", then "Menu (Main
// Clip)" with Story (the four files), Extras and Options.

// loads the menu pictures; title: start from the title screen, else from the files
bool menuOpen(bool title);
// back from a Level Designer level: on the list of levels, with a line said ("": none)
bool menuOpenLevels(const char *say);
void menuClose(void);
// one tick (32 a second); returns the file picked (0 to 3) once the screen
// has faded out, MENU_LEVEL for a Level Designer level (ldmenuCode()), -1 to quit,
// else -2
#define MENU_LEVEL 4
// the Level Designer, on ldmenuSlot()'s level
#define MENU_EDIT 5
// the most Star Coins of a file (every one in debug mode): they open sets of tiles
int menuStarCoins(void);
int menuUpdate(u32 keysDown);
void menuDraw(void);
// the title screen is shown ("Press Start!")
// the black the menus are covered with now ("Star In", the fades), 0 to 1
float menuBlackout(void);
bool menuOnTitle(void);
// "Mute Music" and the language (lang.h), kept on the SD card
void menuLoadOptions(void);
void menuSaveOptions(void);

#endif
