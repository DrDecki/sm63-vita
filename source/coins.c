// Gold coins ("Gold Coin Code"). A coin is collected when its bounding box
// touches the one of the invisible "body" clip in Mario, or when the point 15
// pixels above his feet is inside it:
//     this.hitTest(_root.Course.Char.charClip.body) || this.hitTest(Char._x, Char._y-15, true)
// then it fades out over three frames while sparkles play.
//
// A collected coin stays collected when Mario comes back to the room
// (_root["coindata"+room]), until the course starts over.
//
// Enemies drop "bouncing" coins: they fall and bounce off the ground, can only
// be picked up after 12 ticks, blink after 9 seconds and go after 12.

#include <math.h>
#include <stdlib.h>
#include "sfx.h"
#include "coins.h"
#include "camera.h"
#include "objects.h"
#include "object_sprites.h"
#include "game.h"
#include "collision.h"
#include "rooms.h"

#define MAX_COINS 1024

typedef struct {
	float x, y;   // room coordinates of the coin's origin
	int state;    // -1 waiting, 0 and up: frames since it was touched
	bool bounce, gone;
	bool blue;    // "Blue Coin Code": worth 5, and half the power back
	float xspeed, yspeed;
	int count;    // disapearcount
	int entity;   // index in the room, -1 for the bouncing ones
} Coin;

static C2D_SpriteSheet sheet;
static Coin coins[MAX_COINS];
static int coinCount, spinTick;
static int originX, originY, roomNum;

bool coinsInit(const Room *room)
{
	sheet = objectsSheet(); // freed by objectsExit()
	originX = room->origin_x;
	originY = room->origin_y;
	roomNum = roomIndex(room);
	coinCount = spinTick = 0;
	for (int i = 0; i < room->entity_count && coinCount < MAX_COINS; i++) {
		const RoomEntity *e = &room->entities[i];
		if ((e->kind != ENT_COIN && e->kind != ENT_BLUE_COIN) || gameTaken(roomNum, i))
			continue;
		coins[coinCount++] = (Coin){ e->x, e->y, -1, false, false, e->kind == ENT_BLUE_COIN, 0, 0, 0, i };
	}
	return sheet != NULL;
}

void coinsExit(void)
{
	sheet = NULL;
}

void coinsDrop(float x, float y)
{
	// yspeed = -7, xspeed = Math.random()*4-2
	coinsDropSpeed(x, y, rand() / (float)RAND_MAX * 4 - 2, -7);
}

static Coin *dropCoin(float x, float y, float xspeed, float yspeed)
{
	Coin *c = NULL;
	for (int i = 0; i < coinCount && !c; i++)
		if (coins[i].gone)
			c = &coins[i];
	if (!c) {
		if (coinCount >= MAX_COINS)
			return NULL;
		c = &coins[coinCount++];
	}
	*c = (Coin){ x + originX, y + originY, -1, true, false, false, xspeed, yspeed, 0, -1 };
	return c;
}

void coinsDropSpeed(float x, float y, float xspeed, float yspeed)
{
	dropCoin(x, y, xspeed, yspeed);
}

// "BlueCoin" attached with bounce = true (Kamek's BlueCoinSummon): the same, worth 5
void coinsDropBlue(float x, float y)
{
	Coin *c = dropCoin(x, y, rand() / (float)RAND_MAX * 4 - 2, -7);
	if (c)
		c->blue = true;
}

static bool solidAt(float x, float y)
{
	return colSolid(x, y);
}

static bool anyAt(float x, float y)
{
	return colSolid(x, y) || colSemi(x, y);
}

// bouncefunction, in the room's coordinates from the original code
static void bounceStep(Coin *c)
{
	float x = c->x - originX, y = c->y - originY;

	c->yspeed += marioGravity; // _root.gravity
	if (c->yspeed > 0)
		c->yspeed *= 0.97f;
	y += fminf(fmaxf(c->yspeed, -8), 8);
	x += fminf(fmaxf(c->xspeed, -7), 7);

	// (yspeed>0 && Platforms) || BPlatforms, as written in the original
	if ((c->yspeed > 0 && solidAt(x, y + 8)) || colSemi(x, y + 8)) {
		c->yspeed = groundFrictionF(-c->yspeed, 0.5f, 1.2f);
		c->xspeed = groundFrictionF(c->xspeed, 0.3f, 1.1f);
	}
	if (c->xspeed < 0 && solidAt(x - 7, y)) {
		c->xspeed = -c->xspeed * 0.6f;
		c->yspeed = groundFrictionF(c->yspeed, 0.5f, 1.1f);
	}
	if (c->xspeed > 0 && solidAt(x + 7, y)) {
		c->xspeed = -c->xspeed * 0.6f;
		c->yspeed = groundFrictionF(c->yspeed, 0.5f, 1.1f);
	}
	if (c->yspeed < 0 && solidAt(x, y - 8)) {
		c->yspeed = groundFrictionF(-c->yspeed, 0.5f, 1.5f);
		c->xspeed *= 0.95f;
	}
	for (int n = 0; n < 100 && anyAt(x, y + 8); n++)
		y--;
	for (int n = 0; n < 100 && solidAt(x - 7, y); n++)
		x++;
	for (int n = 0; n < 100 && solidAt(x + 7, y); n++)
		x--;
	for (int n = 0; n < 100 && solidAt(x, y - 8); n++)
		y++;

	c->x = x + originX;
	c->y = y + originY;
	if (++c->count > 32 * 12)
		c->gone = true;
}

int coinsCollected(void)
{
	return game.coins;
}

// _root.lastcoinsound: coins taken together jingle once
static int lastSound;

void coinsUpdate(Mario *m)
{
	spinTick++;
	lastSound--;

	float bx0, by0, bx1, by1;
	marioBodyBox(m, &bx0, &by0, &bx1, &by1);

	for (int i = 0; i < coinCount; i++) {
		Coin *c = &coins[i];
		if (c->gone)
			continue;
		if (c->state >= 0) {
			if (c->state < 15)
				c->state++;
			else if (c->bounce)
				c->gone = true; // removeMovieClip()
			continue;
		}
		if (c->bounce) {
			bounceStep(c);
			if (c->gone || c->count <= 12)
				continue;
		}
		const ObjectFrame *of = &object_frames[c->blue ? obj_anim_blue_spin[spinTick % 8] : obj_anim_coin_spin[spinTick % 16]];
		float x0 = c->x - originX + of->f.x, y0 = c->y - originY + of->f.y;
		float x1 = x0 + of->w, y1 = y0 + of->h;
		bool body = bx0 <= x1 && bx1 >= x0 && by0 <= y1 && by1 >= y0;
		bool feet = m->x >= x0 && m->x <= x1 && m->y - 15 >= y0 && m->y - 15 <= y1;
		if (body || feet) {
			c->state = 0;
			if (!c->bounce)
				gameTake(roomNum, c->entity);
			m->fallCount = 0;
			if (c->blue || lastSound <= 0) {
				sfxPlay(SFX_COIN);
				lastSound = 4;
			}
			if (c->blue) {
				game.coins += 5;
				game.lifeCoins += 5;
				game.hpCoinCount += 15;
				game.waterHP = MAX_HP;
				m->power = fminf(m->power + 50, TOTAL_POWER);
			} else {
				game.coins++;
				game.lifeCoins++;
				game.hpCoinCount++;
				game.waterHP = game.waterHP + 1 < MAX_HP ? game.waterHP + 1 : MAX_HP;
			}
		}
	}
}

static void drawFrame(int idx, float x, float y, float alpha)
{
	const ObjectFrame *of = &object_frames[idx];
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, of->f.image), floorf(x) + of->f.x, floorf(y) + of->f.y,
	                0.5f, alpha < 1 ? &tint : NULL, 1.0f, 1.0f);
}

void coinsDraw(float camX, float camY)
{
	if (!sheet)
		return;
	for (int i = 0; i < coinCount; i++) {
		const Coin *c = &coins[i];
		if (c->gone)
			continue;
		float x = c->x - camX, y = c->y - camY;
		if (viewOutside(x, y, 32, 32, 32, 32))
			continue;
		if (c->state < 0) {
			// _alpha = random(100) in its last 3 seconds
			float a = c->bounce && c->count > 32 * 9 ? rand() % 100 / 100.0f : 1;
			drawFrame(c->blue ? obj_anim_blue_spin[spinTick % 8] : obj_anim_coin_spin[spinTick % 16], x, y, a);
			continue;
		}
		// frames 4-7: the coin fades out (alpha tween with -100 easing, so t squared)
		if (c->state < 3) {
			float t = c->state / 3.0f;
			drawFrame(c->blue ? obj_anim_blue_spin[c->state % 8] : obj_anim_coin_spin[c->state % 16], x, y, 1 - t * t);
		}
		if (c->state < 14)
			drawFrame(c->blue ? obj_anim_blue_sparkle[c->state] : obj_anim_coin_sparkle[c->state], x, y, 1);
	}
}

void coinsDrawIcon(float x, float y)
{
	if (sheet)
		drawFrame(obj_anim_coin_spin[spinTick % 16], x, y, 1);
}

int coinsIconFrame(void)
{
	return obj_anim_coin_spin[spinTick % 16];
}

void coinsDrawIconScaled(float x, float y, float scale)
{
	if (!sheet)
		return;
	const ObjectFrame *of = &object_frames[coinsIconFrame()];
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, of->f.image), x + of->f.x * scale, y + of->f.y * scale, 0.5f, NULL,
	                scale, scale);
}

void coinsDrawIconFrame(float x, float y, int tick, float alpha)
{
	if (sheet)
		drawFrame(obj_anim_coin_spin[tick % 16], x, y, alpha);
}
