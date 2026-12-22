// The editor's core, tested on a PC with ASan and UBSan: changes at random, undone
// and redone, each code read back.   run.sh [rounds]
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ldedit.h"
#include "ldtest.h"

static char *code(void)
{
	size_t n;
	char *s = ldeCode(&n);
	assert(s && n == strlen(s));
	return s;
}

static void same(const char *want)
{
	char *s = code();
	if (strcmp(s, want)) {
		printf("was:\n%.300s\nis:\n%.300s\n", want, s);
		abort();
	}
	free(s);
}

static int any(void) { return ldeLevel()->itemCount ? rand() % ldeLevel()->itemCount : -1; }

static void oneChange(void)
{
	static const char *const values[] = { "0", "1", "-45.5", "Right", "none", "", "Hello%21", "12345678901234567890" };
	const LdeLevel *l = ldeLevel();
	int w = l->w, h = l->h;
	switch (rand() % 14) {
	case 0: case 1: case 2: case 3:
		ldeTileLine(rand() % (w + 4) - 2, rand() % (h + 4) - 2, rand() % (w + 4) - 2, rand() % (h + 4) - 2,
		            rand() % 3 ? 100 + rand() % 660 : LD_EMPTY_TILE);
		break;
	case 4: case 5: case 6:
		ldeAdd(rand() % 5 ? 1 + rand() % 145 : 43, rand() % (w * 32), rand() % (h * 32));
		break;
	case 7: ldeMove(any(), rand() % 40000, rand() % 2000 - 1000); break;
	case 8: ldeDelete(any()); break;
	case 9: ldeSet(any(), 3 + rand() % 18, values[rand() % 8]); break;
	case 10: ldeResize(rand() % 7 - 3, rand() % 7 - 3, rand() % 7 - 3, rand() % 7 - 3); break;
	case 11: ldeMusic(rand() % 19); break;
	case 12: ldeBackground(rand() % 16); break;
	case 13: ldeName(rand() % 2 ? "Été ~|, 100 %" : "Level"); break;
	}
}

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	int rounds = argc > 1 ? atoi(argv[1]) : 300;
	// the original's new level, as GetCode() writes it
	assert(ldeNew());
	char *s = code();
	printf("%.60s ... %s\n", s, strrchr(s, '|') ? "" : strchr(s, '~') + strcspn(strchr(s, '~') + 1, "~") + 1);
	free(s);
	// a level read and written back is the same level
	for (int i = 0; i < LD_TESTS; i++) {
		assert(ldeLoad(ldTests[i].code, strlen(ldTests[i].code)) == LD_OK);
		LdLevel l; // as ldWrite() has it: the test levels' last repeat is written another way
		ldParse(ldTests[i].code, strlen(ldTests[i].code), &l);
		s = ldWrite(&l);
		same(s);
		free(s);
		ldFree(&l);
	}
	// rules of the designer
	assert(ldeNew());
	assert(ldeAdd(1, 100, 200) == 0 && ldeLevel()->itemCount == 1 && ldeLevel()->items[0].x == 100);
	assert(!ldeDelete(0));
	assert(ldeAdd(43, 300, 0) == -1 && ldeAdd(43, 810, 0) == 1 && ldeLevel()->items[1].x == 800 && ldeAdd(43, 900, 0) == -1);
	assert(!ldeSet(0, 5, "a,b") && !ldeSet(0, 5, "a|b") && !ldeSet(0, 5, "a~b") && !ldeSet(0, 5, "a b"));
	int door = ldeAdd(39, 320, 640);
	char v[32];
	assert(ldeResize(2, 1, 0, 0) && ldeLevel()->items[door].x == 384);
	ldeGet(door, 3, v, sizeof v);
	assert(!strcmp(v, "384"));
	ldeGet(door, 4, v, sizeof v);
	assert(!strcmp(v, "672"));
	assert(!ldeResize(-LD_MAX_W, 0, 0, 0) && !ldeResize(960, 0, 0, 0));

	for (int r = 0; r < rounds; r++) {
		srand(r);
		if (r % 3)
			assert(ldeLoad(ldTests[r % LD_TESTS].code, strlen(ldTests[r % LD_TESTS].code)) == LD_OK);
		else
			assert(ldeNew());
		char *was[400];
		int n = 0;
		was[n++] = code();
		for (int k = 0; k < 95; k++) { // under the 100 steps kept
			char *before = was[n - 1];
			for (int c = 1 + rand() % 3; c; c--)
				oneChange();
			ldeStep();
			char *now = code();
			LdLevel l;
			assert(ldParse(now, strlen(now), &l) == LD_OK);
			char *again = ldWrite(&l);
			assert(again && !strcmp(again, now));
			free(again);
			ldFree(&l);
			if (strcmp(now, before))
				was[n++] = now;
			else
				free(now);
			// back and forth
			if (rand() % 6 == 0) {
				char *here = code();
				int back = 0, want = rand() % 5;
				while (back < want && ldeUndo())
					back++;
				if (rand() % 2) {
					for (; back; back--)
						assert(ldeRedo());
					same(here);
				} else { // something else instead of what was undone
					char *there = code();
					while (n > 1 && strcmp(was[n - 1], there))
						free(was[--n]);
					free(there);
				}
				free(here);
			}
		}
		// all the way back, each code met again in order
		int at = n - 1;
		do {
			char *c = code();
			while (at > 0 && strcmp(was[at], c))
				at--;
			free(c);
		} while (ldeUndo());
		if (at != 0)
			printf("seed %d: only back to %d\n", r, at);
		while (n)
			free(was[--n]);
		ldeClose();
	}
	// the longest undo, and big levels
	ldeNew();
	ldeResize(400, 400, 300, 300);
	for (int i = 0; i < 1000; i++) {
		ldeTileLine(rand() % 700, rand() % 700, rand() % 700, rand() % 700, 101 + rand() % 40);
		if (i % 50 == 0)
			ldeResize(1, 0, -1, 0);
		ldeStep();
	}
	int u = 0;
	while (ldeUndo())
		u++;
	while (ldeRedo())
		;
	printf("%d steps back in a big level\n", u);
	ldeClose();
	puts("ok");
	return 0;
}
