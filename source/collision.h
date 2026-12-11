#ifndef COLLISION_H
#define COLLISION_H

#include <stdbool.h>
#include "room.h"

bool colLoad(const Room *room);
// its masks read ahead (readahead.h)
void colPrefetch(const Room *room, int prio);
void colFree(void);
// bytes the room's collision masks take in memory
int colMaskBytes(void);
// only the room's masks loaded again (a variant of it with its own, world.c)
void colReloadMasks(const Room *room);

// Point tests in the original game's room coordinates, like hitTest(x, y, true) in Flash
bool colSolid(float x, float y);
bool colSemi(float x, float y);
// _root.Course.Ice: the room's ice, where Mario slides
bool colIce(float x, float y);
// the room's "Puddle" layer (Char.Puddle)
bool colPuddle(float x, float y);
// the room's "Lava" layer (lava_table.c)
bool colLava(float x, float y);
// a rectangle of lava on top of the layer (9-08's moving wall), until turned off
void colSetLavaRect(bool on, float x0, float y0, float x1, float y1);
// Platforms.invisground: with passInvisible on (Mario's own tests, with the
// vanish cap), colSolid() leaves it out
bool colInvisible(float x, float y);
void colPassInvisible(bool on);

// Solid rectangles added on top of the room's mask, for platforms that come
// and go (breakable boxes). x0 <= x < x1, y0 <= y < y1. Returns an id, or -1.
int colAddRect(float x0, float y0, float x1, float y1);
void colRemoveRect(int id);

// Moving shapes, the clips platforms attach to Platforms (solid) or BPlatforms
// (semi-solid). Placed like a Flash clip: origin at (x, y), turned by rot
// degrees (clockwise), then scaled by sx, sy along its own axes.
int colAddShape(const void *mask, bool semi);
// a moving piece of the "Ice" layer (the "Rotating Triangle Ice" rims): colIce()
// sees it, the grounds don't
int colAddIceShape(const void *mask);
void colPlaceShape(int id, float x, float y, float rot, float sx, float sy);
void colEnableShape(int id, bool on);
// another mask for the shape (a clip's frame changed); place it again after
void colSetShapeMask(int id, const void *mask);
// hitTest(x, y, true) and hitTest(x, y, false) (bounding box) on one shape
bool colShapeHit(int id, float x, float y);
bool colShapeBoxHit(int id, float x, float y);
void colClearShapes(void);

static inline bool colAny(float x, float y)
{
	return colSolid(x, y) || colSemi(x, y);
}

#endif
