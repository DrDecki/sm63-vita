// The wind and fog puffs of Tall Tall Mountain and 9-05 (FrontGFX): "9-05 Wind
// Clip", "6-3 Upwind Fast", "6-3 Downwind", "9-05 Sideways Wind", "Cloud Fog
// Animation", and 1-3's "1- Moving Clouds" (puffs_table.h, tools/export_puffs.py).
#ifndef PUFFS_H
#define PUFFS_H

#include "room.h"
#include "mario.h"

typedef enum { PUFF_WIND, PUFF_UP, PUFF_DOWN, PUFF_SIDE, PUFF_FOG, PUFF_STREAKS } PuffKind;

typedef struct {
	const char *room;
	PuffKind kind;
	float x, y;         // in FrontGFX, from the room's origin
	signed char facing; // -1: _xscale -100
	short start;        // onClipEvent(load) gotoAndPlay(random(start) + 1); -1: none
	short base, range;  // its size, random(range) + base (percent)
} PuffDef;

void puffsInit(const Room *room);
void puffsUpdate(const Mario *m);
void puffsDraw(float camX, float camY);

#endif
