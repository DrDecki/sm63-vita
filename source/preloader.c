// The preloader of the original: " Menu/Preloader Mario Running" on the root's
// frame 0, played from its scripts (the pictures and the timelines of Mario, the
// blocks and the picked coins: tools/export_preloader.py).
//
// The root's frame 0 sets block1..3 = false, block3count = 0, TotalCoins = 0 and
// works out percentloaded every frame (the bytes loaded): 100 here. The preloader
// then, every 2 frames, attaches a "PreloaderCoin" at (500, 210) until 87 are out;
// each goes left 3 a frame (back to 500 past -20) and is picked once it is within
// 5 of Mario (and left of 450), unless Mario is at the top of a jump. Mario runs
// right 4 a frame (back to -50 past 500) and jumps under the blocks at 25, 50 and 75
// coins (one coin each); from 90 he stops under the third and bumps it 10 more
// times: 87 + 3 + 10 = 100, and at 100 the preloader plays on to frame 48, whose
// _root.play() goes to the disclaimer (the root's frames 1-4: black).

#include <citro2d.h>
#include <math.h>
#include <string.h>
#include "preloader.h"
#include "preloader_gfx.h"
#include "anim.h"
#include "sfx.h"

#define COINS_MAX 100
#define LAST_FRAME 48
#define LAYERS_SWAP 18 // Layer 1 (Mario, the texts) and the blocks end, "Done Loading"
#define ROOT_BLACK 4   // the root's frames 1-4

typedef struct {
	float x;
	int frame;   // its timeline: 0 (stopped, moving) then 1-7 once picked
	int born;    // the tick it was attached (its coin's spin)
	bool on, picked;
} PreCoinState;

static C2D_SpriteSheet sheet;
static int tick;
static int percent, lastcoin, totalCoins, block3count;
static bool block1, block2, block3, loadedPlay;
static int tl;           // the preloader's own frame (stopped on 0 until the coins are in)
static int rootBlack;    // ticks of the root's frames 1-4, -1: not there yet
static float marioX;
static int marioFrame;   // " Menu/Preloader Mario Running Animation", 0-based
static bool marioPlaying;
static int blockFrame[3];
static bool blockPlaying[3], blockDone[3];
static int blockBorn[3]; // the tick its coin came out
static PreCoinState coins[COINS_MAX];
static float skipAlpha, skipScale, skipAl, skipSc;
static int skipTimer;

bool preloaderOpen(void)
{
	sheet = C2D_SpriteSheetLoad("romfs:/gfx/preloader.t3x");
	tick = 0;
	percent = lastcoin = totalCoins = block3count = 0;
	block1 = block2 = block3 = loadedPlay = false;
	tl = 0;
	rootBlack = -1;
	marioX = PRE_MARIO_X;
	marioFrame = 0;
	marioPlaying = true;
	for (int i = 0; i < 3; i++) {
		blockFrame[i] = 0;
		blockPlaying[i] = blockDone[i] = false;
		blockBorn[i] = 0;
	}
	memset(coins, 0, sizeof(coins));
	// "Skip Button (preloader)": al = 0, _alpha = 0, timer = 32
	skipAlpha = skipAl = 0;
	skipScale = skipSc = 100;
	skipTimer = 32;
	return sheet != NULL;
}

void preloaderClose(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
}

bool preloaderCanSkip(void)
{
	return rootBlack < 0 && skipAl > 0;
}

// Mario's gotoAndPlay("jump")
static void marioJump(void)
{
	marioFrame = 17;
	marioPlaying = true;
}

// block.gotoAndPlay(2)
static void blockBump(int b)
{
	blockFrame[b] = 1;
	blockPlaying[b] = true;
}

// _root.play(): the root's frames 1 to 4, then the disclaimer
static void rootPlay(void)
{
	if (rootBlack < 0)
		rootBlack = 0;
}

static void playheads(void)
{
	// Mario: frame 16 and 30 go back to 1, "end" (31) stops
	if (marioPlaying) {
		marioFrame++;
		if (marioFrame == 16 || marioFrame == 30)
			marioFrame = 0;
		if (marioFrame >= 31) {
			marioFrame = 31;
			marioPlaying = false;
		}
	}
	for (int b = 0; b < 3; b++) {
		if (!blockPlaying[b])
			continue;
		blockFrame[b]++;
		if (blockFrame[b] == 9) {
			// _root.TotalCoins += 1, "Coin WAV"
			totalCoins++;
			blockBorn[b] = tick;
			sfxPlay(SFX_COIN);
		} else if (blockFrame[b] == 14) {
			// if (block == true) gotoAndStop("end") else gotoAndStop(1)
			blockFrame[b] = blockDone[b] ? 15 : 0;
			blockPlaying[b] = false;
		}
	}
	for (int i = 0; i < COINS_MAX; i++) {
		if (!coins[i].on || !coins[i].picked)
			continue;
		coins[i].frame++;
		if (coins[i].frame == 1)
			sfxPlay(SFX_COIN_SMALL);
		if (coins[i].frame >= 7)
			coins[i].on = false; // this.removeMovieClip(this)
	}
	if (loadedPlay && tl < LAST_FRAME) {
		tl++;
		if (tl == LAST_FRAME)
			rootPlay();
	}
}

bool preloaderUpdate(u32 down)
{
	tick++;
	if (rootBlack >= 0)
		return ++rootBlack < ROOT_BLACK;
	playheads();
	if (rootBlack >= 0)
		return true;

	// the preloader's onEnterFrame (percentloaded = 100)
	if (!loadedPlay) {
		lastcoin++;
		if (percent < 100 && percent < 87 && lastcoin >= 2) {
			lastcoin = 0;
			percent++;
			for (int i = 0; i < COINS_MAX; i++)
				if (!coins[i].on) {
					coins[i] = (PreCoinState){ 500, 0, tick, true, false };
					break;
				}
		}
		if (totalCoins >= 100)
			loadedPlay = true; // onEnterFrame = null; play()
	}

	// Mario's onClipEvent (enterFrame), while frames 0-17 have him
	if (tl < LAYERS_SWAP) {
		int cf = marioFrame + 1; // _currentframe
		if (marioX > 330 && marioX < 370 && totalCoins >= 90) {
			marioX += (350 - marioX) / 5;
		} else {
			marioX += 4;
			if (marioX > 500)
				marioX = -50;
		}
		if (totalCoins >= 25 && cf <= 15 && !block1 && marioX > 80 && marioX < 100) {
			block1 = true;
			blockBump(0);
			marioJump();
		}
		if (totalCoins >= 50 && marioFrame + 1 <= 15 && !block2 && marioX > 205 && marioX < 225) {
			block2 = true;
			blockPlaying[1] = true; // block2.play()
			marioJump();
		}
		if (totalCoins >= 75 && marioFrame + 1 <= 15 && !block3 && marioX > 330 && marioX < 350) {
			block3 = true;
			blockBump(2);
			marioJump();
		}
		if (block3 && totalCoins >= 90 && marioX > 330 && marioX < 370 && marioFrame + 1 <= 17) {
			marioFrame = 31; // gotoAndStop("end")
			marioPlaying = false;
		}
		cf = marioFrame + 1;
		if (totalCoins >= 90 && block3count < 10 && marioX > 330 && marioX < 370 && (cf <= 17 || cf >= 32)) {
			block3count++;
			blockBump(2);
			marioJump();
		}
		// the blocks' onClipEvent (enterFrame)
		blockDone[0] = blockDone[0] || block1;
		blockDone[1] = blockDone[1] || block2;
		blockDone[2] = blockDone[2] || block3count >= 10;
	}

	// the coins' onEnterFrame
	for (int i = 0; i < COINS_MAX; i++) {
		PreCoinState *c = &coins[i];
		if (!c->on || c->picked || c->born == tick)
			continue;
		c->x -= 3;
		if (c->x < -20)
			c->x = 500;
		if (c->x - marioX < 5 && c->x < 450 && (marioFrame + 1 <= 22 || marioFrame + 1 >= 26)) {
			totalCoins++;
			c->picked = true; // play(): its frame 1 plays "Coin (Small)"
		}
	}

	// the Skip button: shows (25 %) once its timer is out; clicked, _parent.Skip()
	if (--skipTimer <= 0) {
		skipAl = 25;
		skipSc = 100;
	}
	skipScale += (skipSc - skipScale) / 2;
	skipAlpha += (skipAl - skipAlpha) / 5;
	if (down & (KEY_A | KEY_START))
		rootPlay(); // Skip(): percentloaded >= 100, _root.play()
	return true;
}

// port: the original's preloader leaves its top right to the Newgrounds ad (not
// in the port), so "Loading Game" and the top line sit to the left: "Loading
// Game" and "Done Loading" are moved (shiftX, screen pixels) to the middle of the
// screen, and the top line is the red one of the bottom, across the screen
static float shiftX;

// a picture at a point of the preloader (stage units, from its place on the root)
static void draw(int img, float x, float y, float alpha, float scale)
{
	if (!sheet || img < 0 || alpha <= 0.002f)
		return;
	const PreImage *p = &pre_images[img];
	float sx = floorf(MENU_X(x + PRE_X - 225) + shiftX + 0.5f), sy = floorf(MENU_Y(y + PRE_Y - 150) + 0.5f);
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, img), sx + p->x * scale, sy + p->y * scale, 0.5f,
	                alpha < 0.999f ? &tint : NULL, scale, scale);
}

// the shift that puts a picture placed at the preloader's origin in the middle of the screen
static float centerShift(int img)
{
	const PreImage *p = &pre_images[img];
	return floorf(200 - (MENU_X(PRE_X - 225) + p->x + p->w / 2.0f));
}

static int goldPic(int since)
{
	return pre_gold[(since / 2) % 8];
}

void preloaderDraw(void)
{
	if (rootBlack >= 0) {
		C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, 255));
		return;
	}
	// the root's Layer 3: a white page
	C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(255, 255, 255, 255));
	if (tl < LAYERS_SWAP) {
		// Layer 1: the dashed lines, Mario, "Loading Game", the count, "=", the coin
		// port: the top line across the whole screen, as the bottom one
		draw(PRE_IMG_LINE_B, 0, (pre_images[PRE_IMG_LINE_A].y - pre_images[PRE_IMG_LINE_B].y) / MENU_K, 1, 1);
		draw(PRE_IMG_LINE_B, 0, 0, 1, 1);
		const PreFrame *m = &pre_mario[marioFrame];
		draw(m->img, marioX, PRE_MARIO_Y + m->y, 1, 1);
		shiftX = centerShift(PRE_IMG_LOADING);
		draw(PRE_IMG_LOADING, 0, 0, 1, 1);
		shiftX = 0; // the coin count stays at the left, as in the original
		char num[8];
		int n = totalCoins, len = 0;
		do {
			num[len++] = '0' + n % 10;
			n /= 10;
		} while (n && len < 7);
		float x = PRE_COUNT_X + 2;
		for (int i = len - 1; i >= 0; i--) {
			draw(PRE_IMG_DIGIT0 + num[i] - '0', x, PRE_COUNT_Y, 1, 1);
			x += pre_digit_adv[num[i] - '0'];
		}
		draw(PRE_IMG_EQUALS, 0, 0, 1, 1);
		draw(goldPic(tick), PRE_ICON_X, PRE_ICON_Y, 1, 1);
		shiftX = 0;
		// Layer 3: the blocks and the coins out of them
		for (int b = 0; b < 3; b++) {
			const PreBlock *pb = &pre_block[blockFrame[b]];
			draw(pb->img, pre_block_x[b], PRE_BLOCK_Y + pb->y, 1, 1);
			if (pb->coinAlpha > 0 || (blockFrame[b] >= 9 && blockFrame[b] < 14))
				draw(goldPic(tick - blockBorn[b]), pre_block_x[b] + 0.35f, PRE_BLOCK_Y + pb->coinY, pb->coinAlpha, 1);
		}
	} else {
		shiftX = centerShift(PRE_IMG_DONE);
		draw(PRE_IMG_DONE, 0, 0, 1, 1);
		shiftX = 0;
	}
	// Layer 2: the white flash (frames 10-28)
	if (pre_flash[tl] > 0)
		C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(255, 255, 255, (u8)(pre_flash[tl] * 255)));
	// Layer 5: the Skip button (under the bottom of the stage: kept on the screen)
	float sy = PRE_SKIP_Y;
	float bottom = (240 - 120) / MENU_K + 150 - PRE_Y; // the screen's bottom, in the preloader
	const PreImage *si = &pre_images[PRE_IMG_SKIP];
	float over = sy + (si->y + si->h) / MENU_K - bottom;
	if (over > 0)
		sy -= over;
	float sx = PRE_SKIP_X;
	float right = 200 / MENU_K + 225 - PRE_X;
	over = sx + (si->x + si->w) / MENU_K - right;
	if (over > 0)
		sx -= over;
	draw(PRE_IMG_SKIP, sx, sy, skipAlpha / 100, skipScale / 100);
	// the attached coins, over everything
	for (int i = 0; i < COINS_MAX; i++) {
		const PreCoinState *c = &coins[i];
		if (!c->on)
			continue;
		const PreCoin *pc = &pre_coin[c->frame];
		if (pc->alpha > 0)
			draw(goldPic(tick - c->born), c->x, 210 + pc->y, pc->alpha, 1);
		if (pc->sparkle >= 0)
			draw(pc->sparkle, c->x, 210, 1, 1);
	}
}
