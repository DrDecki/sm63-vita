// Mario's "bosscinema" (attackFrame = "bosscinema", "Mario Boss Cinema"): he stands
// and listens while a boss talks: 8-12's Clown Car, Kamek (9-07, 9-08), the Big
// Bully. Bowser's fights draw the same clip from Bowser's atlas (bowser.c). The
// atlas is small (6 images) and loaded the first time it's needed.
#include <citro2d.h>
#include <math.h>
#include "mariocinema.h"
#include "mariocinema_sprites.h"
#include "luigiboss_sprites.h"
#include "game.h"
#include "bowser.h"
#include "world.h"

static C2D_SpriteSheet sheet;
static int frame;

void marioCinemaDraw(const Mario *m, float camX0, float camY0)
{
	if (m->shownAction != ACT_CINEMA || bowserOn()) {
		frame = 0;
		return;
	}
	if (!sheet && !game.luigi)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/mariocinema.t3x");
	const Room *room = worldRoom();
	if (game.luigi) {
		if (room)
			luigiBossDraw(false, frame++, floorf(m->x + room->origin_x - camX0), floorf(m->y + room->origin_y - camY0), m->facing);
		return;
	}
	if (!sheet || !room)
		return;
	// in charClip (3 pixels up), turned with Char's _xscale, like bowserDrawMario
	float x = floorf(m->x + room->origin_x - camX0), y = floorf(m->y + room->origin_y - camY0) - 3;
	const SpriteFrame *f = &mariocinema_frames[mariocinema_anim[frame++ % MARIOCINEMA_FRAMES]];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->image);
	float sx = m->facing, w = img.subtex->width;
	C2D_DrawParams p = {{x, y, sx < 0 ? -w : w, img.subtex->height},
	                    {sx < 0 ? w + f->x : -f->x, -f->y}, 0.5f, 0};
	C2D_DrawImage(img, &p, NULL);
}

static C2D_SpriteSheet luigiSheet;

void luigiBossDraw(bool grab, int frame, float x, float y, float facing)
{
	if (!luigiSheet)
		luigiSheet = C2D_SpriteSheetLoad("romfs:/gfx/luigiboss.t3x");
	if (!luigiSheet)
		return;
	int n = grab ? LUIGIBOSS_GRAB_FRAMES : LUIGIBOSS_CINEMA_FRAMES;
	frame = grab ? (frame < 0 ? 0 : frame >= n ? n - 1 : frame) : frame % n; // the cinema loops
	const SpriteFrame *f = &luigiboss_frames[(grab ? luigiboss_anim_grab : luigiboss_anim_cinema)[frame]];
	C2D_Image img = C2D_SpriteSheetGetImage(luigiSheet, f->image);
	float w = img.subtex->width;
	C2D_DrawParams p = {{x, y, facing < 0 ? -w : w, img.subtex->height},
	                    {facing < 0 ? w + f->x : -f->x, -f->y}, 0.5f, 0};
	C2D_DrawImage(img, &p, NULL);
}
