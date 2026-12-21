// LDCODE=<file>: the bench starts in the Level Designer level of that code
#include <stdio.h>
#include <stdlib.h>
#include "bench.h"
#include "ldlevel.h"
bool benchStart(const char **id, float *x, float *y, int *facing)
{
	const char *path = getenv("LDCODE");
	if (!path)
		return false;
	FILE *f = fopen(path, "rb");
	static char code[LD_MAX_CODE + 2];
	size_t n = f ? fread(code, 1, sizeof code, f) : 0;
	if (f)
		fclose(f);
	LdError e = ldOpen(code, n);
	if (e != LD_OK || !ldStart(id, x, y, facing)) {
		printf("level refused: %s\n", ldErrorText(e));
		exit(3);
	}
	return true;
}
