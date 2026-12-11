#ifndef SHEETS_H
#define SHEETS_H

#include <citro2d.h>

// A room's atlas: loaded when the room needs it, freed when the next room
// doesn't. They used to be kept until worldFree(), which only films, menus and
// lost lives call: going from room to room (doors, the debug list) they piled
// up in linear memory until the game crashed. False if it's needed and missing
bool sheetKeep(C2D_SpriteSheet *sheet, bool need, const char *path);

#endif
