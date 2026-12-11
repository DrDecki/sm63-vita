// The bowling balls of 1-4, 3-2 and 6-1-2. Each ball is a clip on the room's BackGFX that
// moves it along a path drawn in Flash ("Bowling Ball Animation" and the
// others), looping, and stopped while the game is paused or held still
// (PauseGame, playpause). The coded "Bowling Ball" each frame:
// - leaves an EnemyHurtBox at 30% where it is, which hurts enemies;
// - against Mario's body, with its "box" (Xtra Box 2, 1.5 times, 19 px down):
//   in the air, MarioHit(2, 90, -5, +-3, 7, "Mario-Squish", true);
//   on the ground, MarioHit(2, 90, 0, 0, 0, "Mario-Squish") and the "Squish" clip.
#include <citro2d.h>
#include <string.h>
#include "sheets.h"
#include "balls.h"
#include "camera.h"
#include "bowling.h"
#include "enemies.h"
#include "game.h"
#include "sfx.h"

#define MAX_BALLS 8

static struct {
	const BowlingClip *clip;
	int frame;
} balls[MAX_BALLS];
static int count;
static int originX, originY;
static C2D_SpriteSheet sheet;

bool ballsInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	count = 0;
	for (int i = 0; i < BOWLING_CLIP_COUNT && count < MAX_BALLS; i++) {
		if (strcmp(bowling_clips[i].room, room->id) != 0)
			continue;
		balls[count].clip = &bowling_clips[i];
		balls[count].frame = bowling_clips[i].start; // gotoAndPlay(n) on load
		count++;
	}
	return sheetKeep(&sheet, count > 0, "romfs:/gfx/bowling.t3x");
}

void ballsExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	count = 0;
}

static const BowlingFrame *frameOf(int i, float *x, float *y, float *s)
{
	const BowlingPath *p = &bowling_paths[balls[i].clip->path];
	const BowlingFrame *f = &p->frames[balls[i].frame];
	*x = balls[i].clip->x + f->x / 4.0f;
	*y = balls[i].clip->y + f->y / 4.0f;
	*s = f->scale / 1024.0f;
	return f;
}

void ballsUpdate(Mario *m)
{
	if (game.playpause)
		return;
	for (int i = 0; i < count; i++) {
		const BowlingPath *p = &bowling_paths[balls[i].clip->path];
		if (++balls[i].frame >= p->count)
			balls[i].frame = p->repeat;
		float x, y, s;
		const BowlingFrame *f = frameOf(i, &x, &y, &s);
		if (!f->hurts)
			continue;
		enemiesAddHurtBox(x, y, 0.3f, 0.3f, 1);
		float box[4] = { x + s * (-0.05f - 22.96f), y + s * (19.05f - 22.6f),
		                 x + s * (-0.05f + 22.96f), y + s * (19.05f + 22.6f) };
		float b[4];
		if (!marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]) ||
		    b[2] < box[0] || b[0] > box[2] || b[3] < box[1] || b[1] > box[3])
			continue;
		if (m->air) {
			// the original adds the clip's _x twice: Mario is almost always "on the left"
			float side = x + balls[i].clip->x;
			marioHit(m, 2, 90, -5, m->x > side ? 3 : -3, 7, SFX_SQUISH, true);
		} else if (m->blink <= 0 && marioHit(m, 2, 90, 0, 0, 0, SFX_SQUISH, false)) {
			marioStartSquish(m);
		}
	}
}

void ballsDraw(float camX, float camY)
{
	if (!count || !sheet)
		return;
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, 0);
	for (int i = 0; i < count; i++) {
		float x, y, s;
		frameOf(i, &x, &y, &s);
		x += originX - camX;
		y += originY - camY;
		float w = BOWLING_BALL_W * s, h = BOWLING_BALL_H * s;
		if (s <= 0 || viewOutside(x, y, w, h, w, h))
			continue;
		// GBBE 1 at (-40.5, -40) in "Bowling Ball"
		C2D_DrawImageAt(img, x - 40.5f * s, y - 40 * s, 0.5f, NULL, s, s);
	}
}
