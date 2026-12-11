// Rainbow Ride's objects: see rainbow.h. Places are those of the ActionScript
// code (the room's origin at 0, 0).

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "rainbow.h"
#include "camera.h"
#include "collision.h"
#include "game.h"
#include "params.h"
#include "path_table.h"
#include "sfx.h"
#include "rainbow_sprites.h"

#define DEG ((float)M_PI / 180)

static C2D_SpriteSheet sheet;
static int originX, originY;

static float frand(void)
{
	return rand() / (RAND_MAX + 1.0f);
}

// _rotation is kept between -180 and 180
static float wrapAngle(float a)
{
	a = fmodf(a, 360);
	if (a > 180)
		a -= 360;
	else if (a <= -180)
		a += 360;
	return a;
}

// ---------- carpets ----------

// "7-1 Carpet 1" (and the others): frame 0: stop(), played = landedon = false;
// onEnterFrame: while the game isn't paused or held, play() once played, and
// played = true once landedon with Char.yspeed >= -3 (else stop()). The last
// frame goes back to the first (gotoAndStop(1)), but 7-3's entrance carpet
// stops there for good (stop(), onEnterFrame = null). The "Rainbow Carpet
// Code" moved along the guide attaches its ground to BPlatforms once, moves it
// to where it is and carries Mario on it; on the frames without it the ground
// stays where it was. 7-2's "7-2 Moving Block" is the same with a "Custom
// Moving Platform", whose ground is in Platforms. 8-10's "8-10 Carpet Platform"
// too, with a green platform ("8-10 Carpet Platform Clip") and its
// "8-10CarpetPlatformBClip" ground in BPlatforms.
#define MAX_CARPETS 2
typedef struct {
	const PathFrame *path;
	int count;
	float x, y;         // the path clip in BackGFX
	bool entrance;      // 7-3's: stops on its last frame for good
	bool block;         // 7-2's Moving Block
	bool green;         // 8-10's green platform
	bool m32;           // M3-2's: no friction on Mario, _y++ while it goes down
	int frame;
	bool playing, played, landedon, dead;
	// the guided clip, not there on the frames without it
	bool present;
	int wait;           // ticks before its onEnterFrame runs (its frames 0 and 1)
	float lx, ly;       // its _x, _y in the path clip
	float px, py;       // where it was a tick ago: drawn in between (the screen is ~60 Hz)
	float oldx, oldy, diffx, diffy, olderx, oldery, accelx, accely;
	bool landed;        // its ground's landedon
	int shape;
	int pic;            // "Rainbow Carpet Clip": 9 pictures, 2 frames each
} Carpet;

static Carpet carpets[MAX_CARPETS];
static int carpetCount;

static void addCarpet(const PathFrame *path, int count, float x, float y, bool entrance, bool block)
{
	if (carpetCount >= MAX_CARPETS)
		return;
	Carpet *c = &carpets[carpetCount++];
	memset(c, 0, sizeof(*c));
	c->path = path;
	c->count = count;
	c->x = x;
	c->y = y;
	c->entrance = entrance;
	c->block = block;
	c->present = !path[0].hidden;
	c->wait = 2;
	c->lx = path[0].x / PATH_UNIT;
	c->ly = path[0].y / PATH_UNIT;
	c->px = c->lx;
	c->py = c->ly;
	c->shape = colAddShape(block ? &rb_mask_block : &rb_mask_carpet, !block);
	colPlaceShape(c->shape, c->x + c->lx, c->y + c->ly, 0, 1, 1);
}

static void addGreenCarpet(const PathFrame *path, int count, float x, float y)
{
	addCarpet(path, count, x, y, false, false);
	Carpet *c = &carpets[carpetCount - 1];
	c->green = true;
	colSetShapeMask(c->shape, &rb_mask_green);
	colPlaceShape(c->shape, c->x + c->lx, c->y + c->ly, 0, 1, 1);
}

// "M3-2 Carpet PL": a Custom Moving Platform of its own ("M3-2CarpetPLGround" in
// Platforms) whose code doesn't slow Mario down (groundFriction commented out)
// and adds _y++ while it goes down (diffy > 0)
static void addM32Carpet(const PathFrame *path, int count, float x, float y)
{
	addCarpet(path, count, x, y, false, true);
	Carpet *c = &carpets[carpetCount - 1];
	c->m32 = true;
	colSetShapeMask(c->shape, &rb_mask_m32);
	colPlaceShape(c->shape, c->x + c->lx, c->y + c->ly, 0, 1, 1);
}

static void carpetFrame(Carpet *c, int frame)
{
	c->frame = frame;
	const PathFrame *f = &c->path[frame];
	if (f->hidden) {
		c->present = false;
		return;
	}
	if (!c->present) {
		// a new clip: its frame 1 sets newx, oldx... to its _x, olderx to its _x too
		c->present = true;
		c->wait = 2;
		c->pic = 0;
	}
	float nx = f->x / PATH_UNIT, ny = f->y / PATH_UNIT;
	if (fabsf(nx - c->lx) > 16 || fabsf(ny - c->ly) > 16) {
		c->px = nx; // back to the start: no sliding across
		c->py = ny;
	}
	c->lx = nx;
	c->ly = ny;
}

static void updateCarpet(Carpet *c, Mario *m)
{
	c->px = c->lx;
	c->py = c->ly;
	// the timeline
	if (c->playing) {
		if (c->frame + 1 >= c->count - 1) {
			if (c->entrance) {
				// stop(); onEnterFrame = null
				carpetFrame(c, c->count - 1);
				c->playing = false;
				c->dead = true;
			} else {
				// gotoAndStop(1): frame 0's stop(), played = landedon = false
				carpetFrame(c, 0);
				c->playing = c->played = c->landedon = false;
			}
		} else {
			carpetFrame(c, c->frame + 1);
		}
	}
	// the path clip's onEnterFrame
	if (!c->dead) {
		if (!game.playpause) {
			if (c->played)
				c->playing = true;
			if (c->landedon && m->yspeed >= -3)
				c->played = true;
		} else {
			c->playing = false;
		}
	}
	if (!c->present)
		return;
	c->pic = (c->pic + 1) % 18;
	if (c->wait > 0) {
		if (--c->wait == 0) {
			c->oldx = c->olderx = c->lx;
			c->oldy = c->oldery = c->ly;
			c->diffx = c->diffy = c->accelx = c->accely = 0;
		}
		return;
	}
	// the clip's onEnterFrame: Mario carried by what the ground did last tick
	float dx = c->diffx + c->accelx, dy = c->diffy + c->accely;
	// port: the original tests only where the ground is going (dy); on 7-1's
	// second carpet, whose diagonal starts at full speed, that test missed
	// Mario standing on it, and once his yspeed was under -3 nothing kept
	// him on it any more (the shapes here are pixel masks, the original's are
	// exact): already on it, his feet still inside the ground do too
	if (colShapeHit(c->shape, m->x + dx, m->y + dy + 3) || (c->landed && colShapeHit(c->shape, m->x + dx, m->y + 3))) {
		m->x += dx;
		m->y += c->diffy;
		if (!c->m32)
			m->xspeed = groundFrictionF(m->xspeed, 0.3f, 1.1f);
		else if (c->diffy > 0)
			m->y++;
		if (colShapeHit(c->shape, m->x + dx, m->y + dy - 3))
			m->y--;
		if (!c->landed)
			m->xspeed -= c->diffx;
		c->landed = c->landedon = true;
	} else {
		if (c->landed) {
			m->xspeed += c->diffx;
			m->yspeed += c->diffy / 2;
		}
		c->landed = c->landedon = false;
	}
	colPlaceShape(c->shape, c->x + c->lx, c->y + c->ly, 0, 1, 1);
	c->diffx = c->lx - c->oldx;
	c->diffy = c->ly - c->oldy;
	c->oldx = c->lx;
	c->oldy = c->ly;
	c->accelx = c->diffx - c->olderx;
	c->accely = c->diffy - c->oldery;
	c->olderx = c->diffx;
	c->oldery = c->diffy;
}

// ---------- Rotating Triangle ----------

// It turns by rotspeed a frame, rotamount degrees at a time (Mario in it is
// pushed by rotspeed / 2), every rotwait frames, shaking for the 20 before; its
// "Rotating Triangle Ice" (the rim) takes its turn a frame later, in place.
#define MAX_TRIS 24
typedef struct {
	float x, y, rot, iceRot;
	float rotSpeed, rotWait, rotAmount, angleOffset;
	bool right, landed;
	int count, spin;
	int shape, ice;
} Tri;

static Tri tris[MAX_TRIS];
static int triCount;

static float snapAngle(const Tri *t, float rot)
{
	return wrapAngle(roundf(wrapAngle(rot - t->angleOffset) / t->rotAmount) * t->rotAmount + t->angleOffset);
}

static void updateTri(Tri *t, Mario *m)
{
	if (game.playpause)
		return;
	colPlaceShape(t->ice, t->x, t->y, t->rot, 1, 1);
	t->count++;
	if (t->count > t->rotWait) {
		t->spin++;
		if (t->spin * t->rotSpeed <= t->rotAmount) {
			t->rot = wrapAngle(t->rot + (t->right ? t->rotSpeed : -t->rotSpeed));
			colPlaceShape(t->shape, t->x, t->y, t->rot, 1, 1);
			if (colShapeHit(t->shape, m->x, m->y))
				m->x += t->right ? t->rotSpeed / 2 : -t->rotSpeed / 2;
		} else {
			t->count = t->spin = 0;
			t->rot = snapAngle(t, t->rot);
		}
	}
	if (t->count + 20 > t->rotWait && t->count < t->rotWait)
		t->rot = wrapAngle(snapAngle(t, t->rot) + frand() * 5 - 2.5f);
	colPlaceShape(t->shape, t->x, t->y, t->rot, 1, 1);
	// it doesn't move (no speedX, speedY in Rainbow Ride): Mario on it is only slowed
	if (colShapeHit(t->shape, m->x, m->y) && !m->air) {
		m->xspeed = groundFrictionF(m->xspeed, 0.15f, 1.05f);
		t->landed = true;
	} else {
		t->landed = false;
	}
}

// ---------- Falling Block ----------

// Once it is fully shown and Mario touches it, it shakes fallwait frames, falls
// fallamount frames (fading out over the last 10) and comes back, fading in.
#define MAX_BLOCKS 24
typedef struct {
	float x, y;          // where it is (its "FallingblockCode")
	float returnX, returnY, yspeed, alpha;
	float fallSpeed, fallAmount, fallWait, quake;
	bool fall, landed;
	int timefall, fallcount, shape;
} Block;

static Block blocks[MAX_BLOCKS];
static int blockCount;

static void updateBlock(Block *b, Mario *m)
{
	if (!b->fall) {
		b->alpha = fminf(b->alpha + 10, 100);
		if (b->alpha >= 100 && colShapeHit(b->shape, m->x, m->y)) {
			b->returnX = b->x;
			b->returnY = b->y;
			b->timefall = b->fallcount = 0;
			b->fall = true;
		}
	}
	if (!b->fall)
		return;
	b->timefall++;
	if (b->timefall > b->fallWait) {
		b->fallcount++;
		b->yspeed += b->fallSpeed;
		b->yspeed = groundFrictionF(b->yspeed, 0.01f, 1.25f);
	} else {
		b->y = b->returnY + (frand() * b->quake - frand() * b->quake);
		if (b->timefall == b->fallWait) {
			b->x = b->returnX;
			b->y = b->returnY;
		}
	}
	colPlaceShape(b->shape, b->x, b->y, 0, 1, 1);
	if (colShapeHit(b->shape, m->x, m->y)) {
		m->y += b->yspeed;
		b->landed = true;
	} else {
		if (b->landed)
			m->yspeed += b->yspeed;
		b->landed = false;
	}
	b->y += b->yspeed;
	if (b->fallcount > b->fallAmount - 10)
		b->alpha = fmaxf(b->alpha - 10, 0);
	if (b->fallcount > b->fallAmount) {
		b->fallcount = 0;
		b->yspeed = 0;
		b->x = b->returnX;
		b->y = b->returnY;
		b->fall = false;
	}
	colPlaceShape(b->shape, b->x, b->y, 0, 1, 1);
}

// ---------- Swinging Ship Platforms ----------

// A pendulum: rotspeed += -angle / speed, angle += rotspeed. Its
// "SwingingShipGround" (BPlatforms) is where the "bell" is. Mario on it is kept
// at a point of it ("b5", mariodistance along it from its middle) that his
// xspeed moves.
#define MAX_SHIPS 8
typedef struct {
	float x, y;
	float distance, angle, thickness, topsize, basesize, speed, rotspeed;
	float bellx, belly, b2x, b2y, b5x, b5y, oldx, oldy, diffx, diffy, mariodistance;
	bool changed, landed;
	int shape;
} Ship;

static Ship ships[MAX_SHIPS];
static int shipCount;

static bool shipHit(const Ship *s, float x, float y)
{
	return colShapeHit(s->shape, x, y);
}

static void updateShip(Ship *s, Mario *m)
{
	if (game.playpause)
		return;
	s->b2x = s->bellx;
	s->b2y = s->belly;
	s->b5x = s->b2x + cosf(s->angle * DEG) * s->mariodistance;
	s->b5y = s->b2y + sinf(s->angle * DEG) * s->mariodistance;
	s->diffx = s->b5x - s->oldx;
	s->diffy = s->b5y - s->oldy;
	s->oldx = s->b5x;
	s->oldy = s->b5y;
	if (s->changed)
		s->diffx = s->diffy = 0;
	s->bellx = -sinf(s->angle * DEG) * s->distance;
	s->belly = cosf(s->angle * DEG) * s->distance;
	colPlaceShape(s->shape, s->x + s->bellx, s->y + s->belly, s->angle, s->basesize / 100, s->basesize / 100);
	if (shipHit(s, m->x, m->y + 3) && !m->air) {
		if (!s->changed && s->landed) {
			// (Char._y += this.diffY: undefined, nothing happens)
			m->x += s->diffx;
			float cy = m->y - (s->y + s->b5y), cx = m->x - (s->x + s->b5x);
			if (fabsf(cy) + fabsf(cx) < s->distance / 2) {
				m->x = s->x + s->b5x;
				m->y = s->y + s->b5y;
			}
			s->mariodistance += m->xspeed;
		}
		s->changed = false;
		for (int k = 0; k < 64 && shipHit(s, m->x, m->y + 3) && !shipHit(s, m->x, m->y - 3); k++)
			m->y++;
		if (!s->landed) {
			m->xspeed -= s->diffx;
			float xd = m->x - s->x - s->b2x, yd = m->y - s->y - s->b2y;
			s->mariodistance = fminf(sqrtf(xd * xd + yd * yd), s->distance / 1.75f);
			if (xd < 0)
				s->mariodistance = -s->mariodistance;
			s->changed = true;
		}
		s->landed = true;
	} else {
		if (s->landed) {
			m->xspeed += s->diffx / 2;
			m->yspeed += s->diffy / 2;
		}
		s->landed = false;
	}
	s->rotspeed += -s->angle / s->speed;
	s->angle += s->rotspeed;
}

// ---------- 7-2's Rotating Triangles ----------

// "7-2 Rotating Triangles GFX" is in BackGFX (seen) and in Platforms (sound =
// true: the ground). Frame 0: stop(); the Switch plays both: on frames 0-8 the
// triangles turn over from pointing up to pointing down (frame 9), where
// count = 0, wait = 32, duration = 800 and the "Tick" sounds; frame 10:
// stop(). onEnterFrame: count++; every wait frames while count <= duration
// (and sound == true: only the ground) "Tick", wait 16 past half the time,
// 8 past 3/4 (and play(): frames 11-13 tilt the triangles, then
// gotoAndStop(11)), 4 past 9/10; then past duration, back down to frame 0 a
// frame at a time (stop(), onEnterFrame = null).
#define TRI72_X 1211.45f
#define TRI72_Y -390.55f
static const float tri72[16][2] = {
	{278.45f, -82.10f}, {398.45f, -82.10f}, {518.45f, -82.10f}, {97.45f, -135.50f},
	{157.45f, -85.50f}, {37.45f, -85.50f}, {-32.55f, 4.50f}, {643.45f, -118.05f},
	{713.45f, -198.05f}, {653.45f, -278.05f}, {783.45f, -278.05f}, {713.45f, -358.05f},
	{621.45f, -403.10f}, {531.45f, -423.10f}, {401.45f, -443.10f}, {251.45f, -473.10f},
};
typedef struct {
	int frame, count, wait;
	bool playing, active, sound;
} Tri72Clip;
static bool r72;
static Tri72Clip tri72Gfx, tri72Ground;
static int tri72Shapes[16];

// "7-2Rotatin Triangles Graphic": turned by 180 on frame 0, tweened to 0 on
// frame 9; tilted on frames 11 and 12-13
static float tri72Angle(int frame)
{
	if (frame < 9)
		return 180 - 20.0f * frame;
	if (frame == 11)
		return 2.04f;
	if (frame >= 12)
		return -2.77f;
	return 0;
}

static void tri72Update(Tri72Clip *c)
{
	if (c->playing) {
		c->frame++;
		if (c->frame == 9) {
			c->count = 0;
			c->wait = 32;
			c->active = true;
			if (c->sound)
				sfxPlay(SFX_TICK);
		} else if (c->frame == 10) {
			c->playing = false;
		} else if (c->frame == 13) {
			c->frame = 10; // gotoAndStop(11)
			c->playing = false;
		}
	}
	if (!c->active)
		return;
	c->count++;
	if (c->count % c->wait == 0 && c->count <= 800 && c->sound) {
		if (c->count > 400) {
			c->wait = 16;
			if (c->count > 600) {
				c->wait = 8;
				c->playing = true;
			}
			if (c->count > 720) {
				c->wait = 4;
				c->playing = true;
			}
		}
		sfxPlay(SFX_TICK);
	} else if (c->count > 800) {
		c->wait = 800;
		if (c->frame >= 9)
			c->frame = 8;
		c->frame--;
		c->playing = false;
		if (c->frame <= 0) {
			c->frame = 0;
			c->count = 0;
			c->active = false;
		}
	}
}

void rainbowSwitch(void)
{
	tri72Gfx.playing = tri72Ground.playing = true;
}

bool rainbowSwitchOn(void)
{
	return tri72Gfx.frame != 0;
}

// ---------- the room ----------

bool rainbowInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	carpetCount = triCount = blockCount = shipCount = 0;
	const char *id = room->id;
	if (!strcmp(id, "7-1")) {
		addCarpet(path_7_1_carpet1, PATH_7_1_CARPET1_COUNT, 262.95f, 117.0f, false, false);
		addCarpet(path_7_1_carpet2, PATH_7_1_CARPET2_COUNT, 221.0f, -785.85f, false, false);
	} else if (!strcmp(id, "7-2")) {
		addCarpet(path_7_2_block, PATH_7_2_BLOCK_COUNT, 293.55f, 14.1f, false, true);
	} else if (!strcmp(id, "7-3")) {
		addCarpet(path_7_3_carpet, PATH_7_3_CARPET_COUNT, 332.4f, -49.5f, false, false);
		addCarpet(path_7_3_entrance, PATH_7_3_ENTRANCE_COUNT, 0, 87.0f, true, false);
	} else if (!strcmp(id, "7-4")) {
		addCarpet(path_7_4_carpet, PATH_7_4_CARPET_COUNT, -170.1f, -2.0f, false, false);
	} else if (!strcmp(id, "8-10")) {
		addGreenCarpet(path_8_10_carpet, PATH_8_10_CARPET_COUNT, -402.05f, -1151.25f);
	} else if (!strcmp(id, "M3-2")) {
		addM32Carpet(path_m3_2_carpet, PATH_M3_2_CARPET_COUNT, -1109.85f, -852.0f);
	}
	r72 = !strcmp(id, "7-2");
	memset(&tri72Gfx, 0, sizeof(tri72Gfx));
	memset(&tri72Ground, 0, sizeof(tri72Ground));
	tri72Ground.sound = true;
	if (r72) {
		for (int i = 0; i < 16; i++) {
			tri72Shapes[i] = colAddShape(&rb_mask_tri72, false);
			colPlaceShape(tri72Shapes[i], TRI72_X + tri72[i][0], TRI72_Y + tri72[i][1], tri72Angle(0), 1, 1);
		}
	}
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		const char *p = e->text;
		float x = e->x - originX, y = e->y - originY;
		if (e->kind == ENT_ROT_TRIANGLE && triCount < MAX_TRIS) {
			Tri *t = &tris[triCount++];
			memset(t, 0, sizeof(*t));
			t->x = x;
			t->y = y;
			// _xscale = _yscale = scale (100), _rotation = angleoffset: the
			// placement of the instance is lost
			t->angleOffset = paramNum(p, "angleoffset", 0);
			t->rotAmount = paramNum(p, "rotamount", 120);
			t->right = paramIs(p, "rotdirection", "Right", false);
			t->rotSpeed = paramNum(p, "rotspeed", 3);
			t->rotWait = paramNum(p, "rotwait", 92);
			t->rot = t->iceRot = wrapAngle(t->angleOffset);
			t->shape = colAddShape(&rb_mask_triangle, false);
			t->ice = colAddIceShape(&rb_mask_triangle_ice);
			colPlaceShape(t->shape, x, y, t->rot, 1, 1);
			colPlaceShape(t->ice, x, y, t->rot, 1, 1);
		} else if (e->kind == ENT_FALLING_BLOCK && blockCount < MAX_BLOCKS) {
			Block *b = &blocks[blockCount++];
			memset(b, 0, sizeof(*b));
			b->x = x;
			b->y = y;
			b->alpha = 100;
			b->fallSpeed = paramNum(p, "fallspeed", 1 / 5.0f); // _root.gravity / 5
			b->fallAmount = paramNum(p, "fallamount", 32 * 6);
			b->fallWait = paramNum(p, "fallwait", 10);
			b->quake = paramNum(p, "quakeamount", 2);
			b->shape = colAddShape(&rb_mask_falling, false);
			colPlaceShape(b->shape, x, y, 0, 1, 1);
		} else if (e->kind == ENT_SWING_SHIP && shipCount < MAX_SHIPS) {
			Ship *s = &ships[shipCount++];
			memset(s, 0, sizeof(*s));
			s->x = x;
			s->y = y;
			s->distance = paramNum(p, "distance", 150);
			s->angle = paramNum(p, "angle", 50);
			s->thickness = paramNum(p, "thickness", 20);
			s->topsize = paramNum(p, "topsize", 35);
			s->basesize = paramNum(p, "basesize", 200);
			s->speed = paramNum(p, "speed", 1000);
			int off = (int)paramNum(p, "offstart", 0);
			for (int k = 0; k < off; k++) {
				s->rotspeed += -s->angle / s->speed;
				s->angle += s->rotspeed;
			}
			s->bellx = -sinf(s->angle * DEG) * s->distance;
			s->belly = cosf(s->angle * DEG) * s->distance;
			s->oldx = s->bellx;
			s->oldy = s->belly;
			s->shape = colAddShape(&rb_mask_ship, true);
			colPlaceShape(s->shape, x, y, 0, 1, 1);
		}
	}
	bool need = carpetCount || triCount || blockCount || shipCount || r72;
	if (need && !sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/rainbow.t3x");
	else if (!need && sheet) {
		C2D_SpriteSheetFree(sheet);
		sheet = NULL;
	}
	return !need || sheet;
}

void rainbowExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
}

void rainbowUpdate(Mario *m)
{
	for (int i = 0; i < carpetCount; i++)
		updateCarpet(&carpets[i], m);
	for (int i = 0; i < triCount; i++)
		updateTri(&tris[i], m);
	for (int i = 0; i < blockCount; i++)
		updateBlock(&blocks[i], m);
	for (int i = 0; i < shipCount; i++)
		updateShip(&ships[i], m);
	if (r72) {
		tri72Update(&tri72Gfx);
		tri72Update(&tri72Ground);
		for (int i = 0; i < 16; i++)
			colPlaceShape(tri72Shapes[i], TRI72_X + tri72[i][0], TRI72_Y + tri72[i][1], tri72Angle(tri72Ground.frame), 1, 1);
	}
}

// a picture at (x, y) (code coordinates), turned by rot degrees around its
// clip's origin and scaled
static void drawPic(int idx, float x, float y, float rot, float sx, float sy, float alpha, float camX, float camY)
{
	const SpriteFrame *f = &rainbow_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->image);
	float w = img.subtex->width * sx, h = img.subtex->height * sy;
	float r = fmaxf(fabsf(f->x * sx) + w, fabsf(f->y * sy) + h);
	float px = x + originX - camX, py = y + originY - camY;
	if (viewOutside(px, py, r, r, r, r))
		return;
	C2D_DrawParams p = {{px, py, w, h}, {-f->x * sx, -f->y * sy}, 0.5f, rot * DEG};
	if (alpha < 1) {
		C2D_ImageTint t;
		C2D_AlphaImageTint(&t, fmaxf(alpha, 0));
		C2D_DrawImage(img, &p, &t);
	} else {
		C2D_DrawImage(img, &p, NULL);
	}
}

void rainbowDraw(float camX, float camY, float tick)
{
	if (!sheet)
		return;
	for (int i = 0; i < shipCount; i++) {
		const Ship *s = &ships[i];
		drawPic(RB_SHIP_ARM, s->x, s->y, s->angle, s->thickness / 100, s->distance / 100, 1, camX, camY);
		drawPic(RB_SHIP_BELL, s->x + s->bellx, s->y + s->belly, s->angle, s->basesize / 100, s->basesize / 100, 1, camX, camY);
		drawPic(RB_SHIP_BASE, s->x, s->y, 0, s->topsize / 100, s->topsize / 100, 1, camX, camY);
	}
	for (int i = 0; i < triCount; i++)
		drawPic(RB_TRIANGLE, tris[i].x, tris[i].y, tris[i].rot, 1, 1, 1, camX, camY);
	for (int i = 0; i < blockCount; i++)
		if (blocks[i].alpha > 0)
			drawPic(RB_FALLING, blocks[i].x, blocks[i].y, 0, 1, 1, blocks[i].alpha / 100, camX, camY);
	if (r72) {
		for (int i = 0; i < 16; i++)
			drawPic(RB_TRI72, TRI72_X + tri72[i][0], TRI72_Y + tri72[i][1], tri72Angle(tri72Gfx.frame), 1, 1, 1, camX, camY);
	}
	for (int i = 0; i < carpetCount; i++) {
		const Carpet *c = &carpets[i];
		if (c->present)
			drawPic(c->m32 ? RB_M32 : c->block ? RB_BLOCK : c->green ? RB_GREEN : RB_CARPET0 + c->pic / 2,
			        c->x + c->px + (c->lx - c->px) * tick, c->y + c->py + (c->ly - c->py) * tick, 0, 1, 1, 1, camX, camY);
	}
}
