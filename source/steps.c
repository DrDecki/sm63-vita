// _root.StepSound and _root.changestep (steps.h)
#include <string.h>
#include "steps.h"
#include "game.h"

#define MAX_ZONES 16

static Sfx defaultStep = SFX_STEP, stepSound = SFX_STEP;
static int changestep;
static const StepZone *zones[MAX_ZONES];
static int count;

void stepsInit(const Room *room)
{
	defaultStep = SFX_STEP;
	count = 0;
	if (room) {
		for (int i = 0; i < step_default_count; i++)
			if (!strcmp(step_defaults[i].room, room->id))
				defaultStep = step_defaults[i].sfx;
		for (int i = 0; i < step_zone_count && count < MAX_ZONES; i++) {
			const StepZone *z = &step_zones[i];
			if (!strcmp(z->room, room->id) && (!z->star || z->star == game.starnum))
				zones[count++] = z;
		}
	}
	stepSound = defaultStep;
	changestep = 0;
}

void stepsSet(Sfx s)
{
	changestep = 3;
	stepSound = s;
}

void stepsUpdate(const Mario *m)
{
	// if (PauseGame == false && playpause == false && this.hitTest(Char.charClip.body))
	float b[4];
	if (count && !game.paused && !game.playpause && marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]))
		for (int i = 0; i < count; i++) {
			const StepZone *z = zones[i];
			if (b[0] <= z->x1 && b[2] >= z->x0 && b[1] <= z->y1 && b[3] >= z->y0)
				stepsSet(z->sfx);
		}
	// CharCode: if (Metal !== true && Puddle == false && changestep-- < 0) StepSound = defaultstep
	if (!game.metal && !m->puddle && changestep-- < 0)
		stepSound = defaultStep;
}

Sfx stepsSound(const Mario *m)
{
	return game.metal ? SFX_STEP_METAL : m->puddle ? SFX_STEP_WATER : stepSound;
}
