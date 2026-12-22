// The menus alone: ./men < keys: a tick a line (R L J=A B U D l r, "" nothing),
// "*n keys" n ticks, "#file.ppm" draws. It starts on Extras (START=levels: on the
// levels). SD card: ./sdmc: ; KBD: what the keyboard gives; CAM: a file of QR
// codes' bytes (2 bytes of length, then them), one every ten ticks.
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bench.h"
#include "game.h"
#include "ldcam.h"
#include "ldmenu.h"
#include "menu.h"
#include "pause.h"
#include "shot.h"

static FILE *cam;
static int camTick;

bool ldcamOpen(void)
{
	cam = getenv("CAM") ? fopen(getenv("CAM"), "rb") : NULL;
	return cam != NULL;
}
void ldcamClose(void)
{
	if (cam)
		fclose(cam);
	cam = NULL;
}
size_t ldcamTake(uint8_t *out, size_t size)
{
	unsigned char l[2];
	if (++camTick % 10 || fread(l, 1, 2, cam) != 2)
		return 0;
	size_t n = l[0] | l[1] << 8;
	return n <= size ? fread(out, 1, n, cam) : 0;
}
void ldcamDraw(float x, float y)
{
	C2D_DrawRectSolid(x, y, 0.5f, 320, 240, C2D_Color32(90, 110, 90, 255));
}

int main(void)
{
	char line[256];
	gameInit();
	debugEnabled = getenv("DEBUG") != NULL;
	bool levels = getenv("START") && !strcmp(getenv("START"), "levels");
	if (!(levels ? menuOpenLevels("") : menuOpen(true)))
		puts("not opened");
	while (fgets(line, sizeof line, stdin)) {
		line[strcspn(line, "\n")] = 0;
		if (*line == '#') {
			shotBegin(400, 240, 0);
			menuDraw();
			shotEnd(line + 1);
			continue;
		}
		int n = 1;
		char *k = line;
		if (*line == '*')
			n = strtol(line + 1, &k, 10);
		u32 d = 0;
		for (; *k; k++)
			d |= *k == 'R' ? KEY_RIGHT : *k == 'L' ? KEY_LEFT : *k == 'U' ? KEY_UP : *k == 'D' ? KEY_DOWN : *k == 'J' ? KEY_A :
			     *k == 'B' ? KEY_B : *k == 'l' ? KEY_L : *k == 'r' ? KEY_R : 0;
		while (n--) {
			int r = menuUpdate(d);
			if (r != -2) {
				size_t len = 0;
				const char *c = ldmenuCode(&len);
				printf("result %d, level of %zu bytes: %.12s\n", r, r == MENU_LEVEL ? len : 0, r == MENU_LEVEL ? c : "");
				if (r == MENU_EDIT)
					printf("edit %d, %d Star Coins\n", ldmenuSlot(), menuStarCoins());
				if (r >= MENU_LEVEL) {
					menuClose();
					menuOpenLevels("Level complete!");
				}
			}
		}
	}
	menuClose();
	return 0;
}
