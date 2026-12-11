// The sound of Mario's steps, _root.StepSound: the room's own (Boo's Mansion's wet
// wood, the grass of 9-05, 9-11 and M1-1), "Mario-Step" when it has none. Invisible
// clips of a few BackGFX (tools/export_steps.py) and the tipping logs and rotating
// blocks change it while Mario touches them: _root.changestep = 3, then CharCode puts
// the room's back once it has counted down. Metal Mario's and a puddle's come first.
#ifndef STEPS_H
#define STEPS_H

#include "mario.h"
#include "room.h"
#include "sfx.h"

typedef struct {
	const char *room;
	Sfx sfx;
} StepDefault;

typedef struct {
	const char *room;
	int star;             // only for that star (0: any)
	float x0, y0, x1, y1; // the clip's box, in the coordinates of the code
	Sfx sfx;
} StepZone;

extern const StepDefault step_defaults[];
extern const int step_default_count;
extern const StepZone step_zones[];
extern const int step_zone_count;

// StartChar: StepSound = the room's, changestep = 0
void stepsInit(const Room *room);
// once a tick: the zones' enterFrame (hitTest of his body), then CharCode's countdown
void stepsUpdate(const Mario *m);
// changestep = 3, StepSound = s (a tipping log, a rotating block)
void stepsSet(Sfx s);
// the sound of a step now
Sfx stepsSound(const Mario *m);

#endif
