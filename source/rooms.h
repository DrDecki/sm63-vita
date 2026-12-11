#ifndef ROOMS_H
#define ROOMS_H

#include "room.h"

// every room of the game that has been converted (rooms.c, from tools/export_rooms.py)
extern const Room rooms[];
extern const int room_count;

// a room as it looks for one star or once switches are pressed (other frames
// of its layers): same size and warps, some other tiles, maybe its own
// collision, its objects in the same order (the ones it hasn't are ENT_OTHER)
// and more after them. Used when the star picked is star (0: any) and
// (gameRoomState() & mask) == want; the first one that fits.
typedef struct {
	int star;
	int mask, want;
	Room room;
} StarRoom;
extern const StarRoom star_rooms[];
extern const int star_room_count;

// NULL if it isn't there; the star's variant of the room if the star picked has one
const Room *roomFind(const char *id);
// position in rooms[], what the game keeps per room data by; -1 if not found
int roomIndex(const Room *room);

#endif
