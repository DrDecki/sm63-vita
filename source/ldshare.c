// Level Designer codes as QR codes (ldshare.h)

#include <stdlib.h>
#include <string.h>
#include "ldcode.h"
#include "ldshare.h"

// The LZ77: a byte of flags, low bit first, for the next eight pieces: 0, a byte
// as it is; 1, a copy of what was written `back` bytes before (1 to WINDOW):
// back - 1 in 13 bits (low byte, then the 5 low bits) and length - 3 in the 3 high
// bits; 7 there: one more byte is added to the length.
#define WINDOW 8192
#define MIN_COPY 3
#define MAX_COPY (MIN_COPY + 7 + 255)
#define HASHES 4096
#define TRIES 48

static uint32_t crc32(const uint8_t *p, size_t n)
{
	uint32_t c = 0xFFFFFFFF;
	while (n--) {
		c ^= *p++;
		for (int k = 0; k < 8; k++)
			c = c >> 1 ^ (0xEDB88320 & -(c & 1));
	}
	return ~c;
}

static void put32(uint8_t *p, uint32_t v)
{
	for (int i = 0; i < 4; i++)
		p[i] = v >> (8 * i);
}

static uint32_t get32(const uint8_t *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static unsigned hashOf(const uint8_t *p)
{
	return ((p[0] << 16 | p[1] << 8 | p[2]) * 2654435761u) >> 20;
}

uint8_t *ldsPack(const char *code, size_t len, size_t *outLen)
{
	const uint8_t *in = (const uint8_t *)code;
	if (!len || len > LDS_MAX_CODE)
		return NULL;
	uint8_t *out = malloc(len + len / 8 + 16);
	int32_t *head = malloc(HASHES * sizeof *head), *prev = malloc(WINDOW * sizeof *prev);
	size_t n = 5, flags = 0;
	if (!out || !head || !prev) {
		free(out);
		free(head);
		free(prev);
		return NULL;
	}
	for (int i = 0; i < HASHES; i++)
		head[i] = -1;
	out[0] = 1;
	put32(out + 1, len);
	int piece = 8;
	for (size_t i = 0; i < len; piece++) {
		if (piece == 8) {
			piece = 0;
			flags = n++;
			out[flags] = 0;
		}
		size_t best = 0, back = 0;
		if (i + MIN_COPY <= len) {
			int tries = TRIES;
			for (int32_t j = head[hashOf(in + i)]; j >= 0 && i - j <= WINDOW && tries--; j = prev[j % WINDOW]) {
				size_t l = 0;
				while (l < MAX_COPY && i + l < len && in[j + l] == in[i + l])
					l++;
				if (l > best) {
					best = l;
					back = i - j;
				}
				if (prev[j % WINDOW] >= j)
					break;
			}
		}
		size_t took = 1;
		if (best >= MIN_COPY) {
			size_t l = best - MIN_COPY;
			out[flags] |= 1 << piece;
			out[n++] = (back - 1) & 255;
			out[n++] = (back - 1) >> 8 | (l < 7 ? l : 7) << 5;
			if (l >= 7)
				out[n++] = l - 7;
			took = best;
		} else {
			out[n++] = in[i];
		}
		for (; took; took--, i++)
			if (i + MIN_COPY <= len) {
				unsigned h = hashOf(in + i);
				prev[i % WINDOW] = head[h];
				head[h] = i;
			}
	}
	free(head);
	free(prev);
	if (n > len) { // no gain
		out[0] = 0;
		memcpy(out + 1, code, len);
		n = len + 1;
	}
	if (n > LDS_MAX_PACK) {
		free(out);
		return NULL;
	}
	*outLen = n;
	return out;
}

char *ldsUnpack(const uint8_t *in, size_t len, size_t *outLen)
{
	if (len < 2 || len > LDS_MAX_PACK || in[0] > 1)
		return NULL;
	size_t size = len - 1, i = 1;
	if (in[0] == 1) {
		if (len < 6)
			return NULL;
		size = get32(in + 1);
		i = 5;
		// a piece makes MAX_COPY bytes at most: a size it can't reach is a lie
		if (!size || size > LDS_MAX_CODE || size > (len - 5) * (size_t)MAX_COPY)
			return NULL;
	}
	char *out = malloc(size + 1);
	if (!out)
		return NULL;
	size_t n = 0;
	if (in[0] == 0) {
		memcpy(out, in + 1, size);
		n = size;
	}
	while (n < size) {
		if (i >= len)
			goto bad;
		unsigned flags = in[i++];
		for (int k = 0; k < 8 && n < size; k++, flags >>= 1) {
			if (!(flags & 1)) {
				if (i >= len)
					goto bad;
				out[n++] = in[i++];
				continue;
			}
			if (len - i < 2)
				goto bad;
			size_t back = (in[i] | (in[i + 1] & 31) << 8) + 1, l = in[i + 1] >> 5;
			i += 2;
			if (l == 7) {
				if (i >= len)
					goto bad;
				l += in[i++];
			}
			l += MIN_COPY;
			if (back > n || l > size - n)
				goto bad;
			for (; l; l--, n++)
				out[n] = out[n - back];
		}
	}
	if (in[0] == 1 && i != len)
		goto bad;
	out[size] = 0;
	*outLen = size;
	return out;
bad:
	free(out);
	return NULL;
}

int ldsParts(size_t packLen, size_t room)
{
	if (!packLen || packLen > LDS_MAX_PACK || room <= LDS_HEAD || room > LDS_MAX_PART)
		return 0;
	size_t each = room - LDS_HEAD, n = (packLen + each - 1) / each;
	return n <= LDS_MAX_PARTS ? n : 0;
}

size_t ldsPart(const uint8_t *pack, size_t packLen, size_t room, int i, uint8_t *out)
{
	int total = ldsParts(packLen, room);
	if (i < 0 || i >= total)
		return 0;
	size_t each = room - LDS_HEAD, at = i * each, n = packLen - at < each ? packLen - at : each;
	memcpy(out, LDS_MAGIC, 6);
	out[6] = i & 255;
	out[7] = i >> 8;
	out[8] = total & 255;
	out[9] = total >> 8;
	put32(out + 10, crc32(pack, packLen));
	memcpy(out + LDS_HEAD, pack + at, n);
	return LDS_HEAD + n;
}

void ldsReset(LdsReader *r)
{
	for (int i = 0; i < LDS_MAX_PARTS; i++)
		free(r->part[i]);
	memset(r, 0, sizeof *r);
}

// "<w>x<h>~" at the start: a PC code as it is
static bool plainCode(const uint8_t *d, size_t len)
{
	size_t i = 0;
	while (i < len && i < 4 && d[i] >= '0' && d[i] <= '9')
		i++;
	return i && i < len && d[i] == 'x' && memchr(d, '~', len < 12 ? len : 12);
}

LdsResult ldsRead(LdsReader *r, const uint8_t *d, size_t len, char **code, size_t *codeLen)
{
	if (len > LDS_MAX_PART)
		return LDS_NOTHING;
	if (plainCode(d, len)) {
		char *c = malloc(len + 1);
		if (!c)
			return LDS_NOTHING;
		memcpy(c, d, len);
		c[len] = 0;
		*code = c;
		*codeLen = len;
		return LDS_DONE;
	}
	if (len <= LDS_HEAD || memcmp(d, LDS_MAGIC, 6))
		return LDS_NOTHING;
	int i = d[6] | d[7] << 8, total = d[8] | d[9] << 8;
	uint32_t crc = get32(d + 10);
	size_t n = len - LDS_HEAD;
	if (!total || total > LDS_MAX_PARTS || i >= total)
		return LDS_NOTHING;
	if (r->total != total || r->crc != crc) { // another level: from the start
		ldsReset(r);
		r->total = total;
		r->crc = crc;
	}
	if (r->part[i])
		return LDS_AGAIN;
	if (r->bytes + n > LDS_MAX_PACK)
		return LDS_NOTHING;
	r->part[i] = malloc(n);
	if (!r->part[i])
		return LDS_NOTHING;
	memcpy(r->part[i], d + LDS_HEAD, n);
	r->size[i] = n;
	r->bytes += n;
	if (++r->got < total)
		return LDS_NEW;

	uint8_t *pack = malloc(r->bytes);
	size_t at = 0;
	*code = NULL;
	if (pack) {
		for (int k = 0; k < total; k++) {
			memcpy(pack + at, r->part[k], r->size[k]);
			at += r->size[k];
		}
		if (crc32(pack, at) == crc)
			*code = ldsUnpack(pack, at, codeLen);
	}
	free(pack);
	ldsReset(r);
	return *code ? LDS_DONE : LDS_BROKEN;
}
