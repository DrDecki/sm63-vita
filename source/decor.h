// Scenery that moves by itself (tools/export_decor.py draws its pictures):
// - the castle's flags ("Castle Flag Animation", Castle and C-O), left out of the
//   rooms' tiles: 4 pictures of 3 frames each, most from a frame at random
//   (their onClipEvent(load): gotoAndPlay(random(8) + 1));
// - the light on Peach's picture on the castle's front ("Peaches Picture Front",
//   its "s", at _root.BGquality "MEDIUM", the original's own): it turns and grows
//   with TotalStars;
// - 9-02's wave ("9-02 Wave"), which rolls along the water and pushes Mario back;
// - 5-1's lava bubbles ("Lava Bubble Clip" of its FrontGFX).
// Coordinates are those of the ActionScript code (the room's origin at 0, 0).
#ifndef DECOR_H
#define DECOR_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

typedef struct {
	const char *room;
	float x, y;
	int xscale;  // -1: mirrored
	bool random; // starts on a frame at random
} DecorFlag;

extern const DecorFlag decor_flags[];
extern const int decor_flag_count;

void decorInit(const Room *room);
// once a tick, while the game runs
void decorUpdate(Mario *m);
// once a tick while the pause menu is open: what goes on moving
void decorTick(void);
// camX, camY: the top-left corner of the view in the room's picture
// over BackGFX's tiles: the flags, Peach's light
void decorDrawBack(float camX, float camY);
// with the room's water: 9-02's wave
void decorDrawWater(float camX, float camY);
// on top of FrontGFX: 5-1's bubbles
void decorDrawFront(float camX, float camY);
// over the tiles of 8-16's "8-16BG", its origin at (ox, oy) on the screen
void decorDrawBg816(float ox, float oy);

#endif
