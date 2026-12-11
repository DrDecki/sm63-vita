#ifndef LAVALAND_H
#define LAVALAND_H

// Lethal Lava Land's objects, and the ones other courses share with it:
// "Flame Tower Clip" (a tower of fire that shrinks away and grows back, on its
// own timing) and "Sinking Lava Platform Code" (a block that sinks into the
// lava under Mario's weight and rises once he is off it).

#include <stdbool.h>
#include "mario.h"
#include "rooms.h"

bool lavalandInit(const Room *room);
void lavalandExit(void);
// 9-08: the Skeleton Goonies of BackGFX's frame ("bgframe"), there once it shows
void lavalandAddFrame(const Room *room, int frame);
// camX, camY: the middle of the view (_root.currentCamX / currentCamY), in the
// room's code coordinates
void lavalandUpdate(Mario *m, const MarioInput *in, float camX, float camY);
void lavalandDraw(float camX, float camY);
// over the FrontGFX: the glow over the lava ("5-1 Lava FG Ray")
// what is drawn at the bottom of FrontGFX, under its tiles (9-11's turning grounds)
void lavalandDrawFrontGFX(float camX, float camY);
void lavalandDrawFront(float camX, float camY);
// _root.Camcenter in 5-6 (its Target1, before the lava rises) and 9-03 (the grate
// going down), code coordinates
bool lavalandCamera(float *x, float *y);
// 5-6: the view stays above the rising lava (its CamEdge), code coordinates
bool lavalandViewBottom(float *y);
// the top of the room left without the glow of a "Lava FG Ray" over the view
// (x to x + w, room pixels), the first at or under below; INFINITY if none
float lavalandRayFloor(float x, float w, float below);
// 5-6: MoveAllPlats(+-3, 0) as the lava starts: the whole room shakes
float lavalandShake(void);
// 5-5's Switch pressed: _parent.SwitchPL = true, its platform shows for 20 s
void lavalandSwitch(void);
bool lavalandSwitchOn(void);
// 9-03's switch: BackGFX.Switched = true, the grate goes down
void lavalandGrate(void);
// 9-03-2's switches: their kind (CAVE_LEVEL and its water level, CAVE_CANNON)
// from where they are (code coordinates), what they do, and BackGFX.waterlevel
enum { CAVE_LEVEL = 1, CAVE_CANNON };
int lavalandCaveSwitchKind(const char *room, float x, float y, float *level);
// Wet-Dry World's Water PLs: where they start, with the water's level (else y)
float lavalandWaterPlStart(const char *room, float x, float y);
void lavalandCaveSwitch(int kind, float level);
float lavalandWaterLevel(void);
// BackGFX's objects, under everything else: 9-03's grate, 9-03-2's floating
// cannon and Turbo Door
void lavalandDrawBack(float camX, float camY);
// 5-2: where an object that turns with the "Wheel" is now (x0, y0: where it is
// placed, code coordinates); returns its _rotation in degrees
float lavalandWheelTurn(float x0, float y0, float *x, float *y);

#endif
