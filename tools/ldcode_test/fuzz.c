#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "ldcode.h"
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
	LdLevel l;
	if (ldParse((const char *)d, n, &l) == LD_OK) {
		for (int i = 0; i < l.itemCount; i++) { ldFieldNum(&l, &l.items[i], 3); ldField(&l, &l.items[i], 40); }
		char *w = ldWrite(&l);
		if (w) { LdLevel m; if (ldParse(w, strlen(w), &m) == LD_OK) { if (m.w != l.w || m.h != l.h || memcmp(m.tiles, l.tiles, 2 * l.w * l.h) || m.itemCount != l.itemCount) abort(); ldFree(&m); } else abort(); free(w); }
		ldFree(&l);
	}
	return 0;
}
