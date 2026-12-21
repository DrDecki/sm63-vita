// CamEdge and Edge: see edges.h.
//
// The camera code of the original, after the view has moved:
//     while (_root.Course.CamEdge.hitTest(screensizeX/2, screensizeY-count, true)) count++ (50 at most)
//     MoveAllPlats(count, 0) ... and the same for the top, right and left sides
// and Mario's: Edge.hitTest(_x, _y - tall/2) -> attackFrame = "Fall".

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "readahead.h"
#include "edges.h"
#include "ldlevel.h"

static unsigned char *masks[2][2]; // [cam/edge][frame]
static int cw, ch, stride, frame;
static bool level; // a Level Designer level: its edges are ldlevel.c's
// where the tiles draw something: 8x8 cells (tools/export_drawn.py)
#define DRAWN_CELL 8
static unsigned char *drawn;
static int dw, dh;

static unsigned char *load(const char *path)
{
	if (!path)
		return NULL;
	FILE *f = aheadOpen(path);
	if (!f)
		return NULL;
	unsigned char *m = malloc(stride * ch);
	if (m && fread(m, stride * ch, 1, f) != 1) {
		free(m);
		m = NULL;
	}
	aheadClose(f);
	return m;
}

void edgesFree(void)
{
	free(drawn);
	drawn = NULL;
	for (int k = 0; k < 2; k++)
		for (int f = 0; f < 2; f++) {
			free(masks[k][f]);
			masks[k][f] = NULL;
		}
}

// romfs:/col/r<room>_drawn.bin, the room's id in lower case, '_' for what isn't a letter or a digit
static void drawnPath(const char *room, char *path, size_t len)
{
	strcpy(path, "romfs:/col/r");
	size_t n = strlen(path);
	for (const char *c = room; *c && n < len - 12; c++)
		path[n++] = (*c >= 'A' && *c <= 'Z') ? *c - 'A' + 'a' : ((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9')) ? *c : '_';
	strcpy(path + n, "_drawn.bin");
}

void edgesPrefetch(const char *room, int prio)
{
	char path[64];
	drawnPath(room, path, sizeof path);
	aheadWant(path, prio);
	for (int i = 0; i < room_edges_count; i++)
		if (!strcmp(room_edges[i].room, room))
			for (int f = 0; f < 2; f++) {
				aheadWant(room_edges[i].cam[f], prio);
				aheadWant(room_edges[i].edge[f], prio);
			}
}

void edgesLoad(const char *room, int width, int height)
{
	edgesFree();
	frame = 0;
	level = !strncmp(room, LD_ROOM, sizeof LD_ROOM - 1);
	cw = (width + EDGE_CELL - 1) / EDGE_CELL;
	ch = (height + EDGE_CELL - 1) / EDGE_CELL;
	stride = (cw + 7) / 8;
	char path[64];
	drawnPath(room, path, sizeof path);
	FILE *f = aheadOpen(path);
	if (f) {
		unsigned short size[2];
		if (fread(size, sizeof size, 1, f) == 1) {
			dw = size[0];
			dh = size[1];
			drawn = malloc(((dw + 7) / 8) * dh);
			if (drawn && fread(drawn, ((dw + 7) / 8) * dh, 1, f) != 1) {
				free(drawn);
				drawn = NULL;
			}
		}
		aheadClose(f);
	}
	for (int i = 0; i < room_edges_count; i++) {
		if (strcmp(room_edges[i].room, room))
			continue;
		for (int f = 0; f < 2; f++) {
			masks[0][f] = load(room_edges[i].cam[f]);
			masks[1][f] = load(room_edges[i].edge[f]);
		}
	}
}

void edgesSetFrame(int f)
{
	frame = f == 2 ? 1 : 0;
}

static bool hit(int k, float x, float y)
{
	if (level)
		return k ? ldFall(x, y) : ldCamEdge(x, y);
	const unsigned char *m = masks[k][frame] ? masks[k][frame] : masks[k][0];
	if (!m || x < 0 || y < 0)
		return false;
	int cx = (int)x / EDGE_CELL, cy = (int)y / EDGE_CELL;
	if (cx >= cw || cy >= ch)
		return false;
	return m[cy * stride + cx / 8] & (0x80 >> (cx & 7));
}

bool edgesFall(float x, float y)
{
	return hit(1, x, y);
}

bool edgesCamInside(float x, float y)
{
	return hit(0, x, y);
}

bool edgesCamWall(float x, float y, float up)
{
	if (!masks[0][0] && !level)
		return false;
	for (float d = 0; d <= up; d += EDGE_CELL)
		if (!hit(0, x, y - d))
			return false;
	return true;
}

// The original keeps its 550x400 view out of CamEdge by limiting the camera's
// speed to 1 pixel when the next step would enter it, then pushing back what
// is left. Here the view is smoothed toward Mario (/6) every frame, so the same
// rule is applied to where the camera is going: the target is moved out of
// CamEdge, to the exact edge of the cell, before the smoothing. Pushing the
// smoothed camera instead made it shake and jump against the edge.
static float pushOut(float x, float y, float dx, float dy, float limit)
{
	// distance to move along (dx, dy) until (x, y) is out of the mask
	float d = 0;
	while (d <= limit && hit(0, x + dx * d, y + dy * d)) {
		float p = dx ? x + dx * d : y + dy * d;
		float cell = floorf(p / EDGE_CELL) * EDGE_CELL;
		float next = (dx + dy) > 0 ? cell + EDGE_CELL : cell - 0.01f;
		// (at least a hundredth: a smaller step is lost in d, and it never ended)
		d += fmaxf(fabsf(next - p), 0.01f);
	}
	return d;
}

// how far the tiles go on drawing something below y (room pixels), at most max;
// without the mask, or outside the room, max
static float drawnBelow(float x, float y, float max)
{
	if (!drawn)
		return max;
	int cx = (int)floorf(x / DRAWN_CELL);
	if (cx < 0 || cx >= dw)
		return max;
	float d = 0;
	while (d < max) {
		int cy = (int)floorf((y + d) / DRAWN_CELL);
		if (cy < 0 || cy >= dh || !(drawn[cy * ((dw + 7) / 8) + cx / 8] & (0x80 >> (cx & 7))))
			// a cell counts as drawn when most of it is: the drawing may stop
			// anywhere in the last one (C-13 showed its background's red lava
			// in a 2 pixel line under the room)
			return fmaxf(d - DRAWN_CELL, 0);
		d = (cy + 1) * DRAWN_CELL - y;
	}
	return fminf(d, max);
}

// drawnBelow() all across the view (x to x + w): a ground drawn deep under the
// middle (9-08's stairs, 8-2's bricks) with only the thin lava strip beside it
// showed the void on the sides
static float drawnAcross(float x, int w, float y, float max)
{
	float d = max;
	for (int i = 0; i <= 8; i++)
		d = fminf(d, drawnBelow(x + 4 + (w - 8) * i / 8.0f, y, max));
	return d;
}

void edgesKeepView(float *camX, float *camY, int w, int h, float feetY, EdgeFloor floor, float heldX)
{
	if (!masks[0][0] && !level)
		return;
	float x = *camX, y = *camY;
	float far = (float)(ch > cw ? ch : cw) * EDGE_CELL;
	// bottom, then top, from the middle column
	float n = pushOut(x + w / 2, y + h - 1, 0, -1, h);
	if (n > h && heldX == heldX) {
		// the middle column is in a CamEdge wall beside the view (5-2's right end,
		// before the way out), not where the camera is now: the original's camera
		// never gets there, the wall holds it. The sides first then, when that
		// brings the column out and keeps the view in the room
		float r = pushOut(x + w - 1, y + h / 2, -1, 0, w), l = pushOut(x, y + h / 2, 1, 0, w);
		float sx = r > 0 && r <= w ? x - r : l > 0 && l <= w ? x + l : x;
		if (sx != x && sx >= 0 && sx + w <= cw * EDGE_CELL && pushOut(heldX + w / 2, y + h - 1, 0, -1, h) <= h) {
			float sn = pushOut(sx + w / 2, y + h - 1, 0, -1, h);
			if (sn <= h) {
				x = sx;
				n = sn;
			}
		}
	}
	if (n > h) {
		// the view is inside CamEdge further than its height (6-1's top, where Mario
		// flies up to the warp): the original stops the camera on the edge it came
		// from, so the view goes out by the nearest side, up or down
		// (an exit out of the room doesn't count)
		float up = pushOut(x + w / 2, y + h - 1, 0, -1, far), down = pushOut(x + w / 2, y, 0, 1, far);
		bool upOk = y - up >= 0, downOk = y + down + h <= ch * EDGE_CELL;
		if (downOk && (!upOk || down < up)) {
			y += down;
			n = 0;
		} else if (upOk)
			n = up;
		else
			n = h;
	} else {
		// pushed up: give some of it back when Mario would be too low on the screen
		float low = feetY - (y - n) - (h - EDGE_FEET_ROOM);
		if (n > 0 && low > 0) {
			float give = fminf(low, fminf(n, drawnAcross(x, w, y + h - n, EDGE_SLACK)));
			if (floor)
				give = fminf(give, fmaxf(0, floor(x, w, y + h - n) - (y + h - n)));
			n -= give;
		}
	}
	y -= n;
	y += pushOut(x + w / 2, y, 0, 1, h);
	// right, then left, from the middle row
	float r = pushOut(x + w - 1, y + h / 2, -1, 0, w);
	if (r > w) {
		float left = pushOut(x + w - 1, y + h / 2, -1, 0, far), right = pushOut(x, y + h / 2, 1, 0, far);
		bool leftOk = x - left >= 0, rightOk = x + right + w <= cw * EDGE_CELL;
		if (rightOk && (!leftOk || right < left)) {
			x += right;
			r = 0;
		} else if (leftOk)
			r = left;
		else
			r = w;
	}
	x -= r;
	x += pushOut(x, y + h / 2, 1, 0, w);
	*camX = x;
	*camY = y;
}

// the first cell of CamEdge met going from a to b (a step at a time) along a side,
// coming from outside it; *at: the edge of that cell facing a. False if none
static bool firstEdge(float a, float b, float other, bool horiz, float *at)
{
	float dir = b < a ? -1 : 1;
	bool wasFree = horiz ? !hit(0, a, other) : !hit(0, other, a);
	for (float p = a; dir < 0 ? p >= b : p <= b;) {
		float cell = floorf(p / EDGE_CELL) * EDGE_CELL;
		bool in = horiz ? hit(0, p, other) : hit(0, other, p);
		if (in && wasFree) {
			*at = dir < 0 ? cell + EDGE_CELL : cell;
			return true;
		}
		wasFree = !in;
		p = dir < 0 ? cell - 0.01f : cell + EDGE_CELL;
	}
	return false;
}

void edgesBlockCrossing(float camX, float camY, float *tx, float *ty, int w, int h)
{
	if (!masks[0][0] && !level)
		return;
	float at;
	float midY = camY + h / 2.0f, midX = camX + w / 2.0f;
	// only a target out of CamEdge on the far side (a target in it is
	// edgesKeepView's EDGE_SLACK)
	if (*tx < camX && !hit(0, *tx, midY) && firstEdge(camX, *tx, midY, true, &at))
		*tx = fmaxf(*tx, at);
	else if (*tx > camX && !hit(0, *tx + w - 1, midY) && firstEdge(camX + w - 1, *tx + w - 1, midY, true, &at))
		*tx = fminf(*tx, at - w);
	if (*ty < camY && !hit(0, midX, *ty) && firstEdge(camY, *ty, midX, false, &at))
		*ty = fmaxf(*ty, at);
	else if (*ty > camY && !hit(0, midX, *ty + h - 1) && firstEdge(camY + h - 1, *ty + h - 1, midX, false, &at))
		*ty = fminf(*ty, at - h);
}
