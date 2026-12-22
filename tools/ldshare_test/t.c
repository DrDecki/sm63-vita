// Level Designer codes as QR codes, tested on a PC with ASan and UBSan: there and
// back through real QR pictures, then parts and packs made to break the reader.
//   run.sh [rounds]
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ldcode.h"
#include "ldshare.h"
#include "ldtest.h"
#include "qrcodegen.h"
#include "quirc.h"

static uint8_t tmp[qrcodegen_BUFFER_LEN_MAX], qr[qrcodegen_BUFFER_LEN_MAX];

// a QR code drawn k pixels a module in a 640x480 picture (white: noise), read back
static int throughPicture(struct quirc *q, const uint8_t *d, size_t n, int k, struct quirc_data *out)
{
	assert(n <= sizeof tmp);
	memcpy(tmp, d, n);
	assert(qrcodegen_encodeBinary(tmp, n, qr, qrcodegen_Ecc_LOW, 1, 40, qrcodegen_Mask_AUTO, true));
	int s = qrcodegen_getSize(qr), w, h, x0, y0;
	uint8_t *im = quirc_begin(q, &w, &h);
	if (s * k + 8 * k > h)
		return -1;
	x0 = (w - s * k) / 2;
	y0 = (h - s * k) / 2;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			int mx = (x - x0) / k, my = (y - y0) / k;
			int on = x >= x0 && y >= y0 && mx < s && my < s && qrcodegen_getModule(qr, mx, my);
			im[y * w + x] = (on ? 40 : 200) + rand() % 40;
		}
	quirc_end(q);
	if (quirc_count(q) < 1)
		return -2;
	static struct quirc_code c;
	quirc_extract(q, 0, &c);
	return quirc_decode(&c, out);
}

static void thereAndBack(struct quirc *q, const char *code, size_t len, size_t room, int k)
{
	size_t pn, un;
	uint8_t *p = ldsPack(code, len, &pn);
	assert(p);
	char *u = ldsUnpack(p, pn, &un);
	assert(u && un == len && !memcmp(u, code, len));
	free(u);
	int n = ldsParts(pn, room), got = 0;
	if (k)
		printf("%zu bytes, packed %zu, %d QR codes\n", len, pn, n);
	assert(n);
	static LdsReader r;
	ldsReset(&r);
	uint8_t part[LDS_MAX_PART];
	static struct quirc_data qd;
	char *c = NULL;
	size_t cn = 0;
	for (int i = n - 1; i >= 0; i--) { // backwards: any order
		size_t m = ldsPart(p, pn, room, i, part);
		const uint8_t *d = part;
		if (k) {
			int e = throughPicture(q, part, m, k, &qd);
			if (e) {
				printf("part %d: %d\n", i, e);
				abort();
			}
			assert(qd.payload_len == (int)m);
			d = qd.payload;
		}
		LdsResult x = ldsRead(&r, d, m, &c, &cn);
		assert(x == (i ? LDS_NEW : LDS_DONE));
		if (i)
			assert(ldsRead(&r, d, m, &c, &cn) == LDS_AGAIN);
		got++;
	}
	assert(got == n && cn == len && !memcmp(c, code, len));
	free(c);
	free(p);
}

int main(int argc, char **argv)
{
	int rounds = argc > 1 ? atoi(argv[1]) : 20000;
	struct quirc *q = quirc_new();
	assert(q && !quirc_resize(q, 640, 480));
	for (int i = 0; i < LD_TESTS; i++) {
		thereAndBack(q, ldTests[i].code, strlen(ldTests[i].code), 192, 4);
		thereAndBack(q, ldTests[i].code, strlen(ldTests[i].code), 520, 4);
	}
	// texts of every kind
	for (int i = 0; i < 400; i++) {
		size_t n = 1 + rand() % 30000;
		char *s = malloc(n);
		int kinds = 1 + rand() % 90, run = 1 + rand() % 40;
		for (size_t k = 0; k < n; k++)
			s[k] = k && rand() % run ? s[k - 1] : 33 + rand() % kinds;
		thereAndBack(q, s, n, 100 + rand() % 2800, 0);
		free(s);
	}
	// a plain PC code in one QR code
	static LdsReader r;
	char *c;
	size_t cn;
	assert(ldsRead(&r, (const uint8_t *)"50x30~0", 7, &c, &cn) == LDS_DONE && cn == 7);
	free(c);
	assert(ldsRead(&r, (const uint8_t *)"http://example.com", 18, &c, &cn) == LDS_NOTHING);
	// packs broken at random, and read as levels when they still come out
	size_t pn;
	const char *src = ldTests[0].code;
	uint8_t *p = ldsPack(src, strlen(src), &pn), *b = malloc(pn + 64);
	int out = 0, done = 0, broken = 0;
	for (int i = 0; i < rounds; i++) {
		size_t n = rand() % 4 ? pn : 1 + rand() % pn;
		uint8_t *e = malloc(n); // its own block: ASan sees a read past its end
		memcpy(e, p, n);
		for (int k = rand() % 6; k; k--)
			e[rand() % (rand() % 2 ? n : n < 12 ? n : 12)] = rand();
		char *u = ldsUnpack(e, n, &cn);
		if (u) {
			LdLevel l;
			out++;
			if (ldParse(u, cn, &l) == LD_OK)
				ldFree(&l);
			free(u);
		}
		free(e);
		// parts broken the same way
		uint8_t part[LDS_MAX_PART];
		size_t room = LDS_HEAD + 1 + rand() % 300;
		int total = ldsParts(pn, room);
		if (total) {
			size_t m = ldsPart(p, pn, room, rand() % total, part);
			for (int k = rand() % 4; k; k--)
				part[rand() % (rand() % 2 ? LDS_HEAD : m)] = rand();
			if (rand() % 8 == 0)
				m = rand() % (m + 1);
			e = malloc(m ? m : 1);
			memcpy(e, part, m);
			c = NULL;
			LdsResult x = ldsRead(&r, e, m, &c, &cn);
			done += x == LDS_DONE;
			broken += x == LDS_BROKEN;
			if (x == LDS_DONE)
				free(c);
			free(e);
		}
	}
	ldsReset(&r);
	printf("%d broken packs, %d still unpacked; %d levels, %d broken\n", rounds, out, done, broken);
	// QR codes whose modules are broken past or under what they can mend
	static struct quirc_code qc;
	static struct quirc_data qd;
	int read = 0;
	for (int i = 0; i < rounds; i++) {
		if (i % 50 == 0) {
			uint8_t part[LDS_MAX_PART];
			size_t room = 60 + rand() % 400, m = ldsPart(p, pn, room, 0, part);
			if (!m || throughPicture(q, part, m, 4, &qd) == -1)
				continue;
			quirc_extract(q, 0, &qc);
		}
		struct quirc_code t = qc;
		for (int k = rand() % 200; k; k--)
			t.cell_bitmap[rand() % ((t.size * t.size + 7) / 8 + 1)] = rand();
		if (rand() % 20 == 0)
			t.size = 17 + 4 * (1 + rand() % 40);
		read += quirc_decode(&t, &qd) == 0;
	}
	printf("%d broken QR codes, %d still read\n", rounds, read);
	// pictures of noise and of rectangles
	for (int i = 0; i < rounds / 100; i++) {
		int w, h;
		uint8_t *im = quirc_begin(q, &w, &h);
		int soft = rand() % 3;
		for (int k = 0; k < w * h; k++)
			im[k] = soft ? 128 : rand();
		for (int k = soft * 200; k; k--) {
			int x = rand() % w, y = rand() % h, a = 1 + rand() % 60, g = rand() & 255;
			for (int yy = y; yy < h && yy < y + a; yy++)
				for (int xx = x; xx < w && xx < x + a; xx++)
					im[yy * w + xx] = g;
		}
		quirc_end(q);
		for (int k = 0; k < quirc_count(q); k++) {
			quirc_extract(q, k, &qc);
			quirc_decode(&qc, &qd);
		}
	}
	quirc_destroy(q);
	free(p);
	free(b);
	puts("ok");
	return 0;
}
