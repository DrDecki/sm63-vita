// The 1-Up mushrooms ("1 Up Code"). Stopped on frame 0, "1-Up Animation" in
// high quality: "1 up Glow" under "1-Up Light Effect", which turns 3 degrees a
// tick. When its "box" (Xtra/Blank Movieclip at 28% by 94%: 7.5 pixels each
// way) touches Mario's body, or the point 15 pixels over his feet, it plays
// "collect": _root.CharLives += 1, the "1up" sound, and it stays taken
// (_root["coindata"+playingcourse][coinnum] = 1); it stops at "end", empty.

#include <math.h>
#include <citro2d.h>
#include "sheets.h"
#include "oneup.h"
#include "camera.h"
#include "game.h"
#include "rooms.h"
#include "sfx.h"
#include "oneup_sprites.h"

#define MAX_ONEUPS 48 // C-4 (star coin 1): 44
#define BOX 7.5f

typedef struct {
	float x, y;    // from the room's origin
	int entity;
	int frame;     // -1 waiting, then the frames of "collect"
} OneUp;

static OneUp ups[MAX_ONEUPS];
static int upCount, roomNum, originX, originY;
static float lightRot;
static C2D_SpriteSheet sheet;

bool oneupInit(const Room *room)
{
	roomNum = roomIndex(room);
	originX = room->origin_x;
	originY = room->origin_y;
	upCount = 0;
	for (int i = 0; i < room->entity_count && upCount < MAX_ONEUPS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind == ENT_ONE_UP && !gameTaken(roomNum, i))
			ups[upCount++] = (OneUp){ e->x - originX, e->y - originY, i, -1 };
	}
	return sheetKeep(&sheet, upCount > 0, "romfs:/gfx/oneup.t3x");
}

void oneupExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	upCount = 0;
}

void oneupUpdate(const Mario *m)
{
	lightRot += 3;
	for (int i = 0; i < upCount; i++) {
		OneUp *u = &ups[i];
		if (u->frame >= 0) {
			if (u->frame < (int)(sizeof(oneup_anim_collect) / sizeof(oneup_anim_collect[0])))
				u->frame++;
			continue;
		}
		float x0 = u->x - BOX, x1 = u->x + BOX, y0 = u->y - BOX, y1 = u->y + BOX;
		float a, b, c, d;
		bool body = marioBodyBox(m, &a, &b, &c, &d) && a <= x1 && c >= x0 && b <= y1 && d >= y0;
		bool point = m->x >= x0 && m->x <= x1 && m->y - 15 >= y0 && m->y - 15 <= y1;
		if (body || point) {
			u->frame = 0;
			game.lives++;
			sfxPlay(SFX_ONE_UP);
			gameTake(roomNum, u->entity);
		}
	}
}

static void drawFrame(int idx, float x, float y, float angle)
{
	const SpriteFrame *f = &oneup_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->image);
	float w = img.subtex->width, h = img.subtex->height;
	C2D_DrawParams p = { { x, y, w, h }, { -f->x, -f->y }, 0.5f, angle };
	C2D_DrawImage(img, &p, NULL);
}

void oneupDraw(float camX, float camY)
{
	if (!sheet)
		return;
	for (int i = 0; i < upCount; i++) {
		const OneUp *u = &ups[i];
		float x = floorf(u->x + originX - camX), y = floorf(u->y + originY - camY);
		if (viewOutside(x, y, 90, 90, 90, 90))
			continue;
		if (u->frame < 0) {
			drawFrame(oneup_anim_glow[0], x, y, 0);
			drawFrame(oneup_anim_light[0], x, y, lightRot * (float)M_PI / 180);
		} else if (u->frame < (int)(sizeof(oneup_anim_collect) / sizeof(oneup_anim_collect[0]))) {
			drawFrame(oneup_anim_collect[u->frame], x, y, 0);
		}
	}
}
