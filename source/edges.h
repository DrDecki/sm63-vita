#ifndef EDGES_H
#define EDGES_H

#include <stdbool.h>

// A room's CamEdge and Edge layers (tools/export_edges.py): CamEdge is where
// the view doesn't go, Edge is where Mario falls out of the course. Both have a
// second frame in some rooms (1-4: the King's arena).
typedef struct {
	const char *room;
	const char *cam[2];
	const char *edge[2];
} RoomEdges;

extern const RoomEdges room_edges[];
extern const int room_edges_count;

#define EDGE_CELL 4

// loads the masks of the room (its size in pixels), on frame 1
void edgesLoad(const char *room, int width, int height);
void edgesFree(void);
// its files read ahead (readahead.h)
void edgesPrefetch(const char *room, int prio);
// CamEdge.gotoAndStop(frame); Edge.gotoAndStop(frame); 1 or 2
void edgesSetFrame(int frame);
// room pixels (0, 0 = top-left of the room)
bool edgesFall(float x, float y);
// moves a camera target (top-left camX, camY, w x h) out of CamEdge, like the
// original: the middle of each side of the screen moves out (see edges.c).
// CamEdge was drawn for the original's 400 pixel high view: on the smaller top
// screen it can push Mario (feetY, room pixels) down to the very bottom, so the
// view may then go up to EDGE_SLACK pixels into it to keep EDGE_FEET_ROOM
// pixels below his feet; only as far as the room's tiles draw something below
// the edge (romfs:/col/r<room>_drawn.bin, tools/export_drawn.py): where nothing
// is drawn under the ground (4-1), that showed the void.
#define EDGE_SLACK 48
#define EDGE_FEET_ROOM 72
// floor (may be NULL): how deep that slack may go over x to x + w (the original
// never shows what is under 8-2's CamEdge, where the lava's glow ends)
typedef float (*EdgeFloor)(float x, float w, float below);
// heldX: where the view is now (NAN on a snap or under a Camcenter), for a
// target that goes into a wall the camera is held against
void edgesKeepView(float *camX, float *camY, int w, int h, float feetY, EdgeFloor floor, float heldX);
// The original's camera can't go through CamEdge (its speed drops to 1 pixel
// when the next step gets into it, and what got in is pushed back): falling
// through it into the void, Mario leaves the view behind. The port holds the
// view from going down once he falls into it (room pixels), until he's on the
// ground again or comes back.
bool edgesCamInside(float x, float y);
// (x, y) and all up to up pixels above it in CamEdge: inside a wall of it, not
// just under its edge
bool edgesCamWall(float x, float y, float up);
// The view can't go through a band of CamEdge either: a target past it (6-6's
// left side, where Mario lands from 6-2's cannon) stops where the band starts,
// seen from where the view is now (camX, camY: top-left, room pixels)
void edgesBlockCrossing(float camX, float camY, float *tx, float *ty, int w, int h);

#endif
