// The level being made in the Level Designer (ldedit.h)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lang.h"
#include "ldedit.h"

#define STEPS 100              // of undo
#define UNDO_BYTES (512u << 10) // for all of them
#define COORD_MAX 40000        // an item's x and y, either way

// A step undone or redone by swapping what it holds with what is there: tiles one
// by one, or everything else (the items and the settings), with the size when it
// changed too
typedef struct {
	int32_t at;
	uint16_t tile;
} TileWas;
typedef struct {
	TileWas *tiles;
	int tileCount, tileCap;
	LdeLevel *whole; // tiles: NULL when only the rest changed
} Step;

static LdeLevel level;
static bool open, changed;
static Step steps[STEPS + 1]; // the one being made is steps[now]
static int now, last;         // steps[now..last - 1] can be redone

static void freeLevel(LdeLevel *l)
{
	for (int i = 0; i < l->itemCount; i++)
		free(l->items[i].text);
	free(l->items);
	free(l->tiles);
	memset(l, 0, sizeof *l);
}

static void freeStep(Step *s)
{
	free(s->tiles);
	if (s->whole) {
		freeLevel(s->whole);
		free(s->whole);
	}
	memset(s, 0, sizeof *s);
}

static size_t bytesOf(const Step *s)
{
	size_t n = s->tileCap * sizeof(TileWas);
	if (s->whole) {
		n += sizeof(LdeLevel);
		if (s->whole->tiles)
			n += (size_t)s->whole->w * s->whole->h * 2;
		for (int i = 0; i < s->whole->itemCount; i++)
			n += sizeof(LdeItem) + strlen(s->whole->items[i].text) + 9;
	}
	return n;
}

static bool used(const Step *s)
{
	return s->tileCount || s->whole;
}

static bool copyItems(LdeLevel *to, const LdeLevel *from)
{
	to->items = NULL;
	to->itemCount = 0;
	if (!from->itemCount)
		return true;
	to->items = calloc(from->itemCount, sizeof(LdeItem));
	if (!to->items)
		return false;
	for (int i = 0; i < from->itemCount; i++) {
		to->items[i] = from->items[i];
		to->items[i].text = strdup(from->items[i].text);
		if (!to->items[i].text) {
			to->itemCount = i;
			return false;
		}
		to->itemCount = i + 1;
	}
	return true;
}

// before a change: what is there goes in the step being made (once), and what
// could be redone is lost. False without memory: the change isn't made then, so
// that it can always be undone
static bool keep(bool tiles)
{
	if (!open)
		return false;
	for (int i = now + 1; i <= last; i++)
		freeStep(&steps[i]);
	last = now;
	Step *s = &steps[now];
	if (s->whole && (s->whole->tiles || !tiles))
		return true;
	if (tiles && used(s)) { // a step of its own
		ldeStep();
		s = &steps[now];
	}
	LdeLevel *w = malloc(sizeof *w);
	if (!w)
		return false;
	*w = level;
	w->tiles = NULL;
	bool ok = copyItems(w, &level);
	if (ok && tiles) {
		size_t n = (size_t)level.w * level.h * 2;
		w->tiles = malloc(n);
		if (w->tiles)
			memcpy(w->tiles, level.tiles, n);
		else
			ok = false;
	}
	if (!ok) {
		freeLevel(w);
		free(w);
		return false;
	}
	s->whole = w;
	changed = true;
	return true;
}

void ldeStep(void)
{
	if (!open || last > now || !used(&steps[now])) // last > now: it is one to redo
		return;
	size_t all = 0;
	for (int i = 0; i <= now; i++)
		all += bytesOf(&steps[i]);
	int drop = 0; // the oldest ones, when there are too many
	while (drop < now && (now - drop + 1 > STEPS || all > UNDO_BYTES))
		all -= bytesOf(&steps[drop++]);
	for (int i = 0; i < drop; i++)
		freeStep(&steps[i]);
	memmove(steps, steps + drop, (now + 1 - drop) * sizeof(Step));
	now = now + 1 - drop;
	for (int i = now; i <= STEPS; i++)
		memset(&steps[i], 0, sizeof(Step));
	last = now;
}

// what the step holds against what is there
static void swap(Step *s, bool back)
{
	if (back)
		for (int i = s->tileCount - 1; i >= 0; i--) {
			TileWas *t = &s->tiles[i];
			uint16_t is = level.tiles[t->at];
			level.tiles[t->at] = t->tile;
			t->tile = is;
		}
	if (s->whole) {
		LdeLevel is = level;
		level = *s->whole;
		if (!level.tiles) { // the tiles stay
			level.tiles = is.tiles;
			is.tiles = NULL;
		}
		*s->whole = is;
	}
	if (!back)
		for (int i = 0; i < s->tileCount; i++) {
			TileWas *t = &s->tiles[i];
			uint16_t is = level.tiles[t->at];
			level.tiles[t->at] = t->tile;
			t->tile = is;
		}
	changed = true;
}

bool ldeUndo(void)
{
	if (!open)
		return false;
	if (used(&steps[now]) && last == now) // the one being made ends here
		ldeStep();
	if (!now)
		return false;
	now--;
	swap(&steps[now], true);
	return true;
}

bool ldeRedo(void)
{
	if (!open || now >= last)
		return false;
	swap(&steps[now], false);
	now++;
	return true;
}

void ldeClose(void)
{
	for (int i = 0; i <= STEPS; i++)
		freeStep(&steps[i]);
	freeLevel(&level);
	now = last = 0;
	open = changed = false;
}

const LdeLevel *ldeLevel(void)
{
	return open ? &level : NULL;
}

bool ldeChanged(void)
{
	return open && changed;
}

void ldeSaved(void)
{
	changed = false;
}

bool ldeNew(void)
{
	ldeClose();
	level.w = 50;
	level.h = 30;
	level.tiles = malloc(level.w * level.h * 2);
	level.items = calloc(1, sizeof(LdeItem));
	if (level.items)
		level.items[0] = (LdeItem){ .type = 1, .x = 64, .y = 800, .text = strdup("0,0,Right") };
	if (!level.tiles || !level.items || !level.items[0].text) {
		free(level.items);
		level.items = NULL;
		freeLevel(&level);
		return false;
	}
	level.itemCount = 1;
	for (int x = 0; x < level.w; x++)
		for (int y = 0; y < level.h; y++)
			level.tiles[x * level.h + y] = y == level.h - 3 ? 101 : y > level.h - 3 ? 103 : LD_EMPTY_TILE;
	level.music = level.background = 1;
	strcpy(level.name, tr("My Level"));
	open = true;
	return true;
}

static int coord(float v)
{
	return v > COORD_MAX ? COORD_MAX : v < -COORD_MAX ? -COORD_MAX : (int)(v < 0 ? v - 0.5f : v + 0.5f);
}

LdError ldeLoad(const char *code, size_t len)
{
	LdLevel l;
	LdError e = ldParse(code, len, &l);
	if (e != LD_OK)
		return e;
	ldeClose();
	level.w = l.w;
	level.h = l.h;
	level.tiles = l.tiles;
	l.tiles = NULL;
	level.music = l.music;
	level.background = l.background;
	memcpy(level.name, l.name, sizeof level.name);
	level.items = calloc(l.itemCount ? l.itemCount : 1, sizeof(LdeItem));
	bool ok = level.items != NULL;
	for (int i = 0; ok && i < l.itemCount; i++) {
		const LdItem *it = &l.items[i];
		LdeItem *o = &level.items[i];
		size_t n = 1;
		for (int f = 3; f < it->count; f++)
			n += strlen(l.fields[it->first + f]) + 1;
		o->type = it->type;
		if (it->odd && strlen(l.fields[it->first]) < sizeof o->odd)
			strcpy(o->odd, l.fields[it->first]);
		o->x = coord(it->x);
		o->y = coord(it->y);
		o->text = malloc(n);
		if (!o->text) {
			ok = false;
			break;
		}
		char *t = o->text;
		*t = 0;
		for (int f = 3; f < it->count; f++) {
			if (f > 3)
				*t++ = ',';
			size_t k = strlen(l.fields[it->first + f]);
			memcpy(t, l.fields[it->first + f], k + 1);
			t += k;
		}
		level.itemCount = i + 1;
	}
	ldFree(&l);
	if (!ok) {
		freeLevel(&level);
		return LD_ERR_MEMORY;
	}
	open = true;
	return LD_OK;
}

char *ldeCode(size_t *len)
{
	if (!open)
		return NULL;
	// given to ldWrite() as ldParse() gives a level: an item's first field is all of
	// its text here
	LdLevel l = { .w = level.w, .h = level.h, .tiles = level.tiles, .itemCount = level.itemCount,
	              .music = level.music, .background = level.background };
	memcpy(l.name, level.name, sizeof l.name);
	size_t n = 1;
	for (int i = 0; i < level.itemCount; i++)
		n += strlen(level.items[i].text) + 48;
	l.items = calloc(level.itemCount + 1, sizeof(LdItem));
	l.fields = calloc(level.itemCount + 1, sizeof(char *));
	l.text = malloc(n);
	char *s = NULL, *t = l.text;
	if (l.items && l.fields && l.text) {
		for (int i = 0; i < level.itemCount; i++) {
			const LdeItem *o = &level.items[i];
			l.items[i] = (LdItem){ .type = o->type, .first = i, .count = 1 };
			l.fields[i] = t;
			t += *o->odd ? sprintf(t, "%s", o->odd) : sprintf(t, "%d", o->type);
			t += sprintf(t, *o->text ? ",%d,%d,%s" : ",%d,%d", o->x, o->y, o->text) + 1;
		}
		s = ldWrite(&l);
	}
	free(l.items);
	free(l.fields);
	free(l.text);
	if (s && len)
		*len = strlen(s);
	return s;
}

// ---- tiles --------------------------------------------------------------------

bool ldeTile(int x, int y, int tile)
{
	if (!open || x < 0 || y < 0 || x >= level.w || y >= level.h || tile < 0 || tile > LD_MAX_TILE)
		return false;
	int at = x * level.h + y;
	if (level.tiles[at] == tile)
		return false;
	for (int i = now + 1; i <= last; i++)
		freeStep(&steps[i]);
	if (last > now) // the step that could be redone is this one's place
		freeStep(&steps[now]);
	last = now;
	Step *s = &steps[now];
	if (s->whole) { // tiles are put back before the rest: never both in one step
		ldeStep();
		s = &steps[now];
	}
	if (s->tileCount == s->tileCap) {
		int cap = s->tileCap ? s->tileCap * 2 : 32;
		TileWas *t = realloc(s->tiles, cap * sizeof *t);
		if (!t)
			return false;
		s->tiles = t;
		s->tileCap = cap;
	}
	s->tiles[s->tileCount++] = (TileWas){ at, level.tiles[at] };
	level.tiles[at] = tile;
	changed = true;
	return true;
}

bool ldeTileLine(int x0, int y0, int x1, int y1, int tile)
{
	int dx = abs(x1 - x0), dy = abs(y1 - y0), sx = x1 > x0 ? 1 : -1, sy = y1 > y0 ? 1 : -1;
	if (dx > 2 * LD_MAX_W || dy > 2 * LD_MAX_H)
		return false;
	bool did = false;
	for (int e = dx - dy;;) {
		did |= ldeTile(x0, y0, tile);
		if (x0 == x1 && y0 == y1)
			return did;
		int e2 = 2 * e;
		if (e2 > -dy) {
			e -= dy;
			x0 += sx;
		}
		if (e2 < dx) {
			e += dx;
			y0 += sy;
		}
	}
}

// ---- items --------------------------------------------------------------------

// redo is lost, and the step it was in starts empty; then keep()
static bool change(bool tiles)
{
	if (open && last > now) {
		for (int i = now; i <= last; i++)
			freeStep(&steps[i]);
		last = now;
	}
	if (open && steps[now].tileCount)
		ldeStep();
	return keep(tiles);
}

bool ldeTurns(int t)
{
	return !(t < 28 || (t >= 50 && t <= 87) || t == 38 || t == 39 || t == 40 || t == 43);
}

bool ldeFlips(int t)
{
	return !((t <= 50 || (t >= 71 && t != 72)) && t != 18 && t != 19 && t != 37);
}

static void defaults(int type, int x, int y, char *out, size_t size)
{
	const char *s = "";
	switch (type) {
	case 1:  s = "0,0,Right"; break;
	case 7:  s = "3,0,30,0,0,0,Right,none,0.5,1,0,25"; break;
	case 8:  s = "2,2,50,0,1"; break;
	case 9:  s = "0,0,0,0,0,0,Right,none,0.5,80,1,Left,3,72,1"; break;
	case 18:
	case 19: s = "2,0"; break;
	case 37: s = "15,0"; break;
	case 44: s = "0,12,16,7,1,0.1,3,30,1"; break; // what the 2012 version writes
	case 38: s = "0,500,400"; break;
	case 71: s = "Both,0,3,100,0,1,0"; break;
	case 73: s = "This%20is%20a%20sign..."; break;
	case 74: s = "20"; break;
	case 78:
	case 79:
	case 80:
	case 81: s = "30"; break;
	case 39: snprintf(out, size, "%d,%d,1", x, y); return;
	case 40: snprintf(out, size, "%d,%d", x, y); return;
	default: s = ldeTurns(type) ? "1,0" : ldeFlips(type) ? "1" : "";
	}
	snprintf(out, size, "%s", s);
}

int ldeAdd(int type, int x, int y)
{
	if (!open || type < 1 || type > 145 || abs(x) > COORD_MAX || abs(y) > COORD_MAX)
		return -1;
	if (type == 1)
		for (int i = 0; i < level.itemCount; i++)
			if (level.items[i].type == 1 && !*level.items[i].odd) {
				ldeMove(i, x, y);
				return i;
			}
	if (type == 43) {
		x = (x + 16 + COORD_MAX * 32) / 32 * 32 - COORD_MAX * 32;
		if (x < 600 || x > level.w * 32 - 600)
			return -1;
		for (int i = 0; i < level.itemCount; i++)
			if (level.items[i].type == 43 && !*level.items[i].odd && abs(level.items[i].x - x) < 600)
				return -1;
	}
	if (level.itemCount >= LD_MAX_ITEMS)
		return -1;
	char text[80];
	defaults(type, x, y, text, sizeof text);
	if (!change(false))
		return -1;
	char *t = strdup(text);
	LdeItem *n = t ? realloc(level.items, (level.itemCount + 1) * sizeof *n) : NULL;
	if (!n) {
		free(t);
		return -1;
	}
	level.items = n;
	level.items[level.itemCount] = (LdeItem){ .type = type, .x = x, .y = y, .text = t };
	return level.itemCount++;
}

static bool isItem(int i)
{
	return open && i >= 0 && i < level.itemCount;
}

bool ldeMove(int i, int x, int y)
{
	if (!isItem(i) || (level.items[i].type == 43 && !*level.items[i].odd) || abs(x) > COORD_MAX || abs(y) > COORD_MAX)
		return false;
	if (level.items[i].x == x && level.items[i].y == y)
		return true;
	if (!change(false))
		return false;
	level.items[i].x = x;
	level.items[i].y = y;
	return true;
}

bool ldeDelete(int i)
{
	if (!isItem(i) || (level.items[i].type == 1 && !*level.items[i].odd) || !change(false))
		return false;
	free(level.items[i].text);
	// DeleteItem(): the last one takes its place
	level.items[i] = level.items[--level.itemCount];
	return true;
}

static const char *fieldAt(const char *s, int field, size_t *len)
{
	for (int f = 3; f < field; f++) {
		s = strchr(s, ',');
		if (!s)
			return NULL;
		s++;
	}
	*len = strcspn(s, ",");
	return s;
}

void ldeGet(int i, int field, char *out, size_t size)
{
	size_t n = 0;
	const char *s = isItem(i) && field >= 3 ? fieldAt(level.items[i].text, field, &n) : NULL;
	if (!s)
		n = 0;
	if (n > size - 1)
		n = size - 1;
	if (n)
		memcpy(out, s, n);
	out[n] = 0;
}

bool ldeSet(int i, int field, const char *v)
{
	if (!isItem(i) || field < 3 || field >= LD_MAX_FIELDS || strpbrk(v, ",|~") || strlen(v) > LD_MAX_SIGN * 6)
		return false;
	for (const char *c = v; *c; c++)
		if ((unsigned char)*c <= ' ' || (unsigned char)*c > 126)
			return false;
	char was[LD_MAX_SIGN * 6 + 1];
	ldeGet(i, field, was, sizeof was);
	size_t len = strlen(level.items[i].text), n;
	const char *at = fieldAt(level.items[i].text, field, &n);
	if (at && !strcmp(was, v))
		return true;
	if (!change(false))
		return false;
	LdeItem *it = &level.items[i];
	char *t = malloc(len + strlen(v) + LD_MAX_FIELDS + 2);
	if (!t)
		return false;
	at = fieldAt(it->text, field, &n);
	if (at) {
		size_t before = at - it->text;
		memcpy(t, it->text, before);
		strcpy(t + before, v);
		strcat(t, at + n);
	} else { // fields missing before it: empty
		int have = 3 + (*it->text != 0);
		for (const char *c = it->text; *c; c++)
			have += *c == ',';
		strcpy(t, it->text);
		if (!*it->text)
			have = 4; // "" is an empty fourth field once something follows it
		for (; have <= field; have++)
			strcat(t, ",");
		strcat(t, v);
	}
	free(it->text);
	it->text = t;
	return true;
}

// ---- the rest -----------------------------------------------------------------

bool ldeResize(int left, int top, int right, int bottom)
{
	if (!open || abs(left) > LD_MAX_W || abs(right) > LD_MAX_W || abs(top) > LD_MAX_H || abs(bottom) > LD_MAX_H)
		return false;
	int w = level.w + left + right, h = level.h + top + bottom;
	if (w < LD_MIN_W || w > LD_MAX_W || h < LD_MIN_H || h > LD_MAX_H)
		return false;
	if (!left && !top && !right && !bottom)
		return true;
	uint16_t *t = malloc((size_t)w * h * 2);
	if (!t || !change(true)) {
		free(t);
		return false;
	}
	for (int x = 0; x < w; x++)
		for (int y = 0; y < h; y++) {
			int ox = x - left, oy = y - top;
			t[x * h + y] = ox >= 0 && oy >= 0 && ox < level.w && oy < level.h ? level.tiles[ox * level.h + oy] : LD_EMPTY_TILE;
		}
	free(level.tiles);
	level.tiles = t;
	level.w = w;
	level.h = h;
	if (left || top)
		for (int i = 0; i < level.itemCount; i++) {
			LdeItem *it = &level.items[i];
			it->x += left * 32;
			it->y += top * 32;
			if ((it->type != 39 && it->type != 40) || *it->odd)
				continue;
			// where the door or the pipe leads
			char a[32], b[16];
			for (int k = 0; k < 2; k++) {
				ldeGet(i, 3 + k, a, sizeof a);
				snprintf(b, sizeof b, "%d", coord(strtof(a, NULL)) + (k ? top : left) * 32);
				ldeSet(i, 3 + k, b);
			}
		}
	return true;
}

void ldeMusic(int n)
{
	if (open && n >= 0 && n != level.music && change(false))
		level.music = n;
}

void ldeBackground(int n)
{
	if (open && n >= 0 && n != level.background && change(false))
		level.background = n;
}

void ldeName(const char *s)
{
	if (!open || !strncmp(s, level.name, LD_MAX_TEXT) || !change(false))
		return;
	size_t n = strlen(s);
	if (n > LD_MAX_TEXT) {
		n = LD_MAX_TEXT;
		while (n && ((unsigned char)s[n] & 0xC0) == 0x80) // not in the middle of a letter
			n--;
	}
	memcpy(level.name, s, n);
	level.name[n] = 0;
}

void ldeEscape(const char *s, char *out, size_t size)
{
	size_t n = 0;
	for (; *s && n + 4 < size; s++) {
		unsigned char c = *s;
		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || strchr("@-_.*+/", c))
			out[n++] = c;
		else
			n += sprintf(out + n, "%%%02X", c);
	}
	out[n] = 0;
}
