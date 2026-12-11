#ifndef KAMEK_H
#define KAMEK_H

// 9-08, "Kamek's Castle" (Star[51], the red Shine that opens C-12-1):
// - the way in: Mario flung along "9-08 Flight Path" by a Sling Star path,
//   then Kamek's film ("9-08 Kamek", frames 0-141, with a Koopa);
// - the fight: Kamek flies over the lava ("9-07 Kamek Air attack
//   Animations"), throwing "KamekTriangleAttack"s that turn into Goombas and
//   Bob-ombs or explode, while the view and a wall of lava move right;
//   Bullet Bill launchers and Skeleton Goonies come with BackGFX's and
//   FrontGFX's frames;
// - "9-08 Kamek Summon Bully": the checkpoint (_root.BossCheckpoint), then
//   the Big Bully (bully1, trap.c), and the red Shine once it's beaten;
// - "8-1 Bobbing PL" and "8-1 Bobbing Pole": platforms that rock (and bob).
//
// 9-07, "Peach's Garden" (Star[50], the green Shine that opens C-8-1):
// - "9-07 Kamek Graphics": Kamek talks once Mario comes to him (the garden
//   closes), throws Goombas, Bob-ombs and bombs from the ground, then from the
//   air, summons a pipe on each side (they drop Goombas), then the Goomboss
//   (the checkpoint);
// - the Goomboss: three ground pounds on its head; then the Shine.

#include <stdbool.h>
#include "mario.h"
#include "rooms.h"

bool kamekInit(const Room *room);
// 9-07, 9-08 or 8-12 (cinema.c in use)
bool kamekOn(void);
void kamekExit(void);
// once per tick, after Mario
void kamekUpdate(Mario *m, const MarioInput *in);
// BackGFX's (behind Mario) and FrontGFX's (over him) things
void kamekDraw(float camX, float camY);
void kamekDrawFront(float camX, float camY);
// 8-12: a "KamekTriangleAttack" with explodetype "Goomba" or "Bobomb" (the
// Clown Car's GoombaSummon / BobombSummon, from FrontGFX)
void kamekSummon(float x, float y, float xspeed, float yspeed, bool bobomb);
// 9-07: the garden closed, its way out gone
bool kamekWarpsOff(void);
// _root.Controll = false: Mario flung in, then landing
bool kamekHoldMario(void);
// _root.Camcenter (code coordinates) and _root.Camspeed while Kamek's clips set them
bool kamekCamera(float *x, float *y);
bool kamekCameraSpeed(float *div);
// the moving "CamEdge Wall"s: the view stays between them (room pixels)
bool kamekViewBounds(float *left, float *right);

#endif
