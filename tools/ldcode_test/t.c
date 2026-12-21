#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ldcode.h"
int main(void) {
	static char code[1 << 22], vals[1 << 23];
	if (!fgets(code, sizeof code, stdin) || !fgets(vals, sizeof vals, stdin)) return 2;
	code[strcspn(code, "\n")] = 0;
	LdLevel l; LdError e = ldParse(code, strlen(code), &l);
	if (e) { printf("ERR %s\n", ldErrorText(e)); return 1; }
	char *p = vals; for (int i = 0; i < l.w * l.h; i++) { int v = strtol(p, &p, 10); if (l.tiles[i] != v) { printf("tile %d: %d != %d\n", i, l.tiles[i], v); return 1; } }
	char *w = ldWrite(&l);
	if (strcmp(w, code)) { printf("roundtrip differs\n%s\n%s\n", code, w); return 1; }
	printf("ok %dx%d items %d first %s name '%s' music %d\n", l.w, l.h, l.itemCount, ldField(&l, &l.items[0], 5), l.name, l.music);
	free(w); ldFree(&l); return 0;
}
