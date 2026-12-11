#ifndef MANSION_H
#define MANSION_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

// What Boo's Mansion's rooms and objects do by code:
// - the Boos ("Ghost Code"): they come at Mario while his back is turned, hide
//   when he looks at them, and only spin away when hit (they never die);
// - Boo's keys ("4-Boo's Key", 4-5 and 4-7, star 1 only): _root.lvl4keyA / B;
// - Big Boo's messages in 4-2 (stars 1 and 3, once a course), and the "Boo"
//   sound every time Mario comes in;
// - 4-9's "Transition Book": once Mario's feet touch its warp1 it closes on him
//   and takes him to the library (4-11) with the Rocket nozzle;
// - 4-4's cable room: the "crank" sound while Mario is up high;
// - 4-10's King Boo (star 3's Shine): a fake Shine first, then the fight: the
//   windows of the room let light in (King Boo shows), and once both are open
//   a dash with the Turbo nozzle hurts him (3 times); a Switch under each
//   window opens it, the screen gets darker as they shut.
// (The locked doors are in castle.c, the switches in trap.c.)
bool mansionInit(const Room *room);
void mansionExit(void);
// once per tick, after Mario
void mansionUpdate(Mario *m, const MarioInput *in);
// with the enemies
void mansionDraw(float camX, float camY);
// 4-10's windows, over the back layer
void mansionDrawBack(float camX, float camY);
// King Boo (FrontGFX), over the front layer
void mansionDrawFront(float camX, float camY);
// _root.Camcenter during King Boo's fight, in the ActionScript coordinates
bool mansionCamera(float *x, float *y);
// _root.Stats.screenfilter._alpha / 100: a black screen under the HUD
float mansionScreenFilter(void);
// 4-10's Switches: Switchfunction() opens window n (1 or 2); the switch comes
// back up once it is shut again
void mansionWindowSwitch(int n);
bool mansionWindowShut(int n);
// a Switch of 4-5 (look 1, green), 4-7 (2, gold) or 4-10 (3) at its frame, in
// screen coordinates; false if it can't be drawn here
bool mansionDrawSwitch(int look, int frame, float x, float y);
// a switch's Switchfunction() in 4-5 (green) or 4-7 (gold): its message once
// Mario is on the ground, and the room's look if it changes (4-7)
void mansionSwitch(bool green);

#endif
