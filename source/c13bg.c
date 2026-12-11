// C-13's sling star cinema: see c13bg.h. The pictures are from
// tools/export_c13bg.py; the room's background "C-13BG" is "C-13 BC Graphic"
// alone, and "C-13FarBG" its sky without the pillars.
//
// "C-13 BG" (a tick a frame once it plays):
//   1-152: Mario ("SlingStar Mario Spin Slow", playing) goes along the guide,
//      turned as it turns (motionTweenOrientToPath), from 0.5 to 0.105 of his
//      size, flipped, eased in (-100)
//   159: FarBackground.play(); "VolcanoErupting" loops, its volume up by 1 a
//      tick to 75 %
//   159-212 (eased out) and 212-265 (eased in): "C-13 BC Graphic" and the
//      meteor (behind it) go down 155 each time
//   260: the volume down by 5 a tick
//   265: "downtransition"; 275: the sound stops, changecourse("8-1")
// "C-13 Far BG": its pillars (in front of the sky) go down, frames 1-53 eased
// out from 0.1 to 108.15, 53-104 eased in to 220, then stop().
// "C-13 Sling Star Path" fades FrontGFX and BackGFX out from its frame 106
// (frame 42 of C-13 BG), 5 % a tick.

#include <citro2d.h>
#include <math.h>
#include "c13bg.h"
#include "c13bg_sprites.h"
#include "camera.h"
#include "room.h"
#include "sfx.h"
#include "readahead.h"

#define DEG ((float)M_PI / 180)
#define METEOR_AT 159
#define END 275
#define FADE_AT 42

static C2D_SpriteSheet sheet, farSheet;
static int frame;          // of C-13 BG, 0 when stopped
static int volume;         // distancevolume
static bool fludd;

// the guide: quadratic curves (start, control, end), in pixels
static const float guide[4][6] = {
	{526.35f, -104, 362.426f, -44.876f, 253.875f, -62.8f},
	{253.875f, -62.8f, 145.327f, -80.719f, 55.95f, -72.425f},
	{55.95f, -72.425f, -33.423f, -64.14f, -81.95f, -22.5f},
	{-81.95f, -22.5f, -94.088f, -12.066f, -108.1f, 14},
};
#define GUIDE_STEPS 16
static float guideLen[4 * GUIDE_STEPS + 1];

static void curve(int k, float u, float *x, float *y, float *tx, float *ty)
{
	const float *g = guide[k];
	float v = 1 - u;
	*x = v * v * g[0] + 2 * v * u * g[2] + u * u * g[4];
	*y = v * v * g[1] + 2 * v * u * g[3] + u * u * g[5];
	*tx = 2 * v * (g[2] - g[0]) + 2 * u * (g[4] - g[2]);
	*ty = 2 * v * (g[3] - g[1]) + 2 * u * (g[5] - g[3]);
}

// the point at a part t of the guide's length, and the angle of its tangent
static void guidePoint(float t, float *x, float *y, float *angle)
{
	if (!guideLen[4 * GUIDE_STEPS]) {
		float px = guide[0][0], py = guide[0][1], tx, ty;
		for (int i = 1; i <= 4 * GUIDE_STEPS; i++) {
			float qx, qy;
			curve((i - 1) / GUIDE_STEPS, (float)((i - 1) % GUIDE_STEPS + 1) / GUIDE_STEPS, &qx, &qy, &tx, &ty);
			guideLen[i] = guideLen[i - 1] + sqrtf((qx - px) * (qx - px) + (qy - py) * (qy - py));
			px = qx;
			py = qy;
		}
	}
	float d = t * guideLen[4 * GUIDE_STEPS];
	int i = 1;
	while (i < 4 * GUIDE_STEPS && guideLen[i] < d)
		i++;
	float part = (d - guideLen[i - 1]) / (guideLen[i] - guideLen[i - 1]);
	float tx, ty;
	curve((i - 1) / GUIDE_STEPS, ((i - 1) % GUIDE_STEPS + fminf(fmaxf(part, 0), 1)) / GUIDE_STEPS, x, y, &tx, &ty);
	*angle = atan2f(ty, tx) / DEG;
}

// classic easing: -1 speeds up (t squared), 1 slows down
static float ease(float t, float e)
{
	return t + e * t * (1 - t);
}

// the castle's and the meteor's tween: down 155, eased out, then 155 more, eased in
static float bgY(void)
{
	if (frame < METEOR_AT)
		return 0;
	if (frame < 212)
		return 155 * ease((frame - METEOR_AT) / 53.0f, 1);
	if (frame < 265)
		return 155 + 155 * ease((frame - 212) / 53.0f, -1);
	return 310;
}

// the Far BG pillars' shape
static float farY(void)
{
	int f = frame - METEOR_AT;
	if (f <= 0)
		return 0;
	if (f < 53)
		return 0.1f + 108.05f * ease((f - 1) / 52.0f, 1);
	if (f < 104)
		return 108.15f + 111.85f * ease((f - 53) / 51.0f, -1);
	return 220;
}

bool c13bgPillars(bool on)
{
	if (on && !farSheet)
		farSheet = C2D_SpriteSheetLoad("romfs:/gfx/c13far.t3x");
	else if (!on && farSheet) {
		C2D_SpriteSheetFree(farSheet);
		farSheet = NULL;
	}
	return !on || farSheet;
}

bool c13bgStart(void)
{
	if (!sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/c13bg.t3x");
	frame = sheet ? 1 : 0;
	volume = 0;
	return sheet;
}

void c13bgStop(void)
{
	if (frame >= METEOR_AT)
		sfxLoop(SFX_VOLCANO, false);
	frame = 0;
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
}

bool c13bgPlaying(void)
{
	return frame > 0;
}

bool c13bgUpdate(const Mario *m)
{
	if (!frame)
		return false;
	fludd = m->fludd != FLUDD_NONE;
	if (frame < METEOR_AT)
		sfxPrefetch(SFX_VOLCANO, LOAD_SOON);
	if (frame == METEOR_AT) {
		sfxLoop(SFX_VOLCANO, true);
		volume = 0;
	}
	if (frame >= METEOR_AT) {
		volume = frame >= 260 ? volume - 5 : volume + 1;
		volume = volume < 0 ? 0 : volume > 75 ? 75 : volume;
		sfxLoopVolume(volume / 100.0f);
	}
	if (++frame >= END)
		return true;
	return false;
}

float c13bgRoomAlpha(void)
{
	if (frame <= FADE_AT)
		return 1;
	return fmaxf(1 - (frame - FADE_AT) * 0.05f, 0);
}

float c13bgTilesY(int bg)
{
	return frame && bg == BG_BACK ? bgY() : 0;
}

// a picture placed by (x, y), turned by angle (degrees) and scaled by (sx, sy)
static void draw(int idx, float x, float y, float angle, float sx, float sy)
{
	const SpriteFrame *f = &c13bg_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->image);
	C3D_Mtx saved;
	C2D_ViewSave(&saved);
	C2D_ViewTranslate(x, y);
	C2D_ViewRotate(angle * DEG);
	C2D_ViewScale(sx, sy);
	C2D_DrawImageAt(img, f->x, f->y, 0.5f, NULL, 1, 1);
	C2D_ViewRestore(&saved);
}

void c13bgDraw(int bg, bool over, float ox, float oy)
{
	if (bg == BG_FAR && over && farSheet) {
		// the pillars, in front of the sky
		float y = oy + farY();
		for (int i = 0; i < C13BG_PILLARS_FRAMES; i++) {
			const SpriteFrame *f = &c13far_frames[c13bg_anim_pillars[i]];
			C2D_DrawImageAt(C2D_SpriteSheetGetImage(farSheet, f->image), floorf(ox + f->x), floorf(y + f->y), 0.5f, NULL, 1, 1);
		}
		return;
	}
	if (!frame || !sheet || bg != BG_BACK)
		return;
	if (!over && frame >= METEOR_AT) {
		// "C-13 Meteor (Graphic)" (its own frame: C-13 BG's minus 159) at
		// (-21.85, -430.7) and down with the castle; its "Meteor Clip" turns half
		// a turn and grows from 0.892 to 1 in 146 frames
		float mx = ox - 21.85f, my = oy - 430.7f + bgY();
		float t = fminf((frame - METEOR_AT) / 146.0f, 1);
		draw(c13bg_anim_meteor_lines[0], mx, my, 0, 1, 1);
		float s = 0.892f + 0.108f * t;
		draw(c13bg_anim_meteor[0], mx + 111.95f - 2.95f * t, my - 2 + 3.5f * t, 180 * t, s, s);
	}
	if (over && frame <= 152) {
		// Mario on the guide: his angle to the path goes from -85.1 to -88
		// degrees, flipped (a = 0.129, b = c = 0.483, d = -0.129 at the start)
		float t = ease((frame - 1) / 151.0f, -1), x, y, a;
		guidePoint(t, &x, &y, &a);
		float s = (0.5f + (0.105f - 0.5f) * t) / 0.5f; // the pictures are half size
		const short *anim = fludd ? c13bg_anim_spin_hover : c13bg_anim_spin_none;
		draw(anim[(frame - 1) % C13BG_SPIN_NONE_FRAMES], ox + x, oy + y, a - 85.1f - 2.9f * t, s, -s);
	}
}
