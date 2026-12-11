// The Shine Sprite Orb of room C-4 ("C-S Shine Orb" in its BackGFX, "C-S Star"
// and "C-S Front Shine" in its FrontGFX), the dark masks over it and over
// C-4H before the first Shine, and that Shine flying from Mario's hands into
// the orb (the "returnstar" frames of "Mario Talk").
//
// Before _root.Star[39], the orb and its Shine are at _alpha 0 and
// "C-4DarkMask" darkens the room. From Mario Talk's frame 96 they fade in by
// 5 a tick (the front shine by 25/20) while the mask fades out by 5.

#include <math.h>
#include <string.h>
#include <citro2d.h>
#include "orb.h"
#include "camera.h"
#include "game.h"
#include "objects.h"
#include "object_sprites.h"

#define DEG (180 / (float)M_PI)
#define MASK_COLOR(a) C2D_Color32(0, 0, 0, (u8)(0.4f * 255 * (a) / 100))

enum { NONE, C4, C4H };
static int where;
static int originX, originY;
static float backAlpha, starAlpha, frontAlpha, maskAlpha;
static float rotB, rotC, frontC, frontD;

// "C-S Shine Orb" at (-682.8, -462.9) in C-4's BackGFX; its lights: "a"
// (scale 1.249) and "b" (1.874, turned 45°) in Small Shine, "b" (1.499, 45°)
// and "c" (2.108, 90°) in Back Shine. Code: b._rotation -= 3 (both "b"
// turn here), c._rotation += 1.1.
#define ORB_X -682.8f
#define ORB_Y -462.9f
// "C-S Star" (st) at (-682, -467.05), "C-S Front Shine" (s) at (-683, -461):
// lights "c" (2.248, 90°) and "d" (1.581, 135°): c += 0.8, d -= 0.8
#define STAR_X -682.0f
#define STAR_Y -467.05f
#define FRONT_X -683.0f
#define FRONT_Y -461.0f

void orbInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	where = !strcmp(room->id, "C-4") ? C4 : !strcmp(room->id, "C-4H") ? C4H : NONE;
	rotB = rotC = frontC = frontD = 0;
	// "C-4 Front GFX", frame 2
	if (game.castleStar) {
		backAlpha = starAlpha = 100;
		frontAlpha = game.shines * 75 / 64.0f + 25;
		maskAlpha = 0;
	} else {
		backAlpha = starAlpha = frontAlpha = 0;
		maskAlpha = 100;
	}
}

// Mario Talk's frames 96 to 115 (onEnterFrame), then frame 122
void orbUpdate(const Mario *m)
{
	if (where == NONE)
		return;
	rotB -= 3;
	rotC += 1.1f;
	frontC += 0.8f;
	frontD -= 0.8f;
	if (where != C4)
		return;
	bool talking = m->shownAction == ACT_TALK;
	int f = m->clipFrame;
	if (talking && f >= 96 && f < 116) {
		starAlpha += 5;
		backAlpha += 5;
		frontAlpha += 25 / 20.0f;
	} else if (talking && f == 122) {
		frontAlpha = game.shines * 75 / 64.0f + 25;
		starAlpha = backAlpha = 100;
	}
	// "C-4DarkMask": _alpha -= 5 once Star[39] is true, then it's hidden
	if (game.castleStar && maskAlpha > 0)
		maskAlpha -= 5;
}

static void light(float x, float y, float scale, float angle, float alpha)
{
	if (alpha <= 0)
		return;
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha / 100);
	objectsDrawSpriteEx(obj_anim_light[0], x, y, scale, scale, angle, alpha < 100 ? &tint : NULL);
}

static void sprite(int idx, float x, float y, float scale, float angle, float alpha)
{
	if (alpha <= 0)
		return;
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, fminf(alpha, 100) / 100);
	objectsDrawSpriteEx(idx, x, y, scale, scale, angle, alpha < 100 ? &tint : NULL);
}

void orbDrawBack(float camX, float camY)
{
	if (where != C4)
		return;
	float x = ORB_X + originX - camX, y = ORB_Y + originY - camY;
	if (viewOutside(x, y, 200, 200, 200, 200))
		return;
	float a = fminf(backAlpha, 100);
	// Back Shine (b, c), the orb, Small Shine (a, b): from the bottom layer up
	light(x, y, 1.4988f, 45 + rotB, a);
	light(x, y, 2.1077f, 90 + rotC, a);
	sprite(obj_anim_orb[0], x, y, 1, 0, a);
	light(x, y, 1.249f, 0, a);
	light(x, y, 1.8735f, 45 + rotB, a);
}

// the Shine in "returnstar": Mario Talk is placed 19.02 above Mario's feet
static void drawFlying(const Mario *m, float camX, float camY)
{
	if (m->shownAction != ACT_TALK)
		return;
	int f = m->clipFrame;
	float bx = m->x + originX - camX, by = m->y - 19.02f + originY - camY;
	// "Cinema 2 Scene 5 Mario Shine Sprite Fade": from his hands to the orb,
	// one turn clockwise (68-92), then it fades out (96-116)
	if (f >= 68 && f < 116) {
		float t = f < 92 ? (f - 68) / 24.0f : 1;
		float alpha = f < 96 ? 100 : 100 * (1 - (f - 96) / 20.0f);
		sprite(obj_anim_shine_fly[0], bx + 3 + (165 - 3) * t, by - 12 + (-61 + 12) * t, 1, 360 * (f < 92 ? t : 0), alpha);
	}
	// its light, turned -45°, the same way; then to -30° and one more turn, fading out (96-109)
	if (f >= 68 && f < 110) {
		float x, y, angle, alpha = 100;
		if (f < 92) {
			float t = (f - 68) / 24.0f;
			x = 4.35f + (165 - 4.35f) * t;
			y = -17.65f + (-61 + 17.65f) * t;
			angle = -45 + 360 * t;
		} else if (f < 96) {
			x = 165, y = -61;
			angle = -45 + 15 * (f - 92) / 4.0f;
		} else {
			float t = (f - 96) / 13.0f;
			t = t + t * (1 - t); // slowing down
			x = 165, y = -61;
			angle = -30 + (360 - 15) * t;
			alpha = 100 * (1 - t);
		}
		light(bx + x, by + y, 1, angle, alpha);
	}
}

void orbDrawFront(const Mario *m, float camX, float camY)
{
	if (where == C4H) {
		// "C-4HDarkMask" (frame 2) at (13.35, -111.5), until Star[39]
		if (game.castleStar)
			return;
		float x = 13.35f + originX - camX, y = -111.5f + originY - camY;
		u32 c = MASK_COLOR(100);
		C2D_DrawTriangle(x + 465.5f, y - 622.45f, c, x + 465.5f, y + 144.45f, c, x - 700.4f, y + 160.45f, c, 0.5f);
		C2D_DrawTriangle(x + 465.5f, y - 622.45f, c, x - 700.4f, y + 160.45f, c, x - 715.4f, y - 622.45f, c, 0.5f);
		return;
	}
	if (where != C4)
		return;
	drawFlying(m, camX, camY);
	float x = STAR_X + originX - camX, y = STAR_Y + originY - camY;
	// "C-S Star": _xscale = TotalStars / 2 + 68
	sprite(obj_anim_orb_star[0], x, y, (game.shines / 2.0f + 68) / 100, 0, starAlpha);
	// "C-4DarkMask": a black box at 40% over the orb's side of the room
	if (maskAlpha > 0) {
		float mx = originX - camX, my = originY - camY;
		C2D_DrawRectSolid(mx - 1019.05f, my - 727.95f, 0.5f, 649.95f, 467.95f, MASK_COLOR(maskAlpha));
	}
	// "C-S Front Shine": _xscale = TotalStars * 100 / 64
	float s = game.shines / 64.0f, a = fminf(frontAlpha, 100);
	if (s > 0) {
		float fx = FRONT_X + originX - camX, fy = FRONT_Y + originY - camY;
		light(fx + 0.1f * s, fy, 2.2483f * s, 90 + frontC, a);
		light(fx + 0.1f * s, fy, 1.5808f * s, 135 + frontD, a);
	}
}
