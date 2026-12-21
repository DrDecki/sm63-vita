// The water of a room (its "<room>Water" clip): "Water Code" waves that Mario
// swims in. Coordinates are those of the ActionScript code.
#ifndef WATER_H
#define WATER_H

#include <3ds.h>
#include <stdbool.h>
#include "mario.h"

// a "Water Code" clip and its onClipEvent(load) settings
typedef struct {
	float m[6];          // a, b, c, d, tx, ty of the clip in the room
	short length, deep;  // WaterLength, WaterDeepness
	short polygons;
	float randomwave, strength;
	bool graphics;       // only for show: Mario doesn't stir it
	u8 r, g, b, a;       // how it's drawn
	bool gas;            // drawn, but not in "<room>Water": Mario doesn't swim in it (3-6's haze)
	bool straight;       // "LDWater": the points from 0 to WaterLength, not from 50 before to 50 after
} WaterDef;

typedef struct {
	const char *room;
	const WaterDef *defs;
	int count;
} RoomWater;

extern const RoomWater room_waters[];
extern const int room_water_count;

// an invisible clip that pushes Mario while he's in the water: his speed goes
// through groundFriction(speed, a, b), then gets d added, on each axis
typedef struct {
	float x0, y0, x1, y1;
	float xa, xb, xd, ya, yb, yd;
} WaterCurrent;

typedef struct {
	const char *room;
	const WaterCurrent *currents;
	int count;
} RoomCurrents;

extern const RoomCurrents room_currents[];
extern const int room_currents_count;

// the room's water, at rest
void waterLoad(const char *room);
void waterFree(void);
// the room's water clips moved by dy from where they are placed (C-8's
// "Water Code": _y = Y + 20, Y going from 0 up to -150)
void waterSetLevel(float dy);
// the waves move (simWave), while the game isn't paused, and the currents push Mario
void waterUpdate(Mario *m);
// _root.Course.Water.hitTest(x, y, true)
bool waterHit(float x, float y);
bool waterInRoom(void);
// drawn over Mario, under the FrontGFX; camX/camY: the view's corner in code coordinates
void waterDraw(float camX, float camY, float viewW, float viewH);
// "Med-Splash" and "WaterBubble", attached to the FrontGFX (drawn over it)
void waterSplash(float x, float y);
void waterBubble(float x, float y);
void waterDrawEffects(float camX, float camY);

#endif
