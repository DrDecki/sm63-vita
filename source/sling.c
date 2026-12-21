// "Sling Star BackGFX" (Course Items-PL/In-course Items/Sling Star), frames from 0:
//   0: rotation = _rotation (unless set); the front half is attached to FrontGFX
//      (in the first course it is placed there already, "otherstar")
//   2: stop(); count = 0; onEnterFrame (while not paused): star.base turns
//      0.5 a tick, and after 32 ticks actualfunction(): it turns 1 a tick and
//          if (box.hitTest(Char.charClip.body)
//              && (attack == false || attackFrame is "SlingStar", "Spin", "Dive" or "frontflip")
//              && Char.air && Char.yspeed > -7) {
//              savecamzoom = CameraZoom; CameraZoom = 50;
//              charClip.speed = 0; attackFrame = "SlingStar" (its clip starts over);
//      then, each tick: Char._rotation = rotation; the star turns 7; Char moves a
//      fifth of the way to the star's middle; xspeed and yspeed *= 0.6;
//          if Mario left the star: CameraZoom = savecamzoom, the star turns 1 a
//          tick (paused or not) and goes back to frame 0;
//          else if (|charClip.speed| > 10 && charClip.frame.count <= 25): play(),
//          and each tick the same pull, turning 15 a tick
//   3: Mario's clip to "start"; CameraZoom = 75 (and, if he left,
//      the turning by 1 as above: CameraZoom = savecamzoom is overwritten)
//   7: Mario's clip to "spin"; the front half plays; Char._xscale = -100 if
//      rotation > 3, 100 if rotation < -3; if Mario left: back to frame 0, no
//      onEnterFrame
//   9: CameraZoom = 50
//   15: Mario's clip to "fling"; yspeed = yblast; xspeed = xblast; count = 20;
//       onEnterFrame: CamYchange = yblast*2/sqrt(|21-count|) (CamXchange
//       the same with xblast), then while not paused count *= 0.8 and the
//       star turns by count
//   24: CameraZoom = savecamzoom
//   29: onEnterFrame: the star turns 1 a tick; play(): it goes back to frame 0
// "trackclip" (C-13's star, "sst1": "C-13 Sling Star Path"; 3-3, 5-1, 6-5): frame 15 plays
// it; it carries Mario up the tube to the top of the castle (see pathUpdate).
// Both halves follow star2's motion tween (sling_star2_y), the front one a
// frame apart in Flash: here they move together.
#include <citro2d.h>
#include <math.h>
#include <string.h>
#include "sheets.h"
#include "sling.h"
#include "c13bg.h"
#include "clowncar.h"
#include "camera.h"
#include "game.h"
#include "params.h"
#include "sling_sprites.h"
#include "path_table.h"
#include "world.h"

#define MAX_SLINGS 32

enum { H_NONE, H_WAIT, H_ACTIVE, H_HOLD, H_THROW, H_FLING, H_LAST, H_FREE };

typedef struct {
	float x, y;          // the original's coordinates
	float a, b, c, d;    // the placement
	float rotation;      // degrees
	float xblast, yblast;
	float box[4];        // "box", as a bounding box
	int frame;
	bool playing;
	int handler;         // the onEnterFrame set last
	int count;
	float flingCount;
	float angle;         // star.base._rotation
	float savecamzoom;
	bool camChange;
	float camX, camY;
	bool track;          // trackclip
} Sling;

static Sling slings[MAX_SLINGS];
static int slingCount;
static C2D_SpriteSheet sheet;
static float changeX, changeY;
static bool changing;

// "C-13 Sling Star Path" (sst1, 0.65 left of its star ss1). Its frames:
//   0: _visible = false; stop()
//   1-29: (while the game isn't paused) "Sling Star Path Code" follows the guide
//      with a motion tween (orient to path, acceleration -40), and each tick:
//      Char.charClip.frame.followpath = true; Char._rotation = _rotation;
//      Char.yspeed, xspeed = how much it moved the tick before; Char moves a
//      tenth of the way to it
//   30: Char.attack = true; xspeed = yspeed = 0; attackFrame = "none"
//   34: Camcenter = BackGFX.target1, each tick
//   59: Maxzoomin = 250; CameraZoom += 3 a tick, up to 250
//   64: _root.BGCourse.BG.play(): "C-13 BG" shows Mario flying away to a
//      meteor, then changecourse to "8-1" (course 8, Bowser's)
//   106: FrontGFX and BackGFX fade out
// c13bg.c plays C-13 BG. Course 8 isn't in the port: once C-13 BG gets to its
// changecourse, Mario comes back where he is, the room and the camera as they
// were.
// "3-3 Sling Star Path" (sst1, where its star is): frames 1-144 carry Mario up
// from the underground lake the same way (the guide sampled by
// tools/export_paths.py), then it stops (onEnterFrame = null) and he goes on
// with the speed it gave him. No camera or course change.
static const PathFrame *track;  // NULL: C-13's
static int trackCount;
static int pathFrame;          // 0 when not playing
static float pathX0, pathY0;   // sst1
static float pathX, pathY, pathRot, pathOldX, pathOldY, pathDiffX, pathDiffY;
static float targetX, targetY; // BackGFX.target1
// "8-E5-3 Sling Star Path" (in 8-E5-3's BackGFX at (-1500, 180), where 8-E5-2's
// Sling Star sends Mario): frame 0, if CharHP > 0 and Mario isn't respawning,
// Char.attack = true, attackFrame = "SlingStar", Char._xscale = -100, Char at
// the clip; frame 1 his clip to "fling", then frames 1-36 carry him up onto the
// ledge like the 3-3 one. No Sling Star there: it plays as the room starts
static bool autoPath;
// where the path clip is in the rooms that have one (8-13 to 8-15 have it too:
// Mario gets there by the warp at the top of the room before)
static const struct { const char *room; float x, y; } autoPaths[] = {
	{"8-E5-3", -1500.1f, 180}, {"8-13", -222.15f, 134.85f}, {"8-14", -600.45f, 182.35f}, {"8-15", 55.5f, 197.85f},
};
static float autoX, autoY;
static float pathSaveZoom;
#define PATH_TARGET_X (943.4f - 1130.65f)  // target1 from ss1
#define PATH_TARGET_Y (-267.5f + 248)

// the guide of the tween: a line up from (0, 0) to (0, -117.5), then a curve
// through (-4.1, -272.77) to (133.8, -335.55); the clip moves along it at an even
// speed, eased in, turned as the path turns (0.36 degrees at the start)
#define GUIDE_N 64
static void guidePoint(float t, float *x, float *y, float *angle)
{
	// t in [0, 1] of the length; the line is 117.5 long
	static float len[GUIDE_N + 1], total;
	static const float ax = 0, ay = -117.5f, cx = -4.1f, cy = -272.77f, bx = 133.8f, by = -335.55f;
	if (!total) {
		float px = ax, py = ay;
		len[0] = 117.5f;
		for (int i = 1; i <= GUIDE_N; i++) {
			float u = (float)i / GUIDE_N, v = 1 - u;
			float qx = v * v * ax + 2 * v * u * cx + u * u * bx, qy = v * v * ay + 2 * v * u * cy + u * u * by;
			len[i] = len[i - 1] + sqrtf((qx - px) * (qx - px) + (qy - py) * (qy - py));
			px = qx;
			py = qy;
		}
		total = len[GUIDE_N];
	}
	float d = t * total;
	float tx, ty;
	if (d <= len[0]) {
		*x = 0;
		*y = -d;
		tx = 0;
		ty = -1;
	} else {
		int i = 1;
		while (i < GUIDE_N && len[i] < d)
			i++;
		float u = ((i - 1) + (d - len[i - 1]) / (len[i] - len[i - 1])) / GUIDE_N, v = 1 - u;
		*x = v * v * ax + 2 * v * u * cx + u * u * bx;
		*y = v * v * ay + 2 * v * u * cy + u * u * by;
		tx = 2 * v * (cx - ax) + 2 * u * (bx - cx);
		ty = 2 * v * (cy - ay) + 2 * u * (by - cy);
	}
	// up is 0 degrees, clockwise
	*angle = 0.36f + atan2f(tx, -ty) * 180 / (float)M_PI;
}

// the clip on frame f (1 to 29)
static void pathAt(int f)
{
	if (track) {
		pathX = track[f].x / PATH_UNIT;
		pathY = track[f].y / PATH_UNIT;
		pathRot = track[f].rot / 10.0f;
		return;
	}
	float p = (f - 1) / 28.0f;
	p += -0.4f * p * (1 - p); // acceleration -40
	guidePoint(p, &pathX, &pathY, &pathRot);
}

bool slingInit(const Room *room)
{
	slingCount = 0;
	for (int i = 0; i < room->entity_count && slingCount < MAX_SLINGS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_SLING)
			continue;
		// 8-12's: on BackGFX's frame 2, once the Clown Car is beaten
		if (e->text && paramFind(e->text, "bgframe") && clowncarBackFrame() < 1)
			continue;
		Sling *s = &slings[slingCount++];
		*s = (Sling){0};
		s->x = e->x - room->origin_x;
		s->y = e->y - room->origin_y;
		s->a = 1; s->d = 1;
		if (e->m[0] || e->m[1] || e->m[2] || e->m[3]) {
			s->a = e->m[0]; s->b = e->m[1]; s->c = e->m[2]; s->d = e->m[3];
		}
		const char *p = e->text ? e->text : "";
		s->rotation = paramNum(p, "rotation", atan2f(s->b, s->a) * 180 / (float)M_PI);
		s->track = paramFind(p, "trackclip") != NULL;
		s->xblast = paramNum(p, "xblast", 0);
		s->yblast = paramNum(p, "yblast", 0);
		// "box": Xtra/Blank Movieclip (-26.5, -8, 26.5, 8) at (0.4, 0.1), scaled 0.5648 x 1.25
		float hw = 26.5f * 0.564774f, hh = 8 * 1.25f, cx = 0.4f, cy = 0.1f;
		float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
		for (int k = 0; k < 4; k++) {
			float lx = cx + (k & 1 ? hw : -hw), ly = cy + (k & 2 ? hh : -hh);
			float wx = s->x + s->a * lx + s->c * ly, wy = s->y + s->b * lx + s->d * ly;
			x0 = fminf(x0, wx); x1 = fmaxf(x1, wx);
			y0 = fminf(y0, wy); y1 = fmaxf(y1, wy);
		}
		s->box[0] = x0; s->box[1] = y0; s->box[2] = x1; s->box[3] = y1;
		s->frame = 0;
		s->playing = true;
	}
	changing = false;
	pathFrame = 0;
	track = NULL;
	if (!strcmp(room->id, "3-3")) {
		track = path_3_3_sling;
		trackCount = PATH_3_3_SLING_COUNT;
	}
	if (!strcmp(room->id, "6-5")) { // "6-5 Sling Star Path", the same way
		track = path_6_5_sling;
		trackCount = PATH_6_5_SLING_COUNT;
	}
	if (!strcmp(room->id, "BC-3")) { // "BC-3SlingStar": frames 1-79 carry Mario up to warp1
		track = path_bc_3_sling;
		trackCount = PATH_BC_3_SLING_COUNT;
	}
	autoPath = false;
	for (int i = 0; i < (int)(sizeof(autoPaths) / sizeof(autoPaths[0])); i++)
		if (!strcmp(room->id, autoPaths[i].room)) {
			track = path_8_e5_3_sling;
			trackCount = PATH_8_E5_3_SLING_COUNT;
			autoPath = true;
			autoX = autoPaths[i].x;
			autoY = autoPaths[i].y;
		}
	if (!strcmp(room->id, "5-1")) { // "5-1 Sling Star Path": up to the top (frames 1-70)
		track = path_5_1_sling;
		trackCount = PATH_5_1_SLING_COUNT;
	}
	// trackclip names a clip of BackGFX: without one (8-12's "sst1") play() does nothing
	if (!track && strcmp(room->id, "C-13"))
		for (int i = 0; i < slingCount; i++)
			slings[i].track = false;
	return sheetKeep(&sheet, slingCount > 0, "romfs:/gfx/sling.t3x");
}

void slingExit(void)
{
	c13bgStop();
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	slingCount = 0;
	changing = false;
}

static bool inSling(const Mario *m)
{
	return m->action == ACT_SLING;
}

// Char moves a fifth of the way to the star's middle
static void pull(const Sling *s, Mario *m)
{
	m->rotation = s->rotation;
	m->x += (s->x - m->x) / 5;
	m->y += (s->y - m->y) / 5;
}

// back to frame 0, turning by 1 a tick whether the game is paused or not
static void letGo(Sling *s)
{
	cameraSetZoom(s->savecamzoom);
	s->handler = H_FREE;
	s->frame = -1; // gotoAndPlay(1): frame 0 comes next
	s->playing = true;
}

static void frameScript(Sling *s, Mario *m)
{
	switch (s->frame) {
	case 2:
		s->playing = false;
		s->count = 0;
		s->handler = H_WAIT;
		break;
	case 3:
		marioSlingGoto(m, 7); // "start"
		if (!inSling(m)) {
			cameraSetZoom(s->savecamzoom);
			s->handler = H_FREE;
		}
		cameraSetZoom(75);
		break;
	case 7:
		marioSlingGoto(m, 11); // "spin"
		if (fabsf(s->rotation) > 3)
			m->facing = s->rotation > 0 ? -1 : 1; // _xscale -100 or 100
		if (!inSling(m)) {
			s->frame = -1;
			s->playing = true;
			s->handler = H_NONE;
		}
		break;
	case 9:
		cameraSetZoom(50);
		break;
	case 15:
		marioSlingGoto(m, 20); // "fling"
		if (s->track && !pathFrame) { // _root.Course.BackGFX[trackclip].play()
			pathFrame = 1;
			pathX0 = track ? s->x : s->x - 0.65f;
			pathY0 = s->y;
			targetX = s->x + PATH_TARGET_X;
			targetY = s->y + PATH_TARGET_Y;
			pathSaveZoom = s->savecamzoom;
			pathAt(1);
			pathOldX = pathX;
			pathOldY = pathY;
			pathDiffX = pathDiffY = 0;
		}
		m->yspeed = s->yblast;
		m->xspeed = s->xblast;
		s->flingCount = 20;
		s->handler = H_FLING;
		break;
	case 24:
		cameraSetZoom(s->savecamzoom);
		break;
	case 29:
		s->handler = H_LAST;
		break;
	}
}

static bool canCatch(const Mario *m)
{
	MarioAction a = m->action;
	return a == ACT_NONE || a == ACT_SLING || a == ACT_SPIN || a == ACT_DIVE || a == ACT_FRONTFLIP;
}

static void pathUpdate(Mario *m, bool run)
{
	int last = track ? trackCount - 2 : 29; // 3-3's: frame 145 lets go
	if (track && pathFrame > last) {
		// "6-5 Sling Star Path", its last frame (115): PowerTimer = 1, the
		// Rainbow Star taken on the way (invisible) ends there
		if (track == path_6_5_sling)
			game.powerTimer = 1;
		pathFrame = 0;
		return;
	}
	if (pathFrame <= last) {
		m->followPath = true;
		if (!run)
			return;
		m->rotation = pathRot;
		m->yspeed = pathDiffY;
		m->xspeed = pathDiffX;
		m->x -= (m->x - (pathX0 + pathX)) / 10;
		m->y -= (m->y - (pathY0 + pathY)) / 10;
		pathDiffX = pathX - pathOldX;
		pathDiffY = pathY - pathOldY;
		pathOldX = pathX;
		pathOldY = pathY;
		if (++pathFrame <= last)
			pathAt(pathFrame);
		return;
	}
	// from frame 30 the clip plays on, paused or not
	if (pathFrame == 30) { // attackFrame = "none": hidden and held
		marioStartWarp(m);
		m->rotation = 0;
	}
	if (pathFrame >= 59) {
		cameraSetMaxZoomIn(250);
		cameraSetZoom(fminf(cameraZoomTarget() + 3, 250));
	}
	if (pathFrame < 106)
		pathFrame++;
	if (pathFrame == 64 && !c13bgPlaying() && !c13bgStart())
		pathFrame = 0;
	if (pathFrame >= 64 && c13bgUpdate(m)) {
		pathFrame = 0;
		if (roomFind("8-1")) {
			// C-13 BG, frame 275: changecourse("righttransition2", "8-1", 0, 0, 0, 0, true)
			c13bgStop();
			cameraSetMaxZoomIn(200);
			cameraSetZoom(pathSaveZoom);
			marioStopWarp(m);
			// Fluddpow = "", lvl8keyA to E false
			m->fludd = FLUDD_NONE;
			game.lvl8Keys = 0;
			worldWarpTo("8-1", 0, 0, "righttransition2", true);
			return;
		}
	}
	if (!pathFrame) {
		// course 8 isn't there: Mario comes back, the room and the camera as they were
		c13bgStop();
		cameraSetMaxZoomIn(200);
		cameraSetZoom(pathSaveZoom);
		marioStopWarp(m);
		worldStartIris();
	}
}

void slingRespawn(void)
{
	autoPath = false; // the path's frame 0: not while Char's attackFrame is "Respawn"
}

int slingPathFrame(void)
{
	return pathFrame;
}

void slingUpdate(Mario *m)
{
	bool run = !game.paused;
	float b[4];
	bool body = marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]);
	changing = false;
	if (autoPath && run) {
		autoPath = false;
		if (game.hp > 0) {
			m->x = m->prevX = autoX;
			m->y = m->prevY = autoY;
			m->facing = -1;
			marioStartSling(m);
			m->shownAction = ACT_SLING; // its clip from now on (no star caught him)
			marioSlingGoto(m, 20); // "fling"
			pathFrame = 1;
			pathX0 = autoX;
			pathY0 = autoY;
			pathAt(1);
			pathOldX = pathX;
			pathOldY = pathY;
			pathDiffX = pathDiffY = 0;
		}
	}
	if (pathFrame)
		pathUpdate(m, run);

	for (int i = 0; i < slingCount; i++) {
		Sling *s = &slings[i];
		switch (s->handler) {
		case H_WAIT:
			if (!run)
				break;
			s->angle += 0.5f;
			if (++s->count > 32)
				s->handler = H_ACTIVE;
			break;
		case H_ACTIVE:
			if (!run)
				break;
			s->angle += 1;
			if (body && b[0] <= s->box[2] && b[2] >= s->box[0] && b[1] <= s->box[3] && b[3] >= s->box[1] &&
			    canCatch(m) && m->air && m->yspeed > -7) {
				s->savecamzoom = cameraZoomTarget();
				cameraSetZoom(50);
				marioStartSling(m);
				s->handler = H_HOLD;
			}
			break;
		case H_HOLD:
			if (!run)
				break;
			pull(s, m);
			s->angle += 7;
			m->yspeed *= 0.6f;
			m->xspeed *= 0.6f;
			if (!inSling(m))
				letGo(s);
			else if (fabsf(m->spinSpeed) > 10 && m->slingCount >= 0 && m->slingCount <= 25) {
				s->playing = true;
				s->handler = H_THROW;
			}
			break;
		case H_THROW:
			s->playing = run;
			if (run) {
				pull(s, m);
				s->angle += 15;
			}
			break;
		case H_FLING: {
			float d = sqrtf(fabsf(21 - s->flingCount));
			changeY = s->yblast * 2 / d;
			changeX = s->xblast * 2 / d;
			changing = true;
			s->playing = run;
			if (run) {
				s->flingCount *= 0.8f;
				s->angle += s->flingCount;
			}
			break;
		}
		case H_LAST:
			s->playing = run;
			if (run)
				s->angle += 1;
			break;
		case H_FREE:
			s->angle += 1;
			break;
		}
		if (s->angle >= 360)
			s->angle -= 360;
		if (s->playing) {
			if (++s->frame >= SLING_BACK_FRAMES)
				s->frame = 0;
			frameScript(s, m);
		}
	}
}

bool slingCamera(float *x, float *y)
{
	if (track || pathFrame < 34)
		return false;
	*x = targetX;
	*y = targetY;
	return true;
}

bool slingCameraChange(float *x, float *y)
{
	*x = changeX;
	*y = changeY;
	return changing;
}

// placement of the star, then star2's motion, then the image
static void drawPart(const Sling *s, const SpriteFrame *sf, float dy, float x, float y)
{
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, sf->image);
	C3D_Mtx view, mt, full;
	C2D_ViewSave(&view);
	Mtx_Identity(&mt);
	mt.r[0].x = s->a;
	mt.r[0].y = s->c;
	mt.r[0].w = s->c * dy + x;
	mt.r[1].x = s->b;
	mt.r[1].y = s->d;
	mt.r[1].w = s->d * dy + y;
	Mtx_Multiply(&full, &view, &mt);
	C2D_ViewRestore(&full);
	C2D_DrawImageAt(img, sf->x, sf->y, 0.5f, NULL, 1, 1);
	C2D_ViewRestore(&view);
}

void slingDraw(float camX, float camY, bool front)
{
	const Room *room = worldRoom();
	if (!sheet || !room)
		return;
	for (int i = 0; i < slingCount; i++) {
		const Sling *s = &slings[i];
		float x = s->x + room->origin_x - camX, y = s->y + room->origin_y - camY;
		if (viewOutside(x, y, 80, 80, 80, 80))
			continue;
		// five points: a fifth of a turn is enough
		float t = fmodf(s->angle, 72);
		if (t < 0)
			t += 72;
		int k = (int)floorf(t * SLING_STEPS / 72 + 0.5f) % SLING_STEPS;
		int f = s->frame < 0 ? 0 : s->frame;
		float dy = sling_star2_y[f];
		int half = front ? 1 : 0;
		// behind Mario star2 is over the star, in front the other way around
		if (front) {
			drawPart(s, &sling_star_frames[1][half][k], dy, x, y);
			drawPart(s, &sling_star_frames[0][half][k], 0, x, y);
		} else {
			drawPart(s, &sling_star_frames[0][half][k], 0, x, y);
			drawPart(s, &sling_star_frames[1][half][k], dy, x, y);
		}
	}
}
