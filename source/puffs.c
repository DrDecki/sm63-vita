// The wind and fog puffs (see puffs.h). Each clip moves one "Cloud PLatform Clip
// 1" (a cloud bitmap picked at random, its middle at x 0 and 12 below its top)
// by motion tweens, then waits: its frame script jumps a random way ahead, and
// the last frame gives it a new size; it starts over.
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "puffs.h"
#include "puffs_table.h"
#include "game.h"

#define MAX_PUFFS 80

typedef struct {
	short f;
	float tx, ty, s, a;
} Key;

typedef struct {
	const Key *keys;
	int nkeys;
	int blank;          // the frame after the last keyframe: nothing shown from here
	int jump, jumpRange; // the frame whose script jumps ahead by random(jumpRange)
	int last;           // the frame that gives a new size (then frame 0)
	int base, range;    // that size
} Timeline;

static const Key windKeys[] = { {0, 0, 0, 1, 0}, {5, 0, -41.4f, 1, 0.5f}, {23, 0, -190.35f, 1, 0.5f}, {29, 0, -240, 1, 0} };
static const Key upKeys[] = { {0, 0, 0, 1, 0}, {9, 0, -44.1f, 1, 0.30078f}, {39, 0, -191.05f, 1, 0.30078f}, {49, 0, -240, 1, 0} };
static const Key downKeys[] = { {0, 0, 0, 1, 0}, {4, 0, 16, 1, 0.5f}, {12, 0, 48, 1, 0.5f}, {15, 0, 60, 1, 0} };
static const Key sideKeys[] = { {0, 0, 0, 1, 0}, {9, 41.5f, -1.1f, 1, 0.30078f}, {39, 179.85f, -4.8f, 1, 0.30078f}, {49, 225.95f, -6, 1, 0} };
static const Key fogKeys[] = { {0, 0, 0, 1, 0}, {14, 0, 0, 1.48276f, 0.19922f}, {29, 0, 0, 2, 0} };

static const Timeline timelines[] = {
	[PUFF_WIND] = { windKeys, 4, 30, 30, 30, 79, 80, 40 },
	[PUFF_UP]   = { upKeys, 4, 50, 50, 30, 99, 80, 40 },
	[PUFF_DOWN] = { downKeys, 4, 16, 16, 40, 65, 80, 40 },
	[PUFF_SIDE] = { sideKeys, 4, 50, 50, 30, 99, 70, 60 },
	// frame 30: gotoAndPlay(random(15) + 32); frame 49: gotoAndPlay(1), new size
	[PUFF_FOG]  = { fogKeys, 3, 30, 30, 15, 49, 90, 20 },
};

// "1- Moving Clouds" (1-3's FrontGFX): 120 frames, playing while the game isn't
// paused; 7 layers where a cloud (x2, 30 %) slides left across the cannon's way,
// fades out over its last 8 or so frames, and comes back further right.
// Each key: its frame, place, alpha, and whether it tweens to the next (an empty
// keyframe: alpha -1)
typedef struct { short f; float tx, ty, a; bool tween; } StreakKey;
#define STREAK_FRAMES 120
static const StreakKey streak2[] = { {0, 0, 0, -1, false}, {4, 1330, -490, 0.30078f, true}, {43, -70, -490, 0.30078f, true}, {51, -270, -490, 0, false}, {52, 0, 0, -1, false} };
static const StreakKey streak4[] = { {0, 0, 0, -1, false}, {14, 1318.3f, -430.1f, 0.30078f, true}, {61, -161.7f, -430.1f, 0.30078f, true}, {67, -321.7f, -430.1f, 0, false},
                                     {69, 1298.3f, -334.1f, 0.30078f, true}, {111, 98.3f, -334.1f, 0.30078f, true}, {119, -61.7f, -334.1f, 0, false} };
static const StreakKey streak5[] = { {0, 0, 0, -1, false}, {24, 1298.3f, -374.1f, 0.30078f, true}, {66, 98.3f, -374.1f, 0.30078f, true}, {74, -61.7f, -374.1f, 0, false} };
static const StreakKey streak3[] = { {0, 669.75f, -334.1f, 0.30078f, true}, {20, 98.3f, -334.1f, 0.30078f, true}, {28, -61.7f, -334.1f, 0, false},
                                     {58, 1330, -490, 0.30078f, true}, {97, -70, -490, 0.30078f, true}, {105, -270, -490, 0, false} };
static const StreakKey streak7[] = { {0, 73.6f, -490, 0.30078f, true}, {4, -70, -490, 0.30078f, true}, {12, -270, -490, 0, false}, {13, 0, 0, -1, false},
                                     {97, 1298.3f, -334.1f, 0.30078f, true}, {119, 697.05f, -334.1f, 0.30078f, false} };
static const StreakKey streak1[] = { {0, 1330, -690, 0.30078f, true}, {49, -70, -690, 0.30078f, true}, {59, -270, -690, 0, false}, {63, 0, 0, -1, false},
                                     {85, 1330, -490, 0.30078f, true}, {119, 109.5f, -490, 0.30078f, false} };
static const StreakKey streak6[] = { {0, 0, 0, -1, false}, {48, 1330, -490, 0.30078f, true}, {87, -70, -490, 0.30078f, true}, {95, -270, -490, 0, false}, {96, 0, 0, -1, false} };
static const struct { const StreakKey *k; int n; } streakTracks[] = {
	{ streak2, 5 }, { streak4, 7 }, { streak5, 4 }, { streak3, 6 }, { streak7, 6 }, { streak1, 6 }, { streak6, 5 },
};
#define STREAK_TRACKS 7

typedef struct {
	const PuffDef *d;
	int frame, cloud;
	float scale;
	signed char clouds[STREAK_TRACKS]; // PUFF_STREAKS: each layer's cloud
} Puff;

static Puff puffs[MAX_PUFFS];
static int puffCount;
static int originX, originY;
static C2D_SpriteSheet sheet;

// the script of the frame it's just come to
static void frameScript(Puff *p)
{
	if (p->d->kind == PUFF_STREAKS)
		return;
	const Timeline *t = &timelines[p->d->kind];
	if (p->frame == t->jump)
		p->frame = p->d->kind == PUFF_FOG ? 31 + rand() % t->jumpRange : p->frame + rand() % t->jumpRange;
	if (p->frame == t->last) {
		p->scale = (t->base + rand() % t->range) / 100.0f;
		if (p->d->kind == PUFF_FOG) {
			p->frame = 0;
			p->cloud = rand() % 3;
		}
	}
}

void puffsInit(const Room *room)
{
	puffCount = 0;
	originX = room->origin_x;
	originY = room->origin_y;
	for (size_t i = 0; i < sizeof(puff_defs) / sizeof(puff_defs[0]) && puffCount < MAX_PUFFS; i++) {
		const PuffDef *d = &puff_defs[i];
		if (strcmp(d->room, room->id))
			continue;
		Puff *p = &puffs[puffCount++];
		p->d = d;
		p->cloud = rand() % 3;
		p->scale = (d->base + (d->range ? rand() % d->range : 0)) / 100.0f;
		p->frame = d->start > 0 ? rand() % d->start : 0;
		for (int k = 0; k < STREAK_TRACKS; k++)
			p->clouds[k] = rand() % 3;
		if (p->frame)
			frameScript(p);
	}
	if (puffCount && !sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/puffs.t3x");
	else if (!puffCount && sheet) {
		C2D_SpriteSheetFree(sheet);
		sheet = NULL;
	}
}

void puffsUpdate(const Mario *m)
{
	// attackFrame == "Star": they stop
	if (m->action == ACT_STAR)
		return;
	for (int i = 0; i < puffCount; i++) {
		Puff *p = &puffs[i];
		if (p->d->kind == PUFF_STREAKS) {
			// onEnterFrame: play() unless PauseGame
			if (game.paused)
				continue;
			p->frame = (p->frame + 1) % STREAK_FRAMES;
			// a layer's cloud comes back (a new clip): one of the three again
			for (int k = 0; k < STREAK_TRACKS; k++)
				for (int j = 1; j < streakTracks[k].n; j++)
					if (streakTracks[k].k[j].f == p->frame && streakTracks[k].k[j].a > 0 && streakTracks[k].k[j - 1].a <= 0)
						p->clouds[k] = rand() % 3;
			continue;
		}
		const Timeline *t = &timelines[p->d->kind];
		if (++p->frame > t->last) {
			p->frame = 0;
			p->cloud = rand() % 3;
		}
		frameScript(p);
	}
}

// one cloud: (tx, ty) from the clip, scale k, its middle at x 0 and 12 below its top
static void cloudDraw(int cloud, float x0, float y0, float k, float alpha)
{
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, cloud);
	float w = img.subtex->width;
	float x = x0 - k * w / 2, y = y0 - k * 12;
	if (x + w * k < -80 || x > 480 || y + 24 * k < -40 || y > 280)
		return;
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	C2D_DrawImageAt(img, x, y, 0.5f, &tint, k, k);
}

static void streaksDraw(const Puff *p, float camX, float camY)
{
	for (int k = 0; k < STREAK_TRACKS; k++) {
		const StreakKey *keys = streakTracks[k].k;
		int n = streakTracks[k].n, j = 0;
		while (j + 1 < n && keys[j + 1].f <= p->frame)
			j++;
		StreakKey v = keys[j];
		if (v.a < 0)
			continue;
		if (v.tween && j + 1 < n) {
			const StreakKey *b = &keys[j + 1];
			float u = (float)(p->frame - v.f) / (b->f - v.f);
			v.tx += (b->tx - v.tx) * u;
			v.ty += (b->ty - v.ty) * u;
			v.a += (b->a - v.a) * u;
		}
		if (v.a <= 0.004f)
			continue;
		cloudDraw(p->clouds[k], p->d->x + originX - camX + v.tx, p->d->y + originY - camY + v.ty, 2, v.a);
	}
}

void puffsDraw(float camX, float camY)
{
	if (!sheet)
		return;
	for (int i = 0; i < puffCount; i++) {
		const Puff *p = &puffs[i];
		if (p->d->kind == PUFF_STREAKS) {
			streaksDraw(p, camX, camY);
			continue;
		}
		const Timeline *t = &timelines[p->d->kind];
		if (p->frame >= t->blank)
			continue;
		int k = 0;
		while (k + 1 < t->nkeys && t->keys[k + 1].f <= p->frame)
			k++;
		Key v = t->keys[k];
		if (k + 1 < t->nkeys) {
			const Key *a = &t->keys[k], *b = &t->keys[k + 1];
			float u = (float)(p->frame - a->f) / (b->f - a->f);
			v.tx = a->tx + (b->tx - a->tx) * u;
			v.ty = a->ty + (b->ty - a->ty) * u;
			v.s = a->s + (b->s - a->s) * u;
			v.a = a->a + (b->a - a->a) * u;
		}
		if (v.a <= 0.004f)
			continue;
		C2D_Image img = C2D_SpriteSheetGetImage(sheet, p->cloud);
		float S = p->scale, k2 = S * v.s, w = img.subtex->width;
		float x = p->d->x + originX - camX + p->d->facing * S * v.tx - p->d->facing * k2 * w / 2;
		float y = p->d->y + originY - camY + S * v.ty - k2 * 12;
		if (x + w * k2 < -80 || x - w * k2 > 480 || y + 24 * k2 < -40 || y > 280)
			continue;
		C2D_ImageTint tint;
		C2D_AlphaImageTint(&tint, v.a);
		C2D_DrawImageAt(img, x, y, 0.5f, &tint, p->d->facing * k2, k2);
	}
}
