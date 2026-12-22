#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ldcode.h"

const char *ldErrorText(LdError e)
{
	switch (e) {
	case LD_OK:           return "OK";
	case LD_ERR_EMPTY:    return "The code is empty";
	case LD_ERR_TOO_LONG: return "The code is too long";
	case LD_ERR_SECTIONS: return "This isn't a level code";
	case LD_ERR_SIZE:     return "The level's size is wrong";
	case LD_ERR_TILES:    return "The level's tiles are damaged";
	case LD_ERR_ITEMS:    return "The level has too many items";
	case LD_ERR_MEMORY:   return "Not enough memory for this level";
	}
	return "?";
}

void ldFree(LdLevel *l)
{
	free(l->tiles);
	free(l->items);
	free(l->fields);
	free(l->text);
	memset(l, 0, sizeof *l);
}

// a whole number of at most `maxDigits` digits in s[0..n), -1 if it isn't one
static long readInt(const char *s, size_t n, int maxDigits)
{
	if (n == 0 || n > (size_t)maxDigits)
		return -1;
	long v = 0;
	for (size_t i = 0; i < n; i++) {
		if (s[i] < '0' || s[i] > '9')
			return -1;
		v = v * 10 + (s[i] - '0');
	}
	return v;
}

// Number() of a section: the original reads music and background with Number();
// anything that isn't a small whole number becomes 0
static int smallNumber(const char *s, size_t n)
{
	long v = readInt(s, n, 4);
	return v < 0 ? 0 : (int)v;
}

// ExpandNumbers(): a tile is two characters, (c1 - 49) * 75 + (c2 - 49), or "0"
// for an empty one; "*n*" after it repeats it to n in all. The tiles fill the
// level column by column; past w * h they are dropped (the original only draws
// LevelXsize columns), missing ones stay empty.
static LdError expandTiles(const char *s, size_t n, LdLevel *l)
{
	size_t total = (size_t)l->w * l->h, k = 0, i = 0;
	for (size_t t = 0; t < total; t++)
		l->tiles[t] = LD_EMPTY_TILE;
	while (i < n) {
		int tile;
		if (s[i] == '0') {
			tile = LD_EMPTY_TILE;
			i += 1;
		} else {
			if (i + 1 >= n)
				return LD_ERR_TILES;
			int a = (unsigned char)s[i] - 49, b = (unsigned char)s[i + 1] - 49;
			if (a < 0 || a >= 75 || b < 0 || b >= 75)
				return LD_ERR_TILES;
			tile = a * 75 + b;
			i += 2;
		}
		long times = 1;
		if (i < n && s[i] == '*') {
			const char *end = memchr(s + i + 1, '*', n - i - 1);
			if (!end)
				return LD_ERR_TILES;
			// at most w * h tiles: a bigger count can't be a real level
			times = readInt(s + i + 1, end - (s + i + 1), 7);
			if (times < 1 || (size_t)times > total)
				return LD_ERR_TILES;
			i = end - s + 1;
		}
		if (tile > LD_MAX_TILE) {
			l->badTiles++;
			tile = LD_EMPTY_TILE;
		}
		for (long r = 0; r < times && k < total; r++)
			l->tiles[k++] = (uint16_t)tile;
	}
	return LD_OK;
}

static int hexval(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

static size_t putUtf8(unsigned cp, char *out, size_t pos, size_t size)
{
	char b[4];
	int n;
	if (cp < 0x80) { b[0] = cp; n = 1; }
	else if (cp < 0x800) { b[0] = 0xC0 | cp >> 6; b[1] = 0x80 | (cp & 0x3F); n = 2; }
	else { b[0] = 0xE0 | cp >> 12; b[1] = 0x80 | ((cp >> 6) & 0x3F); b[2] = 0x80 | (cp & 0x3F); n = 3; }
	if (pos + n >= size)
		return pos;
	memcpy(out + pos, b, n);
	return pos + n;
}

size_t ldUnescape(const char *s, size_t n, char *out, size_t size)
{
	size_t o = 0;
	if (size == 0)
		return 0;
	for (size_t i = 0; i < n && o + 1 < size; i++) {
		unsigned c = (unsigned char)s[i];
		bool byte = false; // %XX: one byte of UTF-8 as Flash wrote it
		if (c == '%' && i + 5 < n && s[i + 1] == 'u') {
			int h[4] = { hexval(s[i + 2]), hexval(s[i + 3]), hexval(s[i + 4]), hexval(s[i + 5]) };
			if (h[0] >= 0 && h[1] >= 0 && h[2] >= 0 && h[3] >= 0) {
				c = h[0] << 12 | h[1] << 8 | h[2] << 4 | h[3];
				i += 5;
			}
		} else if (c == '%' && i + 2 < n && hexval(s[i + 1]) >= 0 && hexval(s[i + 2]) >= 0) {
			c = hexval(s[i + 1]) << 4 | hexval(s[i + 2]);
			i += 2;
			byte = true;
		}
		if (c == '\r')
			c = '\n';
		if (c < 0x20 && c != '\n') // control characters
			continue;
		if (c == 0x7F || (c >= 0xD800 && c < 0xE000))
			continue;
		if (byte || c < 0x80) {
			out[o++] = (char)c;
		} else {
			o = putUtf8(c, out, o, size);
		}
	}
	out[o] = 0;
	return o;
}

const char *ldField(const LdLevel *l, const LdItem *it, int i)
{
	if (i < 0 || i >= it->count)
		return "";
	return l->fields[it->first + i];
}

float ldFieldNum(const LdLevel *l, const LdItem *it, int i)
{
	const char *s = ldField(l, it, i);
	if (!*s)
		return 0;
	char *end;
	float v = strtof(s, &end);
	// Number(): the whole text or nothing; no inf / nan
	if (*end || v != v || v > 1e7f || v < -1e7f)
		return 0;
	return v;
}

static LdError readItems(const char *s, size_t n, LdLevel *l)
{
	// count first, then allocate once
	int items = 1, fields = 1;
	for (size_t i = 0; i < n; i++) {
		if (s[i] == '|')
			items++, fields++;
		else if (s[i] == ',')
			fields++;
	}
	if (n == 0)
		items = 0;
	if (items > LD_MAX_ITEMS || fields > LD_MAX_ITEMS * LD_MAX_FIELDS)
		return LD_ERR_ITEMS;
	l->text = malloc(n + 1);
	l->fields = malloc(sizeof(char *) * (fields ? fields : 1));
	l->items = malloc(sizeof(LdItem) * (items ? items : 1));
	if (!l->text || !l->fields || !l->items)
		return LD_ERR_MEMORY;
	memcpy(l->text, s, n);
	l->text[n] = 0;
	if (!items)
		return LD_OK;
	char *p = l->text;
	LdItem *it = &l->items[0];
	*it = (LdItem){ 0 };
	l->fields[0] = p;
	l->fieldCount = 1;
	it->count = 1;
	for (size_t i = 0; i <= n; i++) {
		char c = l->text[i];
		if (c != ',' && c != '|' && c != 0)
			continue;
		l->text[i] = 0;
		if (c == ',') {
			if (it->count >= LD_MAX_FIELDS)
				return LD_ERR_ITEMS;
			l->fields[l->fieldCount++] = &l->text[i + 1];
			it->count++;
			continue;
		}
		// the item is complete
		it->type = (int)ldFieldNum(l, it, 0);
		char asIs[16];
		snprintf(asIs, sizeof asIs, "%d", it->type);
		it->odd = strcmp(asIs, l->fields[it->first]) != 0;
		it->x = ldFieldNum(l, it, 1);
		it->y = ldFieldNum(l, it, 2);
		l->itemCount++;
		if (c == '|') {
			it = &l->items[l->itemCount];
			*it = (LdItem){ .first = l->fieldCount, .count = 1 };
			l->fields[l->fieldCount++] = &l->text[i + 1];
		}
	}
	return LD_OK;
}

LdError ldParse(const char *code, size_t len, LdLevel *l)
{
	memset(l, 0, sizeof *l);
	if (!code)
		return LD_ERR_EMPTY;
	// spaces and line breaks around a pasted or typed code
	while (len && (code[0] == ' ' || code[0] == '\n' || code[0] == '\r' || code[0] == '\t'))
		code++, len--;
	while (len && (code[len - 1] == ' ' || code[len - 1] == '\n' || code[len - 1] == '\r' || code[len - 1] == '\t' || code[len - 1] == 0))
		len--;
	if (!len)
		return LD_ERR_EMPTY;
	if (len > LD_MAX_CODE)
		return LD_ERR_TOO_LONG;
	if (memchr(code, 0, len))
		return LD_ERR_SECTIONS;
	// the 6 sections; a name may hold no '~' (escape() writes it %7E)
	const char *part[6];
	size_t plen[6];
	int np = 0;
	const char *p = code, *end = code + len;
	while (np < 6) {
		const char *t = np < 5 ? memchr(p, '~', end - p) : NULL;
		part[np] = p;
		plen[np] = (t ? t : end) - p;
		np++;
		if (!t)
			break;
		p = t + 1;
	}
	if (np != 6)
		return LD_ERR_SECTIONS;
	const char *x = memchr(part[0], 'x', plen[0]);
	if (!x)
		return LD_ERR_SIZE;
	long w = readInt(part[0], x - part[0], 3), h = readInt(x + 1, part[0] + plen[0] - x - 1, 3);
	if (w < LD_MIN_W || w > LD_MAX_W || h < LD_MIN_H || h > LD_MAX_H)
		return LD_ERR_SIZE;
	l->w = (int)w;
	l->h = (int)h;
	l->tiles = malloc(sizeof(uint16_t) * l->w * l->h);
	if (!l->tiles) {
		ldFree(l);
		return LD_ERR_MEMORY;
	}
	LdError e = expandTiles(part[1], plen[1], l);
	if (e == LD_OK)
		e = readItems(part[2], plen[2], l);
	if (e != LD_OK) {
		ldFree(l);
		return e;
	}
	l->music = smallNumber(part[3], plen[3]);
	l->background = smallNumber(part[4], plen[4]);
	ldUnescape(part[5], plen[5], l->name, sizeof l->name);
	for (char *n = l->name; *n; n++)
		if (*n == '\n')
			*n = ' ';
	return LD_OK;
}

// --- writing ------------------------------------------------------------------

typedef struct {
	char *s;
	size_t n, cap;
	bool failed;
} Buf;

static void put(Buf *b, const char *s, size_t n)
{
	if (b->failed)
		return;
	if (b->n + n + 1 > b->cap) {
		size_t cap = b->cap ? b->cap : 1024;
		while (cap < b->n + n + 1)
			cap *= 2;
		char *t = realloc(b->s, cap);
		if (!t) {
			b->failed = true;
			return;
		}
		b->s = t;
		b->cap = cap;
	}
	memcpy(b->s + b->n, s, n);
	b->n += n;
	b->s[b->n] = 0;
}

static void puts_(Buf *b, const char *s)
{
	put(b, s, strlen(s));
}

static void putTile(Buf *b, int tile, int times)
{
	char t[16];
	if (tile == LD_EMPTY_TILE) {
		put(b, "0", 1);
	} else {
		t[0] = (char)(tile / 75 + 49);
		t[1] = (char)(tile % 75 + 49);
		put(b, t, 2);
	}
	if (times > 1) {
		int n = snprintf(t, sizeof t, "*%d*", times);
		put(b, t, n);
	}
}

// Flash's escape(): letters, digits and @-_.*+/ stay, every other byte is %XX
static void putEscaped(Buf *b, const char *s)
{
	for (; *s; s++) {
		unsigned char c = *s;
		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || strchr("@-_.*+/", c)) {
			put(b, (const char *)&c, 1);
		} else {
			char t[4];
			snprintf(t, sizeof t, "%%%02X", c);
			put(b, t, 3);
		}
	}
}

char *ldWrite(const LdLevel *l)
{
	Buf b = { 0 };
	char t[64];
	snprintf(t, sizeof t, "%dx%d~", l->w, l->h);
	puts_(&b, t);
	// CompactNumbers(): a tile, then "*n*" when it is repeated n times in a row
	size_t total = (size_t)l->w * l->h;
	for (size_t i = 0; i < total;) {
		size_t j = i + 1;
		while (j < total && l->tiles[j] == l->tiles[i])
			j++;
		putTile(&b, l->tiles[i], (int)(j - i));
		i = j;
	}
	put(&b, "~", 1);
	for (int i = 0; i < l->itemCount; i++) {
		const LdItem *it = &l->items[i];
		if (i)
			put(&b, "|", 1);
		for (int f = 0; f < it->count; f++) {
			if (f)
				put(&b, ",", 1);
			puts_(&b, l->fields[it->first + f]);
		}
	}
	snprintf(t, sizeof t, "~%d~%d~", l->music, l->background);
	puts_(&b, t);
	putEscaped(&b, l->name);
	if (b.failed) {
		free(b.s);
		return NULL;
	}
	return b.s;
}
