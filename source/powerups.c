// "Rainbow Star" (Course Items-PL/.../Power-Ups): frame 2 (from 0) waits,
//     if (this.hitTest(Char.charClip.body) || this.hitTest(Char._x, Char._y - 15, true)) {
//         starfunction(); play();
//     }
// with, on the copy placed in the room,
//     starfunction = function () {
//         _root.StartNewMusicAndIntroNoVar("WingCap - Intro", "WingCap - Repeat");
//         _root.PowerTimer = 32*45;   (45 s in 1-3, 30 s at the Castle)
//         _root.WingCap = true;
//     };
// Frames 3 to 9 tween it 20 px up and out (alpha 0), 10 to 58 are empty, and
// frame 59 goes back to the waiting frame: it can be taken again. The frames
// only move on while the game isn't paused.
//
// M1-1's sets _root.Invisible instead (the vanish cap, 30 s): Mario is drawn at
// 50%, enemies can't hurt him (MarioHit), and he goes through the
// "invisground" walls; the timer doesn't run out while he's inside one.
//
// CharCode, each tick: _root.PowerTimer -= 1, and at 0 the power-ups end
// (WingCap = false) and the course's song starts over (PlayMusicAndIntro).
//
// Each copy has its own look (export_rooms.py star_look): look=half (alpha 0.5:
// the vanish cap's), metal (grey: AdjustColor brightness 40, contrast -51,
// saturation -100, and its bevel: gfx/starbevel, export_starbevel.py), pale (brightness 45, saturation -78,
// the wing cap's), and glow=<color>/<blur>/<strength> (the yellow glow of the
// Starman's, grey or white ones) around it. The white glow of "Rainbow Star"
// itself is in the pictures (export_powerups.py).
#include <citro2d.h>
#include <math.h>
#include <string.h>
#include "sheets.h"
#include "powerups.h"
#include "camera.h"
#include "game.h"
#include "music.h"
#include "powerup_sprites.h"
#include "world.h"
#include "collision.h"
#include "params.h"
#include "enemies.h"

#define MAX_STARS 32

static struct {
	float x, y;  // the original's coordinates
	int frame;
	int seconds;
	const char *p;  // its starfunction(): "power=Metal;time=30;music=MetalCap;off=Invisible"
	bool half, metal, pale;
	u32 glow;       // 0xAABBGGRR, 0: none
	float glowSize;
} stars[MAX_STARS];
static int count;
static C2D_SpriteSheet bevelSheet; // the grey stars' bevel (starbevel.t3x)
static int anim;  // "Rainbow Star Animation" plays by itself
static C2D_SpriteSheet sheet;

bool powerupsInit(const Room *room)
{
	count = 0;
	return powerupsAddStars(room, false);
}

// "look=a+b" (its n letters) has the word w
static bool lookHas(const char *look, size_t n, const char *w)
{
	const char *f = look ? strstr(look, w) : NULL;
	return f && f + strlen(w) <= look + n;
}

// switched: the ones that come with a Switch
bool powerupsAddStars(const Room *room, bool switched)
{
	for (int i = 0; i < room->entity_count && count < MAX_STARS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_RAINBOW_STAR || !ENTITY_SWITCHED(e) != !switched)
			continue;
		stars[count].x = e->x - room->origin_x;
		stars[count].y = e->y - room->origin_y;
		stars[count].frame = 2;
		stars[count].seconds = (int)paramNum(e->text, "time", 30);
		stars[count].p = e->text;
		const char *look = paramFind(e->text, "look");
		size_t n = look ? strcspn(look, ";") : 0;
		stars[count].half = lookHas(look, n, "half");
		stars[count].metal = lookHas(look, n, "metal");
		stars[count].pale = lookHas(look, n, "pale");
		const char *g = paramFind(e->text, "glow");
		stars[count].glow = 0;
		if (g) {
			unsigned c = strtoul(g, NULL, 16);
			const char *b = strchr(g, '/');
			float blur = b ? strtof(b + 1, NULL) : 5;
			const char *st = b ? strchr(b + 1, '/') : NULL;
			float k = st ? strtof(st + 1, NULL) : 1;
			// the glow's own strength: its alpha (a blur of the star's alpha, times strength)
			stars[count].glow = C2D_Color32(c >> 16 & 255, c >> 8 & 255, c & 255, (u8)fminf(255, 120 * k));
			stars[count].glowSize = blur / 2;
		}
		count++;
	}
	bool metal = false;
	for (int i = 0; i < count; i++)
		metal |= stars[i].metal;
	bool ok = sheetKeep(&sheet, count > 0, "romfs:/gfx/powerups.t3x");
	return sheetKeep(&bevelSheet, metal, "romfs:/gfx/starbevel.t3x") && ok;
}

void powerupsExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	if (bevelSheet)
		C2D_SpriteSheetFree(bevelSheet);
	bevelSheet = NULL;
	count = 0;
}

void powerupsReset(void)
{
	game.wingCap = false;
	game.invisible = false;
	game.metal = false;
	game.invincible = false;
	game.powerTimer = 0;
}

void powerupsUpdate(Mario *m)
{
	if (game.paused)
		return;
	anim = (anim + 1) % RAINBOW_FRAMES;
	float b[4];
	bool body = marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]);
	for (int i = 0; i < count; i++) {
		if (stars[i].frame != 2) {
			if (++stars[i].frame > 59)
				stars[i].frame = 2;
			continue;
		}
		const ObjectFrame *f = &rainbow_frames[anim];
		const float g = RAINBOW_GLOW_PAD;
		float x0 = stars[i].x + f->f.x + g, y0 = stars[i].y + f->f.y + g, x1 = x0 + f->w - 2 * g, y1 = y0 + f->h - 2 * g;
		float px = m->x, py = m->y - 15;
		bool hit = (body && b[0] <= x1 && b[2] >= x0 && b[1] <= y1 && b[3] >= y0) ||
		           (px >= x0 && px <= x1 && py >= y0 && py <= y1);
		if (!hit || m->action == ACT_WARP)
			continue;
		const char *p = stars[i].p;
		if (paramIs(p, "music", "MetalCap", false))
			musicPlay(MUSIC_METALCAP_INTRO, MUSIC_METALCAP);
		else
			musicPlay(MUSIC_WINGCAP_INTRO, MUSIC_WINGCAP);
		game.powerTimer = 32 * stars[i].seconds;
		static const char *const names[4] = { "WingCap", "Invisible", "Metal", "Invincible" };
		bool *flags[4] = { &game.wingCap, &game.invisible, &game.metal, &game.invincible };
		const char *off = paramFind(p, "off");
		for (int k = 0; k < 4; k++) {
			if (paramIs(p, "power", names[k], k == 0))
				*flags[k] = true;
			else if (off && strstr(off, names[k]) && strstr(off, names[k]) < off + strcspn(off, ";"))
				*flags[k] = false;
		}
		stars[i].frame = 3;
	}

	if (game.invisible) {
		// inside an "invisground" wall, the cap lasts until he's out
		float hw = m->wide, t = m->tall;
		if (colInvisible(m->x, m->y - t / 2) || colInvisible(m->x, m->y - t) ||
		    colInvisible(m->x + hw, m->y - t / 2) || colInvisible(m->x - hw, m->y - t / 2)) {
			if (game.powerTimer < 2)
				game.powerTimer = 2;
			if (game.powerTimer < 32)
				game.powerTimer += 4;
		}
	}
	if (game.wingCap || game.invisible || game.metal || game.invincible) {
		// the star: an "EnemyHurtBox" on Mario every tick
		if (game.invincible)
			enemiesAddHurtBox(m->x, m->y - 20, 0.6f, 1, 3);
		if (--game.powerTimer <= 0) {
			powerupsReset();
			const Room *r = worldRoom();
			if (r)
				musicPlayRoom(r->id);
		}
	}
}

// the pause's debug page: power-up k (0 WingCap, 1 Invisible, 2 Metal,
// 3 Invincible) as a Rainbow Star gives it, for 30 seconds (the time of most of
// the game's stars): its song, PowerTimer, its flag (the others are kept)
void powerupsGive(int k)
{
	bool *flags[4] = { &game.wingCap, &game.invisible, &game.metal, &game.invincible };
	if (k < 0 || k > 3)
		return;
	if (k == 2)
		musicPlay(MUSIC_METALCAP_INTRO, MUSIC_METALCAP);
	else
		musicPlay(MUSIC_WINGCAP_INTRO, MUSIC_WINGCAP);
	game.powerTimer = 32 * 30;
	*flags[k] = true;
}

// _visible = PowerTimer > 32*5 || Math.round(PowerTimer/Math.round(PowerTimer/32))%2 == 0
// (a division by 0 below 16 ticks: hidden): the cap blinks in its last 5 seconds
static bool capShown(void)
{
	int t = game.powerTimer;
	if (t > 32 * 5)
		return true;
	float r = roundf(t / 32.0f);
	return r != 0 && (int)roundf(t / r) % 2 == 0;
}

bool powerupsWingsVisible(void)
{
	return game.wingCap && capShown();
}

// Char._alpha = 50 with the vanish cap, 100 while it blinks off
bool powerupsInvisibleShown(void)
{
	return game.invisible && capShown();
}

// Char.gotoAndStop(2..4) while the power shows (it blinks off like the caps):
// 2 the metal cap (charClip greyed: AdjustColorFilter saturation -100), 3 the
// star (a blue GlowFilter), 4 both (a white glow)
bool powerupsMetalShown(void)
{
	return game.metal && capShown();
}

int powerupsGlow(void)
{
	if (!game.invincible || !capShown())
		return 0;
	return game.metal ? 2 : 1;
}

// a star with its look (see the top)
static void drawStar(int i, C2D_Image img, int image, float x, float y, float a)
{
	C2D_ImageTint tint;
	if (stars[i].glow) {
		// the GlowFilter: the picture in its colour, a little to each side, under it
		u32 c = stars[i].glow;
		C2D_PlainImageTint(&tint, (c & 0xFFFFFF) | (u32)((c >> 24) * a) << 24, 1);
		float d = stars[i].glowSize, e = d * 0.7f;
		const float o[8][2] = { {-d, 0}, {d, 0}, {0, -d}, {0, d}, {-e, -e}, {e, -e}, {-e, e}, {e, e} };
		for (int k = 0; k < 8; k++)
			C2D_DrawImageAt(img, x + o[k][0], y + o[k][1], 0.5f, &tint, 1, 1);
	}
	if (stars[i].metal) {
		// grey = 0.49 luma + 52, as Metal Mario (mario.c)
		C2D_PlainImageTint(&tint, C2D_Color32(157, 157, 157, (u8)(255 * a)), 1);
		C2D_SetTintMode(C2D_TintLuma);
		C2D_DrawImageAt(img, x, y, 0.5f, &tint, 1, 1);
		C2D_SetTintMode(C2D_TintSolid);
		C2D_PlainImageTint(&tint, C2D_Color32(255, 255, 255, (u8)(52 * a)), 1);
		C2D_DrawImageAt(img, x, y, 0.5f, &tint, 1, 1);
		// the BevelFilter (distance 2, 45 degrees): its light and shadow, worked out beforehand
		if (bevelSheet) {
			C2D_AlphaImageTint(&tint, a);
			C2D_DrawImageAt(C2D_SpriteSheetGetImage(bevelSheet, image), x, y, 0.5f, &tint, 1, 1);
		}
	} else if (stars[i].pale) {
		// saturation -78: 78% of the way to the luma; then + 45 (added)
		C2D_PlainImageTint(&tint, C2D_Color32(255, 255, 255, (u8)(255 * a)), 0.78f);
		C2D_SetTintMode(C2D_TintLuma);
		C2D_DrawImageAt(img, x, y, 0.5f, &tint, 1, 1);
		C2D_SetTintMode(C2D_TintSolid);
		C2D_Flush();
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE, GPU_ZERO, GPU_ONE);
		C2D_PlainImageTint(&tint, C2D_Color32(45, 45, 45, (u8)(255 * a)), 1);
		C2D_DrawImageAt(img, x, y, 0.5f, &tint, 1, 1);
		C2D_Flush();
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
	} else {
		C2D_AlphaImageTint(&tint, a);
		C2D_DrawImageAt(img, x, y, 0.5f, a < 1 ? &tint : NULL, 1, 1);
	}
}

void powerupsDraw(float camX, float camY)
{
	const Room *room = worldRoom();
	if (!sheet || !room)
		return;
	const ObjectFrame *f = &rainbow_frames[anim];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->f.image);
	for (int i = 0; i < count; i++) {
		int fr = stars[i].frame;
		if (fr >= 10)
			continue;
		float t = fr <= 3 ? 0 : (fr - 3) / 6.0f;
		float x = floorf(stars[i].x + room->origin_x - camX), y = floorf(stars[i].y + room->origin_y - camY - 20 * t);
		if (viewOutside(x, y, 30, 30, 30, 30))
			continue;
		drawStar(i, img, f->f.image, x + f->f.x, y + f->f.y, (1 - t) * (stars[i].half ? 0.5f : 1));
	}
}
