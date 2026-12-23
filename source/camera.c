// The camera's zoom, from CharCode in the original's DOMDocument:
//     _root.CameraZoom = Math.min(_root.Maxzoomin, _root.CameraZoom);
//     _root.CameraZoom = Math.max(_root.Maxzoomout, _root.CameraZoom);
//     _root.CameraZoom2 += Math.round(_root.CameraZoom-_root.CameraZoom2)/20;
// StartChar puts both back to 100. While Mario holds a Shine Sprite
// (attackFrame "Star"), CameraZoom = 100.
//
// Zoom-out zones (camera_zones.h), each frame:
//     if (this.hitTest(Char.charClip.body)) {
//         if (!PauseGame && !playpause) {
//             if (savezoom == undefined) savezoom = CameraZoom;
//             if (CameraZoom > N) CameraZoom -= S;    (S: 1, M3-1's 2)
//         }
//     } else if (savezoom !== undefined) {
//         if (CameraZoom < savezoom) CameraZoom += 1; else savezoom = undefined;
//     }
// and C-13's the other way (CameraZoom < 150: += 1, then back down by 1).
// (most of them also want the HIGH quality, the game's default.) Some are only
// on the BackGFX frame of one star (2-1's 4th, 4-2's 5th).
//
// Camera Control Box (t = "X" or "Y", amount, speed), each frame:
//     if (!PauseGame && !playpause) {
//         lastcount = count;
//         if (hitTest(Char.charClip.body)) count += (|amount| - count) / speed;
//         else count -= count / speed;
//         Cam<t>changeVar += +-(count - lastcount)   (amount is negated for X)
//     }
//     CamYchange = CamYchangeVar + 50; CamXchange = CamXchangeVar;
// and the camera puts Mario at (CamXchange, CamYchange) from the middle of the
// screen. Here only the Var part moves the view: the port keeps its own
// calibrated place for Mario (see main.c).
#include <math.h>
#include <string.h>
#include "camera.h"
#include "camera_zones.h"
#include "game.h"
#include "params.h"

#define MAX_ZONES 8
#define MAX_BOXES 16 // 8-E3-2, 9-01: 10

float viewW = VIEW_W, viewH = 240;

static float zoom = 100, zoom2 = 100;
static float scale2; // _root.coursescale2, added to CameraZoom2
static float maxOut = 50, maxIn = 200;
static int zoomKeys; // CharCode: KeyPlus() (+1), KeyMinus() (-1)

static struct {
	const CameraZone *z;
	bool saved;
	float savezoom;
} zones[MAX_ZONES];
static int zoneCount;

static struct {
	float x0, y0, x1, y1;   // room pixels
	bool x;                 // t == "X"
	float amount, speed, count;
} boxes[MAX_BOXES];
static int boxCount;
static float changeX, changeY; // CamXchangeVar, CamYchangeVar
static int originX, originY;

// _root[room + "Maxzoomout"] (1-4's 40 is commented out)
static float maxZoomOut(const char *id)
{
	if (!strcmp(id, "Castle"))
		return 75;
	static const char *const full[] = {"C-2", "C-2-2", "C-S", "C-3", "C-3-2", "C-4", "C-4H", "C-6", "C-7",
	                                   "C-8", "C-9", "C-10", "C-11", "C-12", "C-13", "C-4-SC1", "9-08"};
	for (unsigned i = 0; i < sizeof(full) / sizeof(full[0]); i++)
		if (!strcmp(id, full[i]))
			return 100;
	if (!strcmp(id, "9-07"))
		return 80;
	return 50;
}

void cameraStart(const Room *room)
{
	zoom = zoom2 = 100;
	scale2 = 0;
	viewW = VIEW_W;
	viewH = 240;
	maxOut = maxZoomOut(room->id);
	maxIn = 200;
	originX = room->origin_x;
	originY = room->origin_y;
	zoneCount = 0;
	for (unsigned i = 0; i < CAMERA_ZONE_COUNT && zoneCount < MAX_ZONES; i++) {
		if (strcmp(camera_zones[i].room, room->id) || (camera_zones[i].star && camera_zones[i].star != game.starnum))
			continue;
		zones[zoneCount].z = &camera_zones[i];
		zones[zoneCount].saved = false;
		zoneCount++;
	}
	boxCount = 0;
	changeX = changeY = 0;
	for (int i = 0; i < room->entity_count && boxCount < MAX_BOXES; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_CAMERA_BOX)
			continue;
		// a 100x100 square around the clip's origin, placed with (a, b, c, d)
		float a = 1, b = 0, c = 0, d = 1;
		if (e->m[0] || e->m[1] || e->m[2] || e->m[3]) {
			a = e->m[0]; b = e->m[1]; c = e->m[2]; d = e->m[3];
		}
		float hw = (fabsf(a) + fabsf(c)) * 50, hh = (fabsf(b) + fabsf(d)) * 50;
		boxes[boxCount].x0 = e->x - hw;
		boxes[boxCount].x1 = e->x + hw;
		boxes[boxCount].y0 = e->y - hh;
		boxes[boxCount].y1 = e->y + hh;
		const char *p = e->text ? e->text : "";
		boxes[boxCount].x = paramIs(p, "t", "X", false);
		float amount = paramNum(p, "amount", 100);
		if (boxes[boxCount].x)
			amount = -amount;
		float speed = paramNum(p, "speed", 15);
		if (!(speed >= 1))
			speed = 15;
		boxes[boxCount].amount = amount;
		boxes[boxCount].speed = speed;
		boxes[boxCount].count = 0;
		boxCount++;
	}
}

void cameraUpdate(const Mario *m)
{
	float b[4];
	bool body = marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]);
	b[0] += originX; b[2] += originX;
	b[1] += originY; b[3] += originY;
	bool running = !game.paused && !game.playpause;

	for (int i = 0; i < zoneCount; i++) {
		const CameraZone *z = zones[i].z;
		bool hit = body && b[0] <= z->x1 && b[2] >= z->x0 && b[1] <= z->y1 && b[3] >= z->y0;
		if (hit) {
			if (running) {
				if (!zones[i].saved) {
					zones[i].saved = true;
					zones[i].savezoom = zoom;
				}
				if (z->step > 0 ? zoom > z->min : zoom < z->min)
					zoom -= z->step;
			}
		} else if (zones[i].saved) {
			if (z->step > 0 ? zoom < zones[i].savezoom : zoom > zones[i].savezoom)
				zoom += z->step > 0 ? 1 : -1;
			else
				zones[i].saved = false;
		}
	}

	// CharCode, before the limits: CameraZoom += 2 while KeyPlus() is held (+ or
	// PAGE UP), -= 2 while KeyMinus() is (- or PAGE DOWN)
	if (running)
		zoom += 2 * zoomKeys;

	if (running) {
		for (int i = 0; i < boxCount; i++) {
			bool hit = body && b[0] <= boxes[i].x1 && b[2] >= boxes[i].x0 && b[1] <= boxes[i].y1 && b[3] >= boxes[i].y0;
			float last = boxes[i].count;
			if (hit)
				boxes[i].count += (fabsf(boxes[i].amount) - boxes[i].count) / boxes[i].speed;
			else
				boxes[i].count -= boxes[i].count / boxes[i].speed;
			float d = boxes[i].count - last;
			float *v = boxes[i].x ? &changeX : &changeY;
			if (boxes[i].amount > 0)
				*v += d;
			else if (boxes[i].amount < 0)
				*v -= d;
		}
	}

	if (m->action == ACT_STAR) // attackFrame "Star"
		zoom = 100;
	zoom = fmaxf(fminf(zoom, maxIn), maxOut);
	zoom2 += roundf(zoom - zoom2) / 20;
	// coursescale2 = groundFriction(coursescale2, 3, 1.01)
	float a = fmaxf(fabsf(scale2) - 3, 0) / 1.01f;
	scale2 = scale2 < 0 ? -a : a;
}

void cameraZoomKeys(int dir)
{
	zoomKeys = dir;
}

void cameraZoomoutStar(void)
{
	scale2 = (scale2 - 7) * 0.9f;
}

float cameraZoomTarget(void)
{
	return zoom;
}

void cameraSetZoom(float z)
{
	zoom = z;
}

void cameraSetMaxZoomIn(float z)
{
	maxIn = z;
}

static float forced; // the credits' camera

void cameraForceScale(float s)
{
	forced = s;
}

float cameraScale(void)
{
	return forced > 0 ? forced : (zoom2 + scale2) / 100;
}

void cameraOffset(float *x, float *y)
{
	*x = changeX;
	*y = changeY;
}
