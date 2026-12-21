// poor man's mutation fuzzer: random edits of the seed codes, run under ASan/UBSan
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n);
int main(int argc, char **argv) {
	static char seeds[8][1 << 16]; int ns = 0;
	for (int i = 2; i < argc && ns < 8; i++) { FILE *f = fopen(argv[i], "r"); if (f) { size_t k = fread(seeds[ns], 1, sizeof seeds[0] - 1, f); seeds[ns][k] = 0; ns++; fclose(f); } }
	long iters = atol(argv[1]); srand(1234);
	static char buf[1 << 18];
	const char alpha[] = "0123456789x~|,*%u-.:;ABCdef \n\x01\xff";
	for (long it = 0; it < iters; it++) {
		size_t n = strlen(seeds[it % ns]); memcpy(buf, seeds[it % ns], n);
		int edits = 1 + rand() % 8;
		for (int e = 0; e < edits; e++) {
			int op = rand() % 5; size_t p = n ? rand() % n : 0;
			if (op == 0 && n) buf[p] = alpha[rand() % (sizeof alpha - 1)];
			else if (op == 1 && n + 8 < sizeof buf) { memmove(buf + p + 1, buf + p, n - p); buf[p] = alpha[rand() % (sizeof alpha - 1)]; n++; }
			else if (op == 2 && n) { memmove(buf + p, buf + p + 1, n - p - 1); n--; }
			else if (op == 3 && n + 8 < sizeof buf) { const char *big[] = {"*9999999*", "*0*", "999x999", "*1500000*", "%u", "%", "~~"}; const char *s = big[rand() % 7]; size_t k = strlen(s); memmove(buf + p + k, buf + p, n - p); memcpy(buf + p, s, k); n += k; }
			else if (op == 4) n = p;
		}
		LLVMFuzzerTestOneInput((const uint8_t *)buf, n);
	}
	puts("fuzz done");
	return 0;
}
