#ifndef RAINBOW_H
#define RAINBOW_H

// Rainbow Ride's objects:
// - the carpets ("7-1 Carpet 1" ...): a "Rainbow Carpet Code" moved along a
//   motion guide once Mario lands on it, and 7-2's "7-2 Moving Block" (the same
//   with a "Custom Moving Platform");
// - "Rotating Triangle": a triangle that turns by steps, with an icy rim;
// - "Falling Block": a small block that falls a while after Mario steps on it;
// - "Swinging Ship Platforms": a platform swinging under an arm;
// - "7-2 Rotating Triangles GFX": the triangles 7-2's Switch turns over for a time.

#include <stdbool.h>
#include "mario.h"
#include "rooms.h"

bool rainbowInit(const Room *room);
void rainbowExit(void);
void rainbowUpdate(Mario *m);
// tick: how far the next tick is (0 to 1), as Mario is drawn
void rainbowDraw(float camX, float camY, float tick);
// 7-2's Switch: its Switchfunction() plays "traingles"; it comes back up once
// they are on their first frame again
void rainbowSwitch(void);
bool rainbowSwitchOn(void);

#endif
