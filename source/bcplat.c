// Bowser's castle escape's moving platforms (BC-1 to BC-3): see bcplat.h.
//
// Each one is there twice, at the same place, moving alike but on its own: its
// ground in Platforms (a collision shape here) and its picture in BackGFX (BC-1)
// or FrontGFX (BC-2, BC-3). Their onClipEvent(enterFrame), unless PauseGame or
// playpause:
//   _rotation += speed; _y += fallspeed (and "fallspeed += 0.005; _x -= 0.4" or
//   "_x += xspeed" for some), only once started for the ones that wait for Mario;
//   the rocks of BC-2 go round: if (_y > 700) _y -= 1400 (or < -600, += 1400).
// The ground then carries Mario round its middle while he stands on it
// (hitTest(Char._x, Char._y + 3, true), and Char.air == false):
//   xdiff = cos(rot) * d - cos(rot + speed) * d, ydiff = sin(rot) * d - sin(rot + speed) * d
//   (d, rot: from Mario to the clip's origin), Char._x += xdiff, Char._y += ydiff + fallspeed;
//   landing: Char.xspeed -= xdiff; leaving: xspeed += xdiff, yspeed += ydiff
//   (with -0.4 or + xspeed added to some of the x ones: bcplat_data.h).
// "BC-1 Falling PL 1" (where Mario starts BC-1) is another one: count++,
// _y += 0.5, _x += cos(count) * 0.5; its ground moves Mario by diffx, how far it
// went in x since the last frame (its diffY is spelt "diffy" where it's worked
// out: undefined, so Mario isn't moved in y), with no Char.air test.
#include <citro2d.h>
#include <math.h>
#include <string.h>
#include "bcplat.h"
#include "bcplat_data.h"
#include "camera.h"
#include "collision.h"
#include "game.h"

#define BCPLAT_DEFS (int)(sizeof(bcplat_defs) / sizeof(bcplat_defs[0]))
#define MAX_PLATS 40

typedef struct {
	const BcPlat *d;
	float x, y, rot, fall;
	float oldx;     // "BC-1 Falling PL 1": its x last frame
	int count;
	bool started, landed, first;
	int shape;
} Plat;

static Plat plats[MAX_PLATS];
static int platCount;
static int originX, originY;
static C2D_SpriteSheet sheet;
static int sheetRoom;  // 1 to 3: BC-n's atlas loaded

bool bcplatInit(const Room *room)
{
	platCount = 0;
	originX = room->origin_x;
	originY = room->origin_y;
	int need = 0;
	for (int i = 0; i < BCPLAT_DEFS && platCount < MAX_PLATS; i++) {
		const BcPlat *d = &bcplat_defs[i];
		if (strcmp(d->room, room->id))
			continue;
		Plat *p = &plats[platCount++];
		*p = (Plat){ d, d->x, d->y, 0, d->fall, d->x, 0, false, false, true, -1 };
		if (d->ground) {
			p->shape = colAddShape(bcplat_masks[d->what], false);
			colPlaceShape(p->shape, p->x, p->y, 0, 1, 1);
		} else {
			need = room->id[3] - '0';
		}
	}
	if (sheet && need != sheetRoom) {
		C2D_SpriteSheetFree(sheet);
		sheet = NULL;
	}
	if (need && !sheet) {
		static const char *const names[] = {"romfs:/gfx/bcplat1.t3x", "romfs:/gfx/bcplat2.t3x", "romfs:/gfx/bcplat3.t3x"};
		sheet = C2D_SpriteSheetLoad(names[need - 1]);
		sheetRoom = need;
	}
	return !need || sheet;
}

void bcplatExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	sheetRoom = 0;
	platCount = 0;
}

// the picture (or ground) of this room named so starts moving
static void start(const char *name, bool ground)
{
	for (int i = 0; i < platCount; i++)
		if (plats[i].d->ground == ground && plats[i].d->name && !strcmp(plats[i].d->name, name))
			plats[i].started = true;
}

static void move(Plat *p)
{
	const BcPlat *d = p->d;
	if (d->wobble) {
		p->count++;
		p->y += 0.5f;
		p->x += cosf(p->count) * 0.5f;
	} else if (!d->waits || p->started) {
		if (d->ground && d->starts && d->waits)
			start(d->starts, false);
		p->rot += d->speed;
		p->y += p->fall;
		p->fall += d->accel;
		p->x += d->dx;
	}
	if (d->wrap == BCW_ABOVE && p->y > d->wrapAt)
		p->y += d->wrapBy;
	else if (d->wrap == BCW_BELOW && p->y < d->wrapAt)
		p->y += d->wrapBy;
}

static void carry(Plat *p, Mario *m)
{
	const BcPlat *d = p->d;
	colPlaceShape(p->shape, p->x, p->y, p->rot, 1, 1);
	bool on = colShapeHit(p->shape, m->x, m->y + 3);
	if (d->wobble) {
		// diffx = newx - oldx, newx = _x + sin(_rotation) * distance = _x (it never turns);
		// oldx is undefined on the first frame (NaN: Mario's x isn't moved)
		float diffx = p->first ? 0 : p->x - p->oldx;
		p->oldx = p->x;
		p->first = false;
		if (on) {
			m->x += diffx;
			if (!p->landed)
				m->xspeed -= diffx;
			p->landed = true;
		} else {
			if (p->landed)
				m->xspeed += diffx;
			p->landed = false;
		}
		return;
	}
	float dx = p->x - m->x, dy = p->y - m->y;
	float dist = hypotf(dx, dy), rot = atan2f(dy, dx), sp = d->speed * (float)M_PI / 180;
	float xdiff = cosf(rot) * dist - cosf(rot + sp) * dist, ydiff = sinf(rot) * dist - sinf(rot + sp) * dist;
	if (on && (!d->air || !m->air)) {
		if (d->waits) {
			p->started = true;
			if (d->starts)
				start(d->starts, false);
		}
		m->x += xdiff + d->move;
		m->y += ydiff + p->fall;
		if (!p->landed)
			m->xspeed -= xdiff + d->land;
		p->landed = true;
	} else {
		if (p->landed) {
			m->xspeed += xdiff + d->leave;
			m->yspeed += ydiff;
		}
		p->landed = false;
	}
}

void bcplatUpdate(Mario *m)
{
	if (game.paused || game.playpause)
		return;
	for (int i = 0; i < platCount; i++) {
		move(&plats[i]);
		if (plats[i].d->ground)
			carry(&plats[i], m);
	}
}

void bcplatDraw(float camX, float camY, bool front)
{
	if (!sheet)
		return;
	for (int i = 0; i < platCount; i++) {
		const Plat *p = &plats[i];
		if (p->d->ground || p->d->front != front)
			continue;
		const short *c = bcplat_corners[p->d->what];
		C2D_Image img = C2D_SpriteSheetGetImage(sheet, c[2]);
		float w = img.subtex->width, h = img.subtex->height;
		float x = p->x + originX - camX, y = p->y + originY - camY;
		float r = fmaxf(fmaxf(-c[0], w + c[0]), fmaxf(-c[1], h + c[1])) * 1.42f;
		if (viewOutside(x, y, r, r, r, r))
			continue;
		C2D_DrawParams dp = {{x, y, w, h}, {-c[0], -c[1]}, 0.5f, p->rot * (float)M_PI / 180};
		C2D_DrawImage(img, &dp, NULL);
	}
}
