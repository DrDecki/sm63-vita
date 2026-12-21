// Water bottles ("Small Water Bottle Clip") and nozzle boxes.
//
// A bottle gives 1500 water when Mario touches it, splashes, and is back
// after 30 seconds or once the camera is 600 pixels away. Two bubbles rise
// inside it.
//
// Landing on the hover nozzle's box ("Squirt Nozzle Box Clip") bounces Mario
// up and breaks it open; the nozzle inside falls to the ground and switches
// FLUDD to it with a full tank. The box is back after 300 ticks. The Rocket and
// Turbo nozzles' boxes are the same, but stay locked (shown faded) until
// Bowser's first key, as in the original game; the port's test boxes ("test",
// in the castle's hall) are always open.

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "sfx.h"
#include "game.h"
#include "world.h"
#include "items.h"
#include "camera.h"
#include "objects.h"
#include "object_sprites.h"
#include "collision.h"

#define MAX_ITEMS 64
#define MAX_NOZZLES 4

typedef struct {
	float frame;          // of the bubble's 123 frame loop
	float x, movement;    // it wobbles left and right
	bool left;
} Bubble;

typedef struct {
	EntityKind kind;
	float x, y;           // original code's coordinates
	int frame;            // of its timeline, from 0
	int count;
	Bubble bubbles[2];
	bool locked;          // a Rocket or Turbo box before Bowser's first key ("gone")
} Item;

// "Hover Nozzle Clip" ("Rnozzle", "Tnozzle"), let out of its box
typedef struct {
	float x, y, yspeed;
	int count;
	bool used;
	Fludd kind;
} Nozzle;

static Item items[MAX_ITEMS];
static Nozzle nozzles[MAX_NOZZLES];
static int itemCount;
static int originX, originY;

static void bubblesReset(Item *it)
{
	// gotoAndPlay(random(40)+1) and gotoAndPlay(random(40)+41)
	it->bubbles[0] = (Bubble){ rand() % 40, 0, 0, false };
	it->bubbles[1] = (Bubble){ rand() % 40 + 40, 0, 0, false };
}

bool itemsInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	itemCount = 0;
	for (int i = 0; i < MAX_NOZZLES; i++)
		nozzles[i].used = false;
	for (int i = 0; i < room->entity_count && itemCount < MAX_ITEMS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_BOTTLE && e->kind != ENT_NOZZLE_BOX && e->kind != ENT_TURBO_BOX && e->kind != ENT_ROCKET_BOX)
			continue;
		Item *it = &items[itemCount++];
		*it = (Item){ e->kind, e->x - originX, e->y - originY, e->kind == ENT_BOTTLE ? 2 : 0, 0, {{0}}, false };
		// open with _root.BowserKey1 (or CheatCastleUnlock, PlayingLevelDesigner)
		bool test = e->text && !strcmp(e->text, "test");
		it->locked = (e->kind == ENT_TURBO_BOX || e->kind == ENT_ROCKET_BOX) && !test && !game.bowserKey1 && !cheatCastleUnlock;
		bubblesReset(it);
	}
	return true;
}

void itemsExit(void)
{
	itemCount = 0;
}

static bool near(float camX, float camY, float x, float y)
{
	return fabsf(camX - x) < 600 && fabsf(camY - y) < 600;
}

static void updateBubble(Bubble *b)
{
	b->frame = fmodf(b->frame + 1, 123);
	b->x += b->movement;
	if (b->movement > 1)
		b->left = true;
	if (b->movement < -1)
		b->left = false;
	b->movement += b->left ? -0.3f : 0.3f;
}

static void updateBottle(Item *it, Mario *m, float camX, float camY)
{
	if (it->frame < 2) {
		it->frame++;
	} else if (it->frame == 2) {
		if (!near(camX, camY, it->x, it->y))
			return;
		// hitTest(body), or Mario's point 15 pixels up inside it
		float r[4], x = it->x, y = it->y;
		bool body = marioBodyBox(m, &r[0], &r[1], &r[2], &r[3]) &&
		            r[0] <= x + 5 && r[2] >= x - 5 && r[1] <= y + 16 && r[3] >= y - 2;
		float py = m->y - 15;
		if (body || (m->x >= x - 5 && m->x <= x + 5 && py >= y - 2 && py <= y + 16)) {
			m->water += 1500;
			sfxPlay(SFX_NOZZLE); // "Fludd Nozzle", on frame 4 of the bottle
			it->frame = 3;
			it->count = 0;
		}
	} else if (it->frame < 17) {
		it->frame++;
	} else if (!near(camX, camY, it->x, it->y) || it->count++ > 32 * 30) {
		it->frame = 0;
		bubblesReset(it);
	}
	if (it->frame <= 2)
		for (int i = 0; i < 2; i++)
			updateBubble(&it->bubbles[i]);
}

static void letOutNozzle(float x, float y, Fludd kind)
{
	for (int i = 0; i < MAX_NOZZLES; i++) {
		if (!nozzles[i].used) {
			nozzles[i] = (Nozzle){ x, y, -3, 0, true, kind };
			return;
		}
	}
}

static void updateNozzleBox(Item *it, Mario *m)
{
	// the invisible box: x +-16.3, y -22 to -6 from the box. Only on frame 0: the
	// copy on frames 1-10 of the hover box tests _root.Course.Mario, which isn't
	// there (Mario bounced a second time as the box broke)
	if (it->frame == 0 && m->yspeed > 0 && fabsf(m->x - it->x) <= 16.3f && m->y >= it->y - 22 && m->y <= it->y - 6) {
		m->yspeed = -6;
		if (it->frame == 0) {
			it->frame = 1;
			sfxPlay(SFX_NOZZLE_BOX);
			// _root.SaveFluddH (R, T) and _root.FluddArray[_root.Playinglevel][1] ([2], [3]) = true
			// (level 0 keeps nothing: FluddArray[0] is "")
			Fludd kind = FLUDD_HOVER;
			int level = worldNozzleLevel(), bit = level ? 1 << level : 0;
			if (it->kind == ENT_ROCKET_BOX) {
				kind = FLUDD_ROCKET;
				m->hasRocket = true;
				game.rocketLevels |= bit;
				game.saveFludd |= 2;
			} else if (it->kind == ENT_TURBO_BOX) {
				kind = FLUDD_TURBO;
				m->hasTurbo = true;
				game.turboLevels |= bit;
				game.saveFludd |= 4;
			} else {
				m->hasHover = true;
				game.fluddLevels |= bit;
				game.saveFludd |= 1;
			}
			letOutNozzle(it->x, it->y + 10, kind);
			return;
		}
	}
	if (it->frame >= 1 && it->frame < 11) {
		it->frame++;
		it->count = 0;
	} else if (it->frame == 11 && ++it->count > 300) {
		it->frame = 0;
	}
}

static void updateNozzle(Nozzle *n, Mario *m)
{
	marioWantNozzle(n->kind);
	if (m->x >= n->x - 16 && m->x <= n->x + 16 && m->y >= n->y - 12 && m->y <= n->y + 12) {
		m->fludd = n->kind;
		m->water = TOTAL_WATER;
		sfxPlay(SFX_NOZZLE);
		n->used = false;
		return;
	}
	if (!colAny(n->x, n->y + 7)) {
		n->y += n->yspeed;
		n->yspeed += 0.5f;
		n->yspeed *= 0.95f;
	}
	for (int i = 0; i < 100 && colAny(n->x, n->y + 5); i++) {
		n->y--;
		n->yspeed = fminf(0, n->yspeed);
	}
	if (++n->count > 1000)
		n->used = false;
}

void itemsUpdate(Mario *m, float camX, float camY)
{
	for (int i = 0; i < itemCount; i++) {
		Item *it = &items[i];
		if (it->kind == ENT_BOTTLE)
			updateBottle(it, m, camX, camY);
		else if (!it->locked)
			updateNozzleBox(it, m);
	}
	for (int i = 0; i < MAX_NOZZLES; i++)
		if (nozzles[i].used)
			updateNozzle(&nozzles[i], m);
}

// "Water Bottle Bubble": rises 12 pixels over 21 frames, pops over the next 15,
// then waits. Placed at 74% at the bottom of the bottle.
static void drawBubble(const Bubble *b, float x, float y)
{
	int f = (int)b->frame;
	if (f >= 36)
		return;
	float s = 0.7397f;
	if (f < 21)
		objectsDrawSpriteScaled(obj_anim_bottle_bubble[0], x + b->x, y + 13.6f - 12 * s * f / 21, s);
	else
		objectsDrawSpriteScaled(obj_anim_bottle_bubble[1 + (f - 21) / 3], x + b->x, y + 13.6f, s);
}

void itemsDraw(float camX, float camY)
{
	for (int i = 0; i < itemCount; i++) {
		const Item *it = &items[i];
		float x = it->x + originX - camX, y = it->y + originY - camY;
		if (viewOutside(x, y, 100, 100, 100, 100))
			continue;
		switch (it->kind) {
		case ENT_BOTTLE:
			if (it->frame <= 2) {
				drawBubble(&it->bubbles[0], x - 1.55f, y);
				drawBubble(&it->bubbles[1], x + 1.4f, y);
				objectsDrawSprite(obj_anim_bottle[0], x, y);
			} else if (it->frame < 17) {
				objectsDrawSprite(obj_anim_bottle_splash[it->frame - 3], x, y);
			}
			break;
		case ENT_NOZZLE_BOX:
			if (it->frame < 11)
				objectsDrawSprite(obj_anim_nozzle_box[it->frame], x, y);
			break;
		case ENT_TURBO_BOX:
			if (it->locked)
				objectsDrawSpriteAlpha(obj_anim_turbo_box[0], x, y, 1, 0.5f);
			else if (it->frame < 11)
				objectsDrawSprite(obj_anim_turbo_box_open[it->frame], x, y);
			break;
		case ENT_ROCKET_BOX:
			if (it->locked)
				objectsDrawSpriteAlpha(obj_anim_rocket_box_gone[0], x, y, 1, 0.5f);
			else if (it->frame < 11)
				objectsDrawSprite(obj_anim_rocket_box[it->frame], x, y);
			break;
		default:
			break;
		}
	}
	for (int i = 0; i < MAX_NOZZLES; i++) {
		const Nozzle *n = &nozzles[i];
		if (!n->used)
			continue;
		// _alpha = random(100) in its last 100 ticks
		float a = n->count > 900 ? rand() % 100 / 100.0f : 1;
		const u16 *img = n->kind == FLUDD_ROCKET ? obj_anim_rocket_nozzle : n->kind == FLUDD_TURBO ? obj_anim_turbo_nozzle : obj_anim_hover_nozzle;
		objectsDrawSpriteAlpha(img[0], n->x + originX - camX, n->y + originY - camY, 1, a);
	}
}
