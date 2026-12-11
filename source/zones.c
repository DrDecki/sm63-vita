// Wind zones (see zones.h)
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "zones.h"
#include "game.h"
#include "world.h"

#define MAX_ZONES 32
static const WindZone *zones[MAX_ZONES];
static bool inside[MAX_ZONES]; // "savegrav !== undefined": the gravity is changed
static int count;
static int frame; // the BackGFX's frame: 0 when the room is put up
// 6-6's BackGFX, frame 1: unless Mario is respawning, attack = true, attackFrame
// = "Dive", _x = -250, _y -= 50, yspeed = -14, xspeed = 40: he comes flying in
// 2 on 6-6's first tick: he is launched on the next one, once the view is
// placed on the room's point (0, 0), where the original's camera starts
static int launch;
static char prevRoom[16];

// _root[room + "Gravity"] (the root's frame 1), else 1: the space rooms of
// course 8 and 9-11. _root.gravity is used by Mario and the things that fall with
// it (coins, falling logs, Bowser's fireballs, a lit Bob-omb...)
static const struct { const char *room; float g; } roomGravity[] = {
	{"8-13", 0.8f}, {"8-14", 0.8f}, {"8-15", 0.75f}, {"8-16", 0.75f}, {"9-11", 0.75f},
};

void zonesInit(const Room *room)
{
	count = frame = 0;
	marioGravity = 1;
	for (size_t i = 0; i < sizeof(roomGravity) / sizeof(roomGravity[0]); i++)
		if (!strcmp(room->id, roomGravity[i].room))
			marioGravity = roomGravity[i].g;
	launch = !strcmp(room->id, "6-6") && strcmp(prevRoom, "6-6") ? 2 : 0;
	strncpy(prevRoom, room->id, sizeof(prevRoom) - 1);
	for (int i = 0; i < wind_zone_count && count < MAX_ZONES; i++)
		if (wind_zones[i].room && !strcmp(wind_zones[i].room, room->id)) {
			inside[count] = false;
			zones[count++] = &wind_zones[i];
		}
}

void zonesUpdate(Mario *m)
{
	if (launch && --launch == 0) {
		m->x = m->prevX = -250;
		m->y -= 50;
		m->prevY = m->y;
		marioThrown(m, 40, -14, 1);
	}
	float b[4];
	bool body = marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]);
	if (frame < 9999)
		frame++;
	for (int i = 0; i < count; i++) {
		const WindZone *z = zones[i];
		if (frame < z->first || frame > z->last)
			continue;
		if (z->flags & ZONE_CONVEYOR) {
			if (game.paused || game.playpause)
				continue;
			// hitTest(charClip.feet): the feet, a point at his _x, _y
			if (!m->air && m->x >= z->x0 && m->x <= z->x1 && m->y >= z->y0 - 2 && m->y <= z->y1 + 2) {
				inside[i] = true;
				m->x += z->dx;
			} else {
				if (inside[i])
					m->xspeed += z->dx;
				inside[i] = false;
			}
			continue;
		}
		bool hit = body && b[0] <= z->x1 && b[2] >= z->x0 && b[1] <= z->y1 && b[3] >= z->y0;
		if (hit && z->restart)
			worldSetEntry(z->sx, z->sy);
		bool running = !game.paused && !game.playpause;
		if (z->grav != 1) {
			if (hit && running) {
				m->power = fminf(m->power + z->power, TOTAL_POWER);
				if (!inside[i]) {
					inside[i] = true;
					marioGravity *= z->grav;
				}
			} else if (!hit && inside[i]) {
				inside[i] = false;
				marioGravity /= z->grav;
			}
			continue;
		}
		if (!hit)
			continue;
		// the launchers don't look at PauseGame
		if (!(z->setX || z->setY) && !running)
			continue;
		if ((z->flags & ZONE_AIR) && !m->air)
			continue;
		if ((z->flags & ZONE_SLOW) && m->yspeed > 3)
			continue;
		if ((z->flags & ZONE_FAST) && m->yspeed <= 3)
			continue;
		if ((z->flags & ZONE_RISING) && m->yspeed >= 0)
			continue;
		if ((z->flags & ZONE_ABOVE_M2) && m->yspeed <= -2)
			continue;
		if (z->setX)
			m->xspeed = rand() / (RAND_MAX + 1.0f) * z->rx - z->ox;
		if (z->setY)
			m->yspeed = z->vy;
		if (z->gxA > 0)
			m->xspeed = groundFrictionF(m->xspeed, z->gxA, z->gxB);
		if (z->gfA > 0)
			m->yspeed = groundFrictionF(m->yspeed, z->gfA, z->gfB);
		m->yspeed += z->dy;
		m->xspeed += z->dx;
		if (z->power)
			m->power = fminf(m->power + z->power, TOTAL_POWER);
		if (z->fall0)
			m->fallCount = 0;
	}
}
