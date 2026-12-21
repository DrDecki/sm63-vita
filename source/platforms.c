// Moving platforms: the tipping logs, green platforms (moving, turning around
// a point, moving once touched), rotating blocks, falling logs and flipping
// platforms.
//
// In the original each one is drawn in BackGFX and attaches an invisible clip
// to Platforms (solid) or BPlatforms (semi-solid) that Mario's hitTest() sees.
// Here those clips are the collision shapes of collision.c. Each platform
// carries Mario along itself, like its onEnterFrame does.

#include <math.h>
#include <stdlib.h>
#include "platforms.h"
#include "steps.h"
#include "camera.h"
#include "collision.h"
#include "objects.h"
#include "object_sprites.h"
#include "platform_masks.h"
#include "params.h"
#include "game.h"

#define MAX_PLATFORMS 256
#define DEG ((float)M_PI / 180)

typedef struct {
	EntityKind kind;
	const char *p;           // its settings
	int bgframe;             // port: only on this frame of BackGFX (0: all), see platformsBackFrame
	bool hidden;
	float x, y;              // the clip drawn in BackGFX
	float homeX, homeY;      // where it's placed in BackGFX
	float rot, sx, sy, alpha;
	int shape;               // the attached clip
	float cx, cy;            // where it is
	int image;               // atlas image
	bool landed;
	// tipping log
	float scale, rotspeed;
	bool land;
	// moving: _root's DirectionX/Y, distances, accelerations, speeds
	bool right, up;
	float distX, distY, accelX, accelY, speedX, speedY, offX, offY;
	float curX, curY, countX, countY;
	float plY;               // the visible part ("pl") is lowered while going up
	// turning around a point
	float angle, dist, speed, plx, ply, oldx, oldy, diffx, diffy;
	float armScale;
	int armImage;
	int dots;
	// touch-move
	bool moving, saveRight, saveUp;
	float saveX, saveY;
	int count, spincount, disappearCount;
	float disappearSpeed, reappearSpeed;
	// rotating block
	bool rotRight;
	float rotSpeed, rotWait;
	// falling log
	bool fall;
	int startcount, timefall, fallcount;
	float yspeed, returnX, returnY, fallAmount, fallWait, quake;
	// Goonie
	int label, shown, animFrame, upcount, downcount, moveup, movedown;
	bool divePlaying;
	float xscale;
} Platform;

enum { GOONIE_FLY, GOONIE_RIDE, GOONIE_DIVE };

static Platform platforms[MAX_PLATFORMS];
static int count;
static bool paused;
static int originX, originY; // drawing is in room pixels
static float roomX0, roomY0, roomX1, roomY1; // CamEdge's bounds, roughly

static float frand(void)
{
	return rand() / (RAND_MAX + 1.0f);
}

// _root.groundFriction
static float gf(float a, float b, float c)
{
	return groundFrictionF(a, b, c);
}

static void startMoving(Platform *p, float defDistX, float defAccelX, float defSpeedX)
{
	const char *s = p->p;
	p->right = paramIs(s, "DirectionX", "Right", true);
	p->up = paramIs(s, "DirectionY", "Up", true);
	p->distX = paramNum(s, "distanceX", defDistX);
	p->distY = paramNum(s, "distanceY", 0);
	p->accelX = paramNum(s, "accelX", defAccelX);
	p->accelY = paramNum(s, "accelY", 0);
	p->speedX = paramNum(s, "speedX", defSpeedX);
	p->speedY = paramNum(s, "speedY", 0);
	p->offX = paramNum(s, "Xoffstart", 0);
	p->offY = paramNum(s, "Yoffstart", 0);
	p->curX = p->curY = 0;
	p->countX = p->speedX + p->offX;
	p->countY = p->speedY + p->offY;
}

// the back and forth shared by all of them
static void stepMoving(Platform *p)
{
	if (++p->countX >= p->distX) {
		p->countX = 0;
		p->right = !p->right;
	}
	p->curX += p->right ? p->accelX : -p->accelX;
	if (++p->countY >= p->distY) {
		p->countY = 0;
		p->up = !p->up;
	}
	p->curY += p->up ? -p->accelY : p->accelY;
	p->curX = fminf(fmaxf(p->curX, -p->speedX), p->speedX);
	p->curY = fminf(fmaxf(p->curY, -p->speedY), p->speedY);
	p->x += p->curX;
	p->y += p->curY;
}

static float greenScale(int scale)
{
	// "Moving Green Code": _xscale 100, 150 or 200
	return scale == 1 ? 1 : scale == 3 ? 2 : 1.5f;
}

static int clampi(int v, int lo, int hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

static void addPlatforms(const Room *room, bool switched);

bool platformsInit(const Room *room)
{
	count = 0;
	paused = false;
	originX = room->origin_x;
	originY = room->origin_y;
	roomX0 = -room->origin_x;
	roomY0 = -room->origin_y;
	roomX1 = room->width - room->origin_x;
	roomY1 = room->height - room->origin_y;
	addPlatforms(room, false);
	return true;
}

// the platforms that come with a Switch
void platformsBackFrame(int frame)
{
	for (int i = 0; i < count; i++) {
		Platform *p = &platforms[i];
		if (p->bgframe > 0 && p->hidden && p->bgframe == frame) {
			p->hidden = false;
			colEnableShape(p->shape, true);
			colPlaceShape(p->shape, p->x, p->y, 0, greenScale(p->scale), 1);
		}
	}
}

void platformsAddSwitched(const Room *room)
{
	addPlatforms(room, true);
}

static void addPlatforms(const Room *room, bool switched)
{
	for (int i = 0; i < room->entity_count && count < MAX_PLATFORMS; i++) {
		const RoomEntity *e = &room->entities[i];
		if ((e->kind < ENT_TIPPING_LOG || e->kind > ENT_FALLING_LOG) && e->kind != ENT_GOONIE && e->kind != ENT_FLIPPING_PL)
			continue;
		if (!ENTITY_SWITCHED(e) != !switched)
			continue;
		Platform *p = &platforms[count];
		*p = (Platform){ 0 };
		p->kind = e->kind;
		p->p = e->text;
		p->x = e->x - room->origin_x;
		p->y = e->y - room->origin_y;
		p->homeX = p->x;
		p->homeY = p->y;
		p->sx = p->sy = 1;
		if (e->m[0] || e->m[3]) {
			p->sx = e->m[0];
			p->sy = e->m[3];
		}
		p->alpha = 1;
		const char *s = e->text;
		switch (e->kind) {
		case ENT_TIPPING_LOG:
			p->scale = paramNum(s, "scale", 1);
			p->image = obj_anim_tipping_log[clampi((int)roundf(p->scale), 1, 4) - 1];
			p->shape = colAddShape(&mask_tipping_log, true);
			colPlaceShape(p->shape, p->x, p->y, 0, p->scale, 1);
			break;
		case ENT_MOVING_GREEN:
		case ENT_TOUCH_GREEN: {
			int sc = clampi((int)paramNum(s, "scale", 2), 1, 3);
			p->scale = sc;
			p->image = obj_anim_green_pl[sc - 1];
			startMoving(p, 25, 1, 5);
			if (e->kind == ENT_MOVING_GREEN) {
				// the clip starts one step back
				p->y += p->up ? -p->speedY : p->speedY;
				p->x += p->speedX;
			} else {
				p->disappearCount = (int)paramNum(s, "disapearcount", 32);
				p->disappearSpeed = paramNum(s, "disapearspeed", 20) / 100;
				p->reappearSpeed = paramNum(s, "reapearspeed", p->disappearSpeed * 100) / 100;
				p->saveX = p->x;
				p->saveY = p->y;
				p->saveRight = p->right;
				p->saveUp = p->up;
			}
			p->shape = colAddShape(&mask_green_pl, true);
			colPlaceShape(p->shape, p->x, p->y, 0, greenScale(sc), 1);
			// port: "bgframe": on a later frame of BackGFX only (8-6's, shown by the Toad)
			p->bgframe = (int)paramNum(s, "bgframe", 0);
			if (p->bgframe > 0) {
				p->hidden = true;
				colEnableShape(p->shape, false);
			}
			break;
		}
		case ENT_GREEN_CIRCLE: {
			int sc = clampi((int)paramNum(s, "scale", 2), 1, 3);
			p->scale = sc;
			// port: "filter": the AdjustColorFilter of the instance (Snowman's Land)
			bool hue = paramIs(s, "filter", "hue80", false), grey = paramIs(s, "filter", "grey", false);
			p->image = hue ? obj_anim_green_pl_hue[sc - 1] : grey ? obj_anim_green_pl_grey[sc - 1] : obj_anim_green_pl[sc - 1];
			p->armImage = hue ? obj_anim_pl_arm_hue[0] : grey ? obj_anim_pl_arm_grey[0] : obj_anim_pl_arm[0];
			p->angle = paramNum(s, "angle", 0);
			p->dist = paramNum(s, "distance", 50);
			p->speed = paramNum(s, "speed", 5);
			p->dots = paramNum(s, "dotdistance", 20) < 360 ? (int)paramNum(s, "dotdistance", 20) : 0;
			p->armScale = paramNum(s, "armscale", 0);
			p->plx = p->oldx = -sinf(p->angle * DEG) * p->dist;
			p->ply = p->oldy = cosf(p->angle * DEG) * p->dist;
			p->shape = colAddShape(&mask_green_pl, true);
			colPlaceShape(p->shape, p->x, p->y, 0, greenScale(sc), 1);
			break;
		}
		case ENT_ROT_BLOCK: {
			startMoving(p, 0, 0, 0);
			p->y += p->up ? -p->speedY : p->speedY;
			p->x += p->speedX;
			// scale = _width (7-3, 8-3, 8-8...): the clip's width as placed, its
			// first frame being 101 pixels wide (the cube and its outline)
			float sc = paramIs(s, "scale", "_width", false) ? 1.01f * (e->m[0] || e->m[1] ? hypotf(e->m[0], e->m[1]) : 1) : paramNum(s, "scale", 80) / 100;
			p->sx = p->sy = sc;
			int type = (int)paramNum(s, "blocktype", 1);
			// gotoAndStop(blocktype): the frames the rooms use
			static const s8 types[] = {1, 2, 8, 21, 5, 24, 25, 26, 12, 16, 17, 3, 7, 18, 30, 6, 22, 27, 28, 4, 9, 10, 11, 19, 23}; // 18: 2-4's ice blocks, 6: Hazy Maze Cave's rock, 22/27/28: Tall Tall Mountain; 4, 9, 10, 11, 19, 23: Boo's Mansion, Lethal Lava Land, Bowser's Castle, the mini courses
			p->image = obj_anim_rot_block[0];
			for (int k = 0; k < (int)sizeof(types); k++)
				if (types[k] == type)
					p->image = obj_anim_rot_block[k];
			p->rotRight = paramIs(s, "rotdirection", "Right", false);
			p->rotSpeed = paramNum(s, "rotspeed", 3);
			p->rotWait = paramNum(s, "rotwait", 72);
			p->shape = colAddShape(&mask_rot_block, false);
			colPlaceShape(p->shape, p->x, p->y, 0, sc, sc);
			break;
		}
		case ENT_FLIPPING_PL:
			// pl.gotoAndStop(scale); FlippingPLGround is scaled instead
			p->scale = paramNum(s, "scale", 1);
			p->speed = paramNum(s, "speed", 3);
			p->image = obj_anim_flipping_pl[clampi((int)p->scale, 1, 2) - 1];
			p->rot = atan2f(e->m[1], e->m[0] ? e->m[0] : (e->m[1] ? 0 : 1)) / DEG;
			p->sx = p->sy = 1;
			p->shape = colAddShape(&mask_flipping_pl, false);
			colPlaceShape(p->shape, p->x, p->y, p->rot, p->scale, p->scale);
			break;
		case ENT_FALLING_LOG:
			p->image = obj_anim_falling_log[0];
			p->fallAmount = paramNum(s, "fallamount", 24);
			p->fallWait = paramNum(s, "fallwait", 10);
			p->quake = paramNum(s, "quakeamount", 3);
			p->shape = colAddShape(&mask_falling_log, true);
			colPlaceShape(p->shape, p->x, p->y, 0, 1, 1);
			break;
		case ENT_GOONIE:
			p->xscale = paramNum(s, "_xscale", 100) / 100;
			p->speedY = paramNum(s, "speedY", -0.7f - frand() * 0.25f);
			p->moveup = (int)paramNum(s, "moveup", 250);
			p->movedown = (int)paramNum(s, "movedown", 45);
			p->speedX = paramNum(s, "speedX", p->xscale > 0 ? -2 - frand() * 0.5f : 2 + frand() * 0.5f);
			p->upcount = rand() % p->moveup;
			p->label = p->shown = GOONIE_FLY;
			// clip.gotoAndPlay(random(18)): a frame from 1 to 17
			p->animFrame = rand() % 18;
			if (p->animFrame > 0)
				p->animFrame--;
			p->shape = colAddShape(&mask_goonie, true);
			colPlaceShape(p->shape, p->x, p->y, 0, p->xscale, 1);
			break;
		default:
			break;
		}
		p->cx = p->x;
		p->cy = p->y;
		count++;
	}
}

void platformsPause(bool on)
{
	paused = on;
}

// this.hitTest(x, y, true) on the tipping log drawn in BackGFX: its bitmaps
static bool logHit(const Platform *p, float x, float y)
{
	const ObjectFrame *f = &object_frames[p->image];
	float dx = x - p->x, dy = y - p->y, c = cosf(p->rot * DEG), s = sinf(p->rot * DEG);
	float lx = c * dx + s * dy, ly = -s * dx + c * dy;
	return lx >= f->f.x && lx < f->f.x + f->w && ly >= f->f.y && ly < f->f.y + f->h;
}

static void updateTippingLog(Platform *p, Mario *m)
{
	float scale = p->scale;
	p->rotspeed = gf(p->rotspeed, 0.15f, 1.05f);
	float distance = (m->x - p->x) / scale;
	float k = (scale - 1) / 2 + 1;
	if (logHit(p, m->x, m->y)) {
		stepsSet(SFX_STEP_WETWOOD); // changestep = 3, StepSound = "step-wetwood"
		p->land = true;
		m->x += p->rot / 7;
		p->rotspeed += distance / 5 / k;
		p->rotspeed -= p->rot - gf(p->rot, 0.3f / scale, 0.07f / scale + 1);
	} else {
		if (p->land) {
			m->xspeed += (p->rot / 5 - m->xspeed) / 3;
			if (m->yspeed < -3)
				p->rotspeed += distance * 2 / k;
		}
		p->land = false;
		p->rotspeed -= p->rot - gf(p->rot, 1 / scale, 0.12f / scale + 1);
	}
	p->rot += p->rotspeed / 20;
	if (p->rot >= 80 || p->rot <= -80)
		p->rotspeed *= -0.7f;
	p->rot = fminf(fmaxf(p->rot, -80), 80);
	colPlaceShape(p->shape, p->x, p->y, p->rot, scale, 1);
}

// GreenPLcode: carries Mario if his feet, moved by dy + off, are in its box
static void carry(Platform *p, Mario *m, float dx, float dy, float off, float minYspeed, float landDiv, float leaveDiv)
{
	if (colShapeBoxHit(p->shape, m->x, m->y + dy + off) && m->yspeed > minYspeed) {
		m->x += dx;
		m->y += dy;
		m->xspeed = gf(m->xspeed, 0.3f, 1.1f);
		if (!p->landed)
			m->xspeed -= dx / landDiv;
		p->landed = true;
	} else {
		if (p->landed) {
			m->xspeed += dx;
			m->yspeed += dy / leaveDiv;
		}
		p->landed = false;
	}
}

static bool near(const Platform *p, float camX, float camY, float range)
{
	return fabsf(camX - p->x) < range && fabsf(camY - p->y) < range;
}

static void updateMovingGreen(Platform *p, Mario *m, float camX, float camY)
{
	p->plY = p->curY < 0 ? -p->curY : 0;
	stepMoving(p);
	if (near(p, camX, camY, 600)) {
		carry(p, m, p->curX, p->curY, 3, -1, 2, 1);
		colPlaceShape(p->shape, p->x, p->y, 0, greenScale(p->scale), 1);
	}
}

static void updateTouchGreen(Platform *p, Mario *m)
{
	if (p->moving) {
		p->plY = p->curY < 0 ? -p->curY : 0;
		stepMoving(p);
		if (p->count++ >= p->disappearCount) {
			p->alpha -= p->disappearSpeed;
			if (p->alpha <= 0) {
				if (p->landed) {
					m->xspeed += p->curX;
					m->yspeed += p->curY;
				}
				p->landed = false;
				startMoving(p, 25, 1, 5);
				p->right = p->saveRight;
				p->up = p->saveUp;
				p->x = p->saveX;
				p->y = p->saveY;
				p->moving = false;
				p->count = 0;
			}
		}
	} else {
		p->alpha += p->reappearSpeed;
	}
	p->alpha = fminf(fmaxf(p->alpha, 0), 1);
	if (p->alpha >= 0.5f) {
		bool was = p->landed;
		carry(p, m, p->curX, p->curY, 4, -3, 2, 1);
		if (p->landed && p->alpha >= 1)
			p->moving = true;
		(void)was;
	}
	colPlaceShape(p->shape, p->x, p->y, 0, greenScale(p->scale), 1);
}

static void updateGreenCircle(Platform *p, Mario *m, float camX, float camY)
{
	p->ply += p->diffy;
	p->angle += p->speed;
	float nx = -sinf(p->angle * DEG) * p->dist, ny = cosf(p->angle * DEG) * p->dist;
	p->diffy = ny - p->oldy;
	p->diffx = nx - p->oldx;
	p->oldx = nx;
	p->oldy = ny;
	p->plx += p->diffx;
	p->ply += p->diffy;
	if (near(p, camX, camY, 600 + p->dist * 2)) {
		carry(p, m, p->diffx, p->diffy, 4, -3, 2, 1);
		colPlaceShape(p->shape, p->x + p->plx, p->y + p->ply, 0, greenScale(p->scale), 1);
	}
	p->ply -= p->diffy;
}

static void updateRotBlock(Platform *p, Mario *m, float camX, float camY)
{
	if (++p->count > p->rotWait) {
		p->spincount++;
		if (p->spincount * p->rotSpeed <= 90) {
			p->rot += p->rotRight ? p->rotSpeed : -p->rotSpeed;
			colPlaceShape(p->shape, p->cx, p->cy, p->rot, p->sx, p->sy);
			if (colShapeHit(p->shape, m->x, m->y))
				m->x += p->rotRight ? p->rotSpeed : -p->rotSpeed;
		} else {
			p->count = p->spincount = 0;
			p->rot = roundf(p->rot / 90) * 90;
		}
	}
	// it shakes before turning
	if (p->count + 20 > p->rotWait && p->count < p->rotWait)
		p->rot = roundf(p->rot / 90) * 90 + frand() * 5 - 2.5f;
	stepMoving(p);
	colPlaceShape(p->shape, p->cx, p->cy, p->rot, p->sx, p->sy);
	if (near(p, camX, camY, 600)) {
		if (colShapeHit(p->shape, m->x, m->y) && !m->air) {
			stepsSet(SFX_STEP); // changestep = 3, StepSound = "Mario-Step"
			m->x += p->curX;
			m->y += p->curY;
			m->xspeed = gf(m->xspeed, 0.15f, 1.05f);
			if (!p->landed)
				m->xspeed -= p->curX;
			p->landed = true;
		} else {
			if (p->landed) {
				m->xspeed += p->curX;
				m->yspeed += p->curY / 2;
			}
			p->landed = false;
		}
		p->cx = p->x;
		p->cy = p->y + (p->curY < 0 ? p->curY : 0);
		colPlaceShape(p->shape, p->cx, p->cy, p->rot, p->sx, p->sy);
	}
}

// "Flipping PL": it turns by speed every frame, and its ground carries Mario
// around its center while his feet (3 lower) are on it
static void updateFlippingPL(Platform *p, Mario *m)
{
	p->rot += p->speed;
	float xd = p->x - m->x, yd = p->y - m->y;
	float d = sqrtf(xd * xd + yd * yd), a = atan2f(yd, xd);
	float xdiff = cosf(a) * d - cosf(a + p->speed * DEG) * d;
	float ydiff = sinf(a) * d - sinf(a + p->speed * DEG) * d;
	if (colShapeHit(p->shape, m->x, m->y + 3)) {
		m->x += xdiff;
		m->y += ydiff;
		if (!p->landed)
			m->xspeed -= xdiff;
		p->landed = true;
	} else {
		if (p->landed) {
			m->xspeed += xdiff;
			m->yspeed += ydiff;
		}
		p->landed = false;
	}
	// the ground takes the clip's _rotation after that
	colPlaceShape(p->shape, p->x, p->y, p->rot, p->scale, p->scale);
}

static void updateFallingLog(Platform *p, Mario *m, float camX, float camY)
{
	if (p->startcount < 5)
		p->startcount++;
	if (p->startcount <= 3 || !near(p, camX, camY, 600))
		return;
	if (!p->fall) {
		p->alpha = fminf(p->alpha + 0.1f, 1);
		if (near(p, camX, camY, 200) && p->alpha >= 1 && colShapeBoxHit(p->shape, m->x, m->y)) {
			p->returnX = p->cx;
			p->returnY = p->cy;
			p->timefall = p->fallcount = 0;
			p->fall = true;
		}
	}
	if (p->fall) {
		p->timefall++;
		if (p->timefall > p->fallWait) {
			p->fallcount++;
			p->yspeed += marioGravity; // _root.gravity
			p->yspeed = gf(p->yspeed, 0.1f, 1.05f);
		} else {
			p->cy = p->returnY + (frand() * p->quake - frand() * p->quake);
			p->cx = p->returnX + (frand() * p->quake - frand() * p->quake);
			if (p->timefall == p->fallWait) {
				p->cx = p->returnX;
				p->cy = p->returnY;
			}
		}
		colPlaceShape(p->shape, p->cx, p->cy, 0, 1, 1);
		if (colShapeBoxHit(p->shape, m->x, m->y)) {
			m->y += p->yspeed;
			p->landed = true;
		} else {
			if (p->landed)
				m->yspeed += p->yspeed;
			p->landed = false;
		}
		p->cy += p->yspeed;
		if (p->fallcount > p->fallAmount - 10)
			p->alpha = fmaxf(p->alpha - 0.1f, 0);
		if (p->fallcount > p->fallAmount) {
			p->fallcount = 0;
			p->yspeed = 0;
			p->cx = p->returnX;
			p->cy = p->returnY;
			p->fall = false;
		}
		colPlaceShape(p->shape, p->cx, p->cy, 0, 1, 1);
	}
	p->x = p->cx;
	p->y = p->cy;
}

// a flying platform that goes around the room, diving now and then
static void updateGoonie(Platform *p, Mario *m)
{
	if (p->label == GOONIE_FLY) {
		p->upcount++;
		// "wingdive" is set on frames 7 and 15 of "Goonie Flying"
		if (p->upcount > p->moveup && (p->animFrame == 6 || p->animFrame == 14)) {
			p->label = GOONIE_DIVE;
			p->upcount = 0;
			p->downcount = rand() % (p->movedown / 2 + 1);
		}
	} else if (p->label == GOONIE_DIVE) {
		if (++p->downcount > p->movedown) {
			p->divePlaying = true;
			p->upcount = rand() % (p->moveup / 2 + 1);
			p->downcount = 0;
		}
	}
	float sx = p->speedX, sy;
	if (p->label == GOONIE_RIDE) {
		sy = 1 / 1.5f;
	} else if (p->label == GOONIE_DIVE) {
		sy = 1.5f;
		sx = p->speedX * 1.5f;
	} else {
		sy = p->speedY;
	}
	// going up, its platform is tested where it was
	float py = p->cy - (sy < 0 ? sy : 0);
	colPlaceShape(p->shape, p->cx, py, 0, p->xscale, 1);
	if (!paused) {
		if (colShapeHit(p->shape, m->x, m->y)) {
			m->x += sx;
			m->y += sy;
			m->xspeed = gf(m->xspeed, 0.3f, 1.1f);
			if (!p->landed) {
				m->xspeed -= sx;
				p->label = GOONIE_RIDE;
			}
			p->landed = true;
		} else {
			if (p->landed) {
				p->label = GOONIE_FLY;
				m->xspeed += sx;
				m->yspeed += sy / 2;
			}
			p->landed = false;
		}
	}
	p->x += sx;
	p->y += sy;
	float w = roomX1 - roomX0, h = roomY1 - roomY0;
	if (p->x > roomX1 + 5) p->x -= w;
	if (p->x < roomX0 - 5) p->x += w;
	if (p->y > roomY1 + 5) p->y -= h;
	if (p->y < roomY0 - 5) p->y += h;
	p->cx = p->x;
	p->cy = p->y;
	colPlaceShape(p->shape, p->cx, p->cy, 0, p->xscale, 1);

	// the clip of its label plays; a new label starts its clip over
	if (p->label != p->shown) {
		p->shown = p->label;
		p->animFrame = 0;
		p->divePlaying = false;
	} else if (p->label == GOONIE_FLY) {
		p->animFrame = (p->animFrame + 1) % 18;
	} else if (p->label == GOONIE_RIDE) {
		p->animFrame = (p->animFrame + 1) % 9;
	} else if (p->divePlaying && p->animFrame < 3) {
		// the last frame of "Goonie Diving" sets frame = "fly"
		if (++p->animFrame == 3)
			p->label = GOONIE_FLY;
	}
}

void platformsUpdate(Mario *m, float camX, float camY)
{
	for (int i = 0; i < count; i++)
		if (platforms[i].kind == ENT_GOONIE)
			updateGoonie(&platforms[i], m); // they fly on during cutscenes
	if (paused)
		return;
	for (int i = 0; i < count; i++) {
		Platform *p = &platforms[i];
		if (p->hidden)
			continue;
		switch (p->kind) {
		case ENT_TIPPING_LOG:
			if (near(p, camX, camY, 600))
				updateTippingLog(p, m);
			break;
		case ENT_MOVING_GREEN: updateMovingGreen(p, m, camX, camY); break;
		case ENT_TOUCH_GREEN:  updateTouchGreen(p, m); break;
		case ENT_GREEN_CIRCLE: updateGreenCircle(p, m, camX, camY); break;
		case ENT_ROT_BLOCK:    updateRotBlock(p, m, camX, camY); break;
		case ENT_FALLING_LOG:  updateFallingLog(p, m, camX, camY); break;
		case ENT_FLIPPING_PL:  updateFlippingPL(p, m); break;
		default: break;
		}
	}
}

bool platformsMovingGreen(float x, float y, float *nowY, float *speedY)
{
	for (int i = 0; i < count; i++) {
		const Platform *p = &platforms[i];
		if (p->kind == ENT_MOVING_GREEN && fabsf(p->homeX - x) <= 1.5f && fabsf(p->homeY - y) <= 1.5f) {
			*nowY = p->y;
			*speedY = p->curY;
			return true;
		}
	}
	return false;
}

static void draw(int image, float x, float y, float rot, float sx, float sy, float alpha)
{
	if (alpha <= 0)
		return;
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	objectsDrawSpriteEx(image, x, y, sx, sy, rot, alpha < 1 ? &tint : NULL);
}

void platformsDraw(float camX, float camY)
{
	for (int i = 0; i < count; i++) {
		const Platform *p = &platforms[i];
		if (p->hidden)
			continue;
		float x = p->x + originX - camX, y = p->y + originY - camY;
		float reach = p->kind == ENT_GREEN_CIRCLE ? p->dist + 60 : 200;
		if (viewOutside(x, y, reach, reach, reach, reach))
			continue;
		switch (p->kind) {
		case ENT_GREEN_CIRCLE:
			// port: "tint": the instance's AdjustColorFilter (Lethal Lava Land)
			objectsSetTint(objectsTintOf(p->p));
			for (int a = 0; p->dots > 0 && a < 360; a += p->dots)
				draw(obj_anim_path_dot[0], x - sinf(a * DEG) * p->dist, y + cosf(a * DEG) * p->dist, 0, 1, 1, 1);
			if (p->armScale > 0)
				draw(p->armImage, x + p->plx, y + p->ply, atan2f(p->ply, p->plx) / DEG + 90, 1, p->armScale / 100, 1);
			draw(p->image, x + p->plx, y + p->ply, 0, 1, 1, 1);
			objectsSetTint(0);
			break;
		case ENT_GOONIE: {
			int img = p->shown == GOONIE_FLY ? obj_anim_goonie_fly[p->animFrame] :
			          p->shown == GOONIE_RIDE ? obj_anim_goonie_ride[p->animFrame] : obj_anim_goonie_dive[p->animFrame];
			draw(img, x, y + (p->shown == GOONIE_DIVE ? 8 : 0), 0, p->xscale, 1, 1);
			break;
		}
		case ENT_MOVING_GREEN:
		case ENT_TOUCH_GREEN:
			// port: "tint": the AdjustColorFilter of the instance (8-E3-1's is blue)
			objectsSetTint(objectsTintOf(p->p));
			draw(p->image, x, y + p->plY, 0, 1, 1, p->alpha);
			objectsSetTint(0);
			break;
		default: {
			// its instance's tint (Boo's Mansion's yellow and green planks), "tintc" and "tintm"
			const char *c = paramFind(p->p, "tintc");
			if (c && p->alpha > 0) {
				unsigned v = strtoul(c, NULL, 16);
				C2D_ImageTint t;
				C2D_PlainImageTint(&t, C2D_Color32(v >> 16, v >> 8 & 0xFF, v & 0xFF, (u8)(fminf(p->alpha, 1) * 255)),
				                   paramNum(p->p, "tintm", 1));
				objectsDrawSpriteEx(p->image, x, y, p->sx, p->sy, p->rot, &t);
			} else {
				draw(p->image, x, y, p->rot, p->sx, p->sy, p->alpha);
			}
			break;
		}
		}
	}
}
