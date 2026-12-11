#ifndef ENEMIES_H
#define ENEMIES_H

#include <citro2d.h>
#include "room.h"
#include "mario.h"

bool enemiesInit(const Room *room);
void enemiesExit(void);
// camX, camY: the middle of the screen, in the original code's coordinates
void enemiesUpdate(Mario *m, const MarioInput *in, float camX, float camY);
void enemiesDraw(float camX, float camY);
// is the point inside an explosion's "EnemyHurtBox" (original code's coordinates)
bool enemiesHurtAt(float x, float y);
// _root.Course.Enemyhurt.attachMovie("EnemyHurtBox", ...): a 100 pixel circle, scaled
void enemiesAddHurtBox(float x, float y, float scaleX, float scaleY, int time);

// a lit Bob-omb thrown by King Bob-omb
void enemiesAddBomb(float x, float y, float xspeed);
void enemiesSpawnBomb(float x, float y, float xspeed, float yspeed);

void enemiesAddSwitched(const Room *room);
// a Goomba or Bob-omb attached with battleArena = true (Kamek's), and how many of
// them are beaten (_root.Course.BackGFX.defeatedcount)
void enemiesSpawnArena(EntityKind kind, float x, float y);
int enemiesArenaDefeated(void);

#endif
