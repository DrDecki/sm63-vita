// Wind zones: invisible clips of a BackGFX that push Mario while his body
// touches them (tools/export_zones.py). Coordinates are those of the
// ActionScript code. Some are only on the BackGFX's frames before its stop()
// (first..last): the launchers that throw him up as he comes in from below
// (3-4 from 3-2, C-13...). Others move the room's respawn point (StartClip).
#ifndef ZONES_H
#define ZONES_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

enum {
	ZONE_AIR = 1,     // only while Char.air
	ZONE_SLOW = 2,    // only while yspeed <= 3
	ZONE_FAST = 4,    // the "else if": yspeed > 3
	ZONE_RISING = 8,  // only while yspeed < 0
	ZONE_ABOVE_M2 = 16, // only while yspeed > -2
	// a conveyor belt (M3-2, M3-3): while his feet touch it on the ground ("landon"),
	// Char._x += dx; the tick he leaves it, xspeed += dx
	ZONE_CONVEYOR = 32,
};

typedef struct {
	const char *room;
	float x0, y0, x1, y1;
	int flags;
	float gfA, gfB;          // yspeed = groundFriction(yspeed, gfA, gfB) when gfA > 0
	float dx, dy;            // then added to the speeds
	bool setX;               // xspeed = Math.random()*rx - ox
	float rx, ox;
	bool setY;               // yspeed = vy
	float vy;
	float power;             // _root.Power += power
	bool fall0;              // Char.fallcount = 0
	float grav;              // _root.gravity *= grav while he's in it (1: no change)
	int first, last;         // the BackGFX frames the clip is on (0, 9999: from the stop on)
	bool restart;            // StartClip moves to (sx, sy): where he comes back after a life lost
	float sx, sy;
	float gxA, gxB;          // xspeed = groundFriction(xspeed, gxA, gxB) when gxA > 0 (first)
} WindZone;

extern const WindZone wind_zones[];
extern const int wind_zone_count;

// also 6-6's start: Mario comes in flying (frame 1 of its BackGFX)
void zonesInit(const Room *room);
// once per tick, before Mario moves (the zones' enterFrame)
void zonesUpdate(Mario *m);

#endif
