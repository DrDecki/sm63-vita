#ifndef CAMERA_H
#define CAMERA_H

#include <stdbool.h>
#include "mario.h"
#include "room.h"

// The camera's zoom and offsets (CharCode in the original):
// - _root.CameraZoom is where the zoom goes (100 = no zoom), kept between
//   Maxzoomout (50, 40 in 1-4, 75 at the Castle) and Maxzoomin (200);
// - CameraZoom2 follows it, += round(CameraZoom - CameraZoom2) / 20 a frame,
//   and the course is scaled by it around the middle of the screen;
// - the zoom-out zones of the courses (camera_zones.h) and the Camera Control
//   Boxes, which move the view (CamXchange, CamYchange), not the zoom.

// StartChar: CameraZoom = CameraZoom2 = 100, the room's limits, its boxes
void cameraStart(const Room *room);
// once per tick
void cameraUpdate(const Mario *m);
// the zoom buttons held (controls.h): +1 in, -1 out, 0 none
void cameraZoomKeys(int dir);
float cameraZoomTarget(void);      // _root.CameraZoom
void cameraSetZoom(float zoom);
void cameraSetMaxZoomIn(float zoom); // _root.Maxzoomin (200 when a room starts)
float cameraScale(void);           // (CameraZoom2 + coursescale2) / 100
// the credits set the scale themselves (0: back to CameraZoom)
void cameraForceScale(float s);
// _root.ZoomoutCam(), each frame of the end of the Shine jingle: the view
// zooms out a little (coursescale2 goes down to about -30)
void cameraZoomoutStar(void);
// how far the view is moved from Mario, in pixels (Camera Control Boxes)
void cameraOffset(float *x, float *y);

// The part of the room the screen shows, in room pixels: 400x240 divided by
// the scale. Everything drawn in the course is culled against it.
extern float viewW, viewH;

#ifdef SM63_VITA
#define VIEW_EXTRA 24
#else
#define VIEW_EXTRA 0
#endif
#define VIEW_W (400 + VIEW_EXTRA)

// (x, y) relative to the view's top-left corner, with margins on each side
static inline bool viewOutside(float x, float y, float left, float top, float right, float bottom)
{
	return x < -left || x > viewW + right || y < -top || y > viewH + bottom;
}

#endif
