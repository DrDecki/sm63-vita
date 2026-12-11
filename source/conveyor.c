#include <math.h>
#include <citro2d.h>
#include "sheets.h"
#include "conveyor.h"
#include "camera.h"
#include "params.h"
#include "conveyor_sprites.h"

#define MAX_BELTS 48

// "Conveyor Belt Top Repeat 64 Px" / "(Small) 8 Px": if (speed == undefined)
// speed = 4; frame = 1; onEnterFrame: frame += speed, wrapped to 1..32,
// gotoAndStop(Math.round(frame)). With steps of 4 from frame 1, it only shows
// frames 1, 5, ... 29: the atlas has those 8 of each.
typedef struct {
	float x, y;
	int speed, frame; // frame: 1..32
	bool small;
} Belt;

static Belt belts[MAX_BELTS];
static int beltCount;
static float originX, originY;
static C2D_SpriteSheet sheet;

bool conveyorInit(const Room *room)
{
	beltCount = 0;
	originX = room->origin_x;
	originY = room->origin_y;
	for (int i = 0; i < room->entity_count && beltCount < MAX_BELTS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_CONVEYOR)
			continue;
		Belt *b = &belts[beltCount++];
		b->x = e->x - originX;
		b->y = e->y - originY;
		b->speed = (int)paramNum(e->text, "speed", 4);
		b->frame = 1;
		b->small = e->m[0] != 0 || e->m[1] != 0 || e->m[2] != 0 || e->m[3] != 0;
	}
	return sheetKeep(&sheet, beltCount > 0, "romfs:/gfx/conveyor.t3x");
}

void conveyorExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	beltCount = 0;
}

void conveyorUpdate(void)
{
	for (int i = 0; i < beltCount; i++) {
		Belt *b = &belts[i];
		b->frame += b->speed;
		if (b->frame < 1)
			b->frame += 32;
		else if (b->frame > 32)
			b->frame -= 32;
	}
}

void conveyorDraw(float camX, float camY)
{
	if (!sheet)
		return;
	for (int i = 0; i < beltCount; i++) {
		const Belt *b = &belts[i];
		float x = floorf(b->x + originX - camX), y = floorf(b->y + originY - camY);
		if (viewOutside(x, y, 40, 40, 40, 40))
			continue;
		int step = ((b->frame - 1) / 4) % CONVEYOR_STEPS;
		const SpriteFrame *f = &conveyor_frames[(b->small ? CONVEYOR_STEPS : 0) + step];
		C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, f->image), x + f->x, y + f->y, 0.5f, NULL, 1, 1);
	}
}
