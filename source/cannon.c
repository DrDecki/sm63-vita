// Cannons ("Cannon (main) Clip"). Mario stands on the hole and drops in;
// the barrel rises, turns towards its side, then Left / Right aim it and
// FLUDD's button fires: Mario flies out diving, the barrel squashes, turns
// back up and sinks into the ground again.
//
// Frames of the clip, from 0: 2 waits, 3-51 load, 52 aims, 53 fires,
// 54-87 put the barrel away, then back to 2.

#include <math.h>
#include "cannon.h"
#include "camera.h"
#include "game.h"
#include "objects.h"
#include "object_sprites.h"
#include "params.h"
#include "sfx.h"

#define MAX_CANNONS 16
#define RAD ((float)M_PI / 180)

typedef enum { SIDE_RIGHT, SIDE_LEFT, SIDE_BOTH } Side;

typedef struct {
	EntityKind kind;
	float x, y;          // the original code's coordinates
	Side side;
	float xpower, ypower;
	int frame;
	float rotation, rotspeed, rotdirection;
	float yscale, sink;
	float savezoom;      // _root.CameraZoom when Mario got in
	int lid;             // the "Locked Cannon Clip" (frame 1): 0 stopped, 1 to 131 opening
} Cannon;

static Cannon cannons[MAX_CANNONS];
static int count, originX, originY;
static C2D_SpriteSheet lidSheet; // the "Locked Cannon Clip"

bool cannonsInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	count = 0;
	for (int i = 0; i < room->entity_count && count < MAX_CANNONS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_CANNON && e->kind != ENT_CANNON_PL)
			continue;
		Cannon *c = &cannons[count++];
		*c = (Cannon){ e->kind, e->x - originX, e->y - originY };
		const char *p = e->text;
		c->side = paramIs(p, "side", "Left", false) ? SIDE_LEFT : paramIs(p, "side", "Both", false) ? SIDE_BOTH : SIDE_RIGHT;
		c->xpower = paramNum(p, "Xpower", 35);
		c->ypower = paramNum(p, "Ypower", 25);
		c->frame = 2;
		c->yscale = 1;
		// the castle grounds': cannonsetup = false while TotalStars < 63, and
		// gotoAndStop(2): the lid on it, Mario can't get in
		if (game.shines < paramNum(p, "lockedbelow", 0))
			c->frame = 1;
		// 9-03-2's: cannonsetup = false (gotoAndStop(2)) until its switch (cannonsSetup)
		if (paramIs(p, "cannonsetup", "false", false))
			c->frame = 1;
		// 8-2's: cannonsetup = (coindata == 1), set once Mario has 2 of Bowser's keys
		// (castle8.c)
		if (paramFind(p, "keycount") && !game.cannon82Open)
			c->frame = 1;
	}
	bool lid = false;
	for (int i = 0; i < count; i++)
		lid |= cannons[i].frame == 1;
	if (lid && !lidSheet)
		lidSheet = C2D_SpriteSheetLoad("romfs:/gfx/cannon_lid.t3x");
	if (!lid && lidSheet) {
		C2D_SpriteSheetFree(lidSheet);
		lidSheet = NULL;
	}
	return true;
}

static float clampf(float v, float lo, float hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

static void aim(Cannon *c, const MarioInput *in)
{
	if (in->left)
		c->rotspeed -= 1;
	if (in->right)
		c->rotspeed += 1;
	c->rotation += c->rotspeed;
	if (c->side == SIDE_RIGHT)
		c->rotation = clampf(c->rotation, 0, 75);
	else if (c->side == SIDE_LEFT)
		c->rotation = clampf(c->rotation, -75, 0);
	else
		c->rotation = clampf(c->rotation, -75, 75);
	c->rotspeed = groundFrictionF(c->rotspeed, 0.5f, 1.1f);
}

static void fire(Cannon *c, Mario *m)
{
	float r = c->rotdirection * RAD;
	m->action = ACT_DIVE;
	m->xspeed = sinf(r) * c->xpower;
	m->yspeed = -cosf(r) * c->ypower;
	if (c->side == SIDE_RIGHT)
		m->facing = -1;
	else if (c->side == SIDE_LEFT)
		m->facing = 1;
	m->x = c->x + sinf(r) * 30;
	m->y = c->y - 20 - cosf(r) * 30;
	m->air = true;
	cameraSetZoom(c->savezoom); // _root.CameraZoom = savezoom
}

static const float squash[] = { 0.9f, 0.8f, 0.9f, 1, 1.1f, 1.05f, 1 }; // frames 53 to 59

void cannonsSetup(void)
{
	// cannonsetup = true: the "Locked Cannon Clip" plays (onEnterFrame: _parent.cannonsetup)
	for (int i = 0; i < count; i++)
		if (cannons[i].kind == ENT_CANNON && cannons[i].frame == 1 && !cannons[i].lid)
			cannons[i].lid = 1;
}

void cannonsFloat(float y)
{
	// 9-03-2's floating cannon: BackGFX.cannon2._y = _y
	for (int i = 0; i < count; i++)
		if (cannons[i].kind == ENT_CANNON)
			cannons[i].y = y;
}

bool cannonsCamera(float *x, float *y)
{
	// the Locked Cannon Clip's frames 2 to 41: _root.Camcenter = _parent
	for (int i = 0; i < count; i++) {
		if (cannons[i].lid >= 1 && cannons[i].lid <= 40) {
			*x = cannons[i].x;
			*y = cannons[i].y;
			return true;
		}
	}
	return false;
}

void cannonsUpdate(Mario *m, const MarioInput *in)
{
	for (int i = 0; i < count; i++) {
		Cannon *c = &cannons[i];
		if (c->lid && !game.paused) {
			// the lid opening: playpause until its frame 131, then _parent.play()
			game.playpause = true;
			if (c->lid == 41)
				sfxPlay(SFX_CANNON2);
			if (c->lid == 76)
				sfxPlay(SFX_CANNON1);
			if (++c->lid >= 131) {
				game.playpause = false;
				c->lid = 0;
				c->frame = 2;
			}
			continue;
		}
		// locked (gotoAndStop(2) of the clip): only the lid, nothing happens. It
		// used to fall to "held in the cannon" below, which put Mario on it and
		// opened it on the next frame
		if (c->kind != ENT_CANNON || c->frame == 1)
			continue;
		if (c->frame == 2) {
			// "box": a Blank Movieclip at 57% by 127%, 7.6 down
			float f[4];
			if (marioFeetBox(m, &f[0], &f[1], &f[2], &f[3]) && f[0] <= c->x + 15.15f && f[2] >= c->x - 15.45f &&
			    f[1] <= c->y + 17.76f && f[3] >= c->y - 2.56f && fabsf(m->xspeed) < 7 && m->action != ACT_WARP &&
			    m->action != ACT_STAR) {
				marioStartWarp(m); // attackFrame = "none": he's inside
				c->frame = 3;
				c->rotation = c->rotspeed = 0;
				c->sink = 0;
				c->yscale = 1;
				sfxPlay(SFX_CANNON1);
			}
			continue;
		}
		if (c->frame < 53) {
			// he's held in the cannon
			m->x = c->x;
			m->y = c->y;
			m->xspeed = m->yspeed = 0;
		}
		if (c->frame == 52) {
			aim(c, in);
			if (in->fludd) {
				c->rotdirection = c->rotation;
				c->frame = 53;
				fire(c, m);
				sfxPlay(SFX_CANNON_SHOT);
			}
			continue;
		}
		c->frame++;
		int f = c->frame;
		if (f == 41)
			sfxPlay(SFX_CANNON2);
		if (f >= 42 && f <= 51)
			c->rotation += c->side == SIDE_RIGHT ? 4.5f : c->side == SIDE_LEFT ? -4.5f : 2.25f;
		if (f == 52) {
			sfxPlay(SFX_CANNON3);
			c->savezoom = cameraZoomTarget(); // savezoom = _root.CameraZoom; _root.CameraZoom = 50
			cameraSetZoom(50);
			c->rotation = c->side == SIDE_RIGHT ? 45 : c->side == SIDE_LEFT ? -45 : 22.5f;
			c->rotspeed = 0;
		}
		if (f >= 53 && f <= 59)
			c->yscale = squash[f - 53];
		if (f >= 65 && f < 77)
			c->rotdirection = groundFrictionF(c->rotdirection, 3, 1.2f);
		if (f >= 77) {
			c->sink += 3;
			c->yscale = fmaxf(c->yscale - 0.1f, 0);
		}
		if (f >= 88) {
			c->frame = 2; // gotoAndStop(3)
			c->yscale = 1;
			c->sink = 0;
		}
	}
}

// the lid (32 x 8) at (-16, -6), then down to -1.5 (frames 42-53), then left to
// -48.5 (77-102), under a mask from (-15.9, -7.375) to (16.1, 4.625)
static void drawLid(int frame, float x, float y)
{
	if (frame >= 102)
		return;
	float lx = -16, ly = -6;
	if (frame > 41)
		ly = frame >= 52 ? -1.5f : -6 + 4.5f * (frame - 41) / 11;
	if (frame > 76)
		lx = frame >= 101 ? -48.5f : -16 - 32.5f * (frame - 76) / 25;
	C2D_Image img = C2D_SpriteSheetGetImage(lidSheet, 0);
	Tex3DS_SubTexture sub = *img.subtex;
	float w = sub.width, h = sub.height;
	float x0 = fmaxf(lx, -15.9f), x1 = fminf(lx + w, 16.1f), y0 = fmaxf(ly, -7.375f), y1 = fminf(ly + h, 4.625f);
	if (x1 <= x0 || y1 <= y0)
		return;
	float du = (sub.right - sub.left) / w, dv = (sub.bottom - sub.top) / h;
	sub.left += (x0 - lx) * du;
	sub.right = sub.left + (x1 - x0) * du;
	sub.top += (y0 - ly) * dv;
	sub.bottom = sub.top + (y1 - y0) * dv;
	sub.width = (u16)ceilf(x1 - x0);
	sub.height = (u16)ceilf(y1 - y0);
	img.subtex = &sub;
	C2D_DrawParams p = {{floorf(x + x0), floorf(y + y0), x1 - x0, y1 - y0}, {0, 0}, 0.5f, 0};
	C2D_DrawImage(img, &p, NULL);
}

void cannonsDraw(float camX, float camY)
{
	for (int i = 0; i < count; i++) {
		const Cannon *c = &cannons[i];
		float x = c->x + originX - camX, y = c->y + originY - camY;
		if (viewOutside(x, y, 150, 150, 150, 150))
			continue;
		if (c->kind == ENT_CANNON_PL) {
			objectsDrawSprite(obj_anim_cannon_pl[0], x, y);
			continue;
		}
		int f = c->frame;
		if (f == 1 && lidSheet) // "Locked Cannon Clip" at (-1.05, -17.3), its image from (-16, -6)
			drawLid(c->lid, x - 1.05f, y - 17.3f);
		if (f < 3)
			continue;
		// the mask (Layer 7, from y -100 to -12) keeps what's above the hole
		float ground = -12;
		if (f < 28) {
			// rising out of the hole, 70 pixels in 25 frames
			float rise = 70 * (1 - (f - 3) / 25.0f);
			objectsDrawSpriteAbove(obj_anim_cannon_barrel[0], x + 0.6f, y - 26 + rise, 1, ground - (-26 + rise));
			objectsDrawSpriteAbove(obj_anim_cannon_cap[0], x + 0.3f, y - 27.65f + rise, 1, ground - (-27.65f + rise));
			continue;
		}
		if (f >= 77) {
			float drop = c->sink;
			objectsDrawSpriteAbove(obj_anim_cannon_barrel[0], x + 0.35f, y - 27.2f + drop, c->yscale, ground - (-27.2f + drop));
			float cap = 40 * fminf((f - 77) / 10.0f, 1);
			objectsDrawSpriteAbove(obj_anim_cannon_cap[0], x + 0.3f, y - 27.65f + cap, 1, ground - (-27.65f + cap));
			continue;
		}
		float rot = f >= 53 ? c->rotdirection : c->rotation;
		objectsDrawSpriteEx(obj_anim_cannon_barrel[0], x + 0.35f, y - 27.2f, 1, c->yscale, rot, NULL);
		objectsDrawSprite(obj_anim_cannon_cap[0], x + 0.3f, y - 27.65f);
	}
}
