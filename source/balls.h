// The bowling balls rolling down 1-4 (see tools/export_bowling.py)
#pragma once
#include "room.h"
#include "mario.h"

bool ballsInit(const Room *room);
void ballsExit(void);
void ballsUpdate(Mario *m);
void ballsDraw(float camX, float camY);
