// The Level Designer alone: ./ed < orders. LDCODE: a level's file (else a new one),
// COINS: the Star Coins found (0); LNG: the language (1: French...). SD card: ./sdmc:; KBD: what the keyboard gives.
//   t x y [n]   the stylus at (x, y) for n frames (1); touches that follow drag
//   u           the stylus off the screen
//   k KEYS [n]  keys down on the first frame, held for n: A B X Y L R S(tart) s(elect) l r u d (D-pad)
//   p x y [n]   the Circle Pad for n frames
//   # top.ppm [bottom.ppm]
//   z seed n    n random orders
//   c           the code's length, and whether it can be read back
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bench.h"
#include "game.h"
#include "lang.h"
#include "ldcode.h"
#include "ldedit.h"
#include "ldeditor.h"
#include "shot.h"

static int closed;

static bool open(void)
{
	const char *path = getenv("LDCODE");
	char *s = NULL;
	size_t n = 0;
	if (path) {
		FILE *f = fopen(path, "rb");
		s = calloc(1, 4 << 20);
		n = f ? fread(s, 1, 4 << 20, f) : 0;
		while (n && (unsigned char)s[n - 1] <= ' ')
			n--;
	}
	bool ok = ldeditorOpen(-1, s, n, getenv("COINS") ? atoi(getenv("COINS")) : 0);
	free(s);
	return ok;
}

static void check(bool say)
{
	size_t n = 0;
	char *s = ldeditorCode(&n);
	LdLevel l;
	LdError e = s ? ldParse(s, n, &l) : LD_ERR_MEMORY;
	if (say || e)
		printf("code: %zu bytes, %s\n", n, e ? ldErrorText(e) : "ok");
	if (e)
		abort();
	if (say && n < 6000)
		puts(s);
	ldFree(&l);
	free(s);
}

static void frame(const EditorInput *in, bool draw)
{
	EditorResult r = ldeditorUpdate(in);
	if (r == LDE_PLAY) {
		check(false);
		ldeditorSleep();
		if (!ldeditorWake())
			abort();
		ldeditorSay("Game over...");
	} else if (r != LDE_STAY) {
		printf("%s, slot %d\n", r == LDE_LEAVE ? "left" : "share", ldeditorSlot());
		closed++;
		ldeditorClose();
		if (!open())
			abort();
	}
	if (draw) {
		shotBegin(400, 240, 0);
		ldeditorDrawTop();
		shotEnd("/dev/null");
		shotBegin(320, 240, 0);
		ldeditorDrawBottom();
		shotEnd("/dev/null");
	}
}

static void randomOrders(unsigned seed, int n)
{
	srand(seed);
	EditorInput in = { 0 };
	for (int i = 0; i < n; i++) {
		in.down = 0;
		int k = rand() % 100;
		if (k < 30) {
			in.touching = !in.touching;
			in.touchX = rand() % 320;
			in.touchY = rand() % 240;
		} else if (k < 60) {
			in.touchX += rand() % 41 - 20;
			in.touchY += rand() % 41 - 20;
		} else if (k < 64) {
			static const u32 keys[] = { KEY_B, KEY_X, KEY_Y, KEY_L, KEY_R, KEY_START, KEY_SELECT };
			in.down = keys[rand() % 7];
		} else if (k < 68) {
			static const u32 keys[] = { 0, 0, KEY_DLEFT, KEY_DRIGHT, KEY_DUP, KEY_DDOWN };
			in.held = keys[rand() % 6];
			in.padX = rand() % 4 ? 0 : rand() % 321 - 160;
			in.padY = rand() % 4 ? 0 : rand() % 321 - 160;
		} else if (k < 70) {
			static char kbd[32];
			static const char *const texts[] = { "12", "-5.5", "1e30", "nan", "", "a,b|c~d", "h\xC3\xA9llo <br>", "99999999" };
			snprintf(kbd, sizeof kbd, "%s", texts[rand() % 8]);
			setenv("KBD", kbd, 1);
		}
		frame(&in, i % 50 == 0);
		if (i % 500 == 0)
			check(false);
	}
	in = (EditorInput){ 0 };
	frame(&in, false);
	check(false);
}

int main(void)
{
	char line[512];
	gameInit();
	gameLang = getenv("LNG") ? atoi(getenv("LNG")) : 0;
	if (!open()) {
		puts("not opened");
		return 1;
	}
	EditorInput none = { 0 };
	frame(&none, false);
	while (fgets(line, sizeof line, stdin)) {
		EditorInput in = { 0 };
		int x = 0, y = 0, n = 1;
		char a[256] = "", b[256] = "";
		switch (*line) {
		case 't':
			sscanf(line + 1, "%d %d %d", &x, &y, &n);
			in = (EditorInput){ .touching = true, .touchX = x, .touchY = y };
			break;
		case 'u':
			break;
		case 'p':
			sscanf(line + 1, "%d %d %d", &in.padX, &in.padY, &n);
			break;
		case 'k':
			sscanf(line + 1, "%200s %d", a, &n);
			for (char *c = a; *c; c++)
				in.down |= *c == 'A' ? KEY_A : *c == 'B' ? KEY_B : *c == 'X' ? KEY_X : *c == 'Y' ? KEY_Y : *c == 'L' ? KEY_L : *c == 'R' ? KEY_R :
				           *c == 'S' ? KEY_START : *c == 's' ? KEY_SELECT : *c == 'l' ? KEY_DLEFT : *c == 'r' ? KEY_DRIGHT :
				           *c == 'u' ? KEY_DUP : *c == 'd' ? KEY_DDOWN : 0;
			in.held = in.down;
			break;
		case '#':
			sscanf(line + 1, "%250s %250s", a, b);
			for (int i = 0; i < 40; i++) { // the backgrounds come a few tiles a frame
				shotBegin(400, 240, 0);
				ldeditorDrawTop();
				shotEnd(a);
			}
			if (*b) {
				shotBegin(320, 240, 0);
				ldeditorDrawBottom();
				shotEnd(b);
			}
			continue;
		case 'z':
			sscanf(line + 1, "%d %d", &x, &n);
			randomOrders(x, n);
			continue;
		case 'c':
			check(true);
			continue;
		default:
			continue;
		}
		while (n--) {
			frame(&in, false);
			in.down = 0;
		}
	}
	ldeditorClose();
	return 0;
}
