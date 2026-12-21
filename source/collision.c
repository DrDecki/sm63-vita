#include <3ds.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "readahead.h"
#include "collision.h"
#include "game.h"
#include "ice.h"
#include "ldlevel.h"
#include "platform_masks.h"

#define MAX_RECTS 32
#define MAX_SHAPES 512

typedef struct {
	const ShapeMask *mask;
	bool used, on, semi;
	float x, y, cs, sn, sx, sy;
	bool ice;                 // a moving piece of the "Ice" layer, not a ground
	float bx0, by0, bx1, by1; // bounding box in the room
} Shape;

static Shape shapes[MAX_SHAPES];
static int shapeTop; // past the last one used

// A collision mask (1 bit per pixel), kept in 32x32 blocks: the empty and full
// ones are only a number, so a big room with wide open or solid areas (4-10 is
// 6312x2781: 2.2 MB a mask in one piece) takes much less of the normal heap.
#define BLK 32
#define BLK_BYTES (BLK * BLK / 8)
enum { BLOCK_EMPTY, BLOCK_FULL, BLOCK_FIRST };
typedef struct {
	u16 *index; // per block: BLOCK_EMPTY, BLOCK_FULL, or BLOCK_FIRST + n for blocks[n]
	u8 *blocks; // BLK rows of BLK / 8 bytes each
	int bw, bh;
} Mask;

static Mask solid, semi;
static const IceMask *ice, *puddle, *invis, *lava;
// the room's layers, their bits read from romfs:/col (ice.h)
static IceMask layerMask[4];
static bool passInvis;
static bool tiles; // a Level Designer level: its ground is ldlevel.c's
static struct { float x0, y0, x1, y1; bool used; } rects[MAX_RECTS];
static int width, height, stride, originX, originY;

static void freeMask(Mask *m)
{
	free(m->index);
	free(m->blocks);
	*m = (Mask){ 0 };
}

// the file is the whole mask, rows of (width + 7) / 8 bytes; read BLK rows at a
// time, once (the blocks that are neither empty nor full go into a buffer that
// grows: reading the file twice took twice as long, and the big rooms' masks
// are a few megabytes)
static bool loadMask(Mask *m, const char *path)
{
	*m = (Mask){ 0 };
	if (!path)
		return false;
	FILE *f = aheadOpen(path);
	if (!f)
		return false;
	// the masks are kept already split (tools/block_masks.py): "MSK1", u16 blocks
	// across, u16 down, u32 mixed blocks, the index, the mixed blocks. Splitting
	// the whole mask here took a second or more in the big rooms (the credits
	// load one every few seconds)
	char magic[4];
	if (fread(magic, 1, 4, f) == 4 && !memcmp(magic, "MSK1", 4)) {
		u16 dims[2];
		u32 used = 0;
		bool ok = fread(dims, 2, 2, f) == 2 && fread(&used, 4, 1, f) == 1 &&
		          dims[0] == (width + BLK - 1) / BLK && dims[1] == (height + BLK - 1) / BLK;
		if (ok) {
			m->bw = dims[0];
			m->bh = dims[1];
			m->index = malloc(m->bw * m->bh * sizeof(u16));
			m->blocks = malloc(used ? used * BLK_BYTES : 1);
			ok = m->index && m->blocks &&
			     fread(m->index, sizeof(u16), m->bw * m->bh, f) == (size_t)(m->bw * m->bh) &&
			     fread(m->blocks, BLK_BYTES, used, f) == used;
		}
		aheadClose(f);
		if (!ok)
			freeMask(m);
		return ok;
	}
	rewind(f);
	m->bw = (width + BLK - 1) / BLK;
	m->bh = (height + BLK - 1) / BLK;
	m->index = malloc(m->bw * m->bh * sizeof(u16));
	u8 *band = malloc(BLK * stride);
	u8 cell[BLK_BYTES];
	int used = 0, room = m->bw * m->bh / 8 + 16;
	m->blocks = malloc(room * BLK_BYTES);
	bool ok = m->index && band && m->blocks;
	for (int by = 0; ok && by < m->bh; by++) {
		int rows = height - by * BLK < BLK ? height - by * BLK : BLK;
		if (fread(band, 1, rows * stride, f) != (size_t)(rows * stride)) {
			ok = false;
			break;
		}
		for (int bx = 0; bx < m->bw; bx++) {
			int ones = 0;
			for (int y = 0; y < BLK; y++)
				for (int b = 0; b < BLK / 8; b++) {
					int x = bx * (BLK / 8) + b;
					u8 v = y < rows && x < stride ? band[y * stride + x] : 0;
					// the bits past the width are 0 in the file: they don't make a block "mixed"
					int px = x * 8;
					if (y < rows && px + 8 > width && px < width)
						v |= 0xFF >> (width - px);
					else if (y < rows && px >= width)
						v = 0xFF;
					else if (y >= rows)
						v = 0xFF;
					cell[y * (BLK / 8) + b] = v;
					ones += __builtin_popcount(v);
				}
			// outside the room counts as "full" above, so a block of the edge
			// that is solid where it's inside is full; test() never reads outside
			bool any = false;
			for (int y = 0; y < rows && !any; y++)
				for (int b = 0; b < BLK / 8 && !any; b++) {
					int x = bx * (BLK / 8) + b;
					any = x < stride && band[y * stride + x];
				}
			u16 n = !any ? BLOCK_EMPTY : ones == BLK * BLK ? BLOCK_FULL : BLOCK_FIRST + used;
			if (n >= BLOCK_FIRST) {
				if (used > 0xFFFF - BLOCK_FIRST - 1) {
					ok = false;
					break;
				}
				if (used == room) {
					room *= 2;
					u8 *more = realloc(m->blocks, room * BLK_BYTES);
					if (!more) {
						ok = false;
						break;
					}
					m->blocks = more;
				}
				memcpy(m->blocks + used * BLK_BYTES, cell, BLK_BYTES);
				used++;
			}
			m->index[by * m->bw + bx] = n;
		}
	}
	free(band);
	aheadClose(f);
	// give back what the buffer has left over
	if (ok && used > 0 && used < room) {
		u8 *fit = realloc(m->blocks, used * BLK_BYTES);
		if (fit)
			m->blocks = fit;
	}
	if (!ok)
		freeMask(m);
	return ok;
}

// bytes the masks take (for the debug view)
int colMaskBytes(void)
{
	int n = 0;
	const Mask *masks[] = { &solid, &semi };
	for (int k = 0; k < 2; k++) {
		const Mask *m = masks[k];
		if (m->index) {
			int blocks = 0;
			for (int i = 0; i < m->bw * m->bh; i++)
				blocks += m->index[i] >= BLOCK_FIRST;
			n += m->bw * m->bh * 2 + blocks * BLK_BYTES;
		}
	}
	for (int k = 0; k < 4; k++)
		if (layerMask[k].bits)
			n += (layerMask[k].w + 7) / 8 * layerMask[k].h;
	return n;
}

// 9-08: the moving "CamEdge Wall" of its Lava layer (a rectangle)
static bool lavaRectOn;
static float lavaRect[4];

// C-3 Ground: gotoAndStop(2) with BowserKey1 and 11 stars, the way down to
// C-8 open (the frame exported to rc_3_solid_key.bin)
static const char *solidPath(const Room *room)
{
	if (!strcmp(room->id, "C-3") && ((game.bowserKey1 && game.shines >= 11) || cheatCastleUnlock))
		return "romfs:/col/rc_3_solid_key.bin";
	return room->solid_path;
}

// the layers of ice.h: their tables, and the start of their files' names
static const struct {
	const IceMask *table;
	const int *count;
	const char *name;
} layers[4] = {
	{ ice_masks, &ice_mask_count, "ice" },
	{ invis_masks, &invis_mask_count, "invis" },
	{ lava_masks, &lava_mask_count, "lava" },
	{ puddle_masks, &puddle_mask_count, "puddle" },
};

// the room's entry in a layer's table (NULL: none), and its file
static const IceMask *layerEntry(int k, const Room *room, char *path, size_t len)
{
	for (int i = 0; i < *layers[k].count; i++) {
		const IceMask *e = &layers[k].table[i];
		if (strcmp(e->room, room->id))
			continue;
		int n = snprintf(path, len, "romfs:/col/%s_", layers[k].name);
		for (const char *c = room->id; *c && n < (int)len - 5; c++)
			path[n++] = *c == '-' ? '_' : (*c >= 'A' && *c <= 'Z' ? *c - 'A' + 'a' : *c);
		snprintf(path + n, len - n, ".bin");
		return e;
	}
	return NULL;
}

static void freeLayers(void)
{
	for (int k = 0; k < 4; k++) {
		free((void *)layerMask[k].bits);
		layerMask[k] = (IceMask){ 0 };
	}
	ice = invis = lava = puddle = NULL;
}

// v1.1: the layers were tables in the code (4.5 MB kept in memory the whole game)
static const IceMask *loadLayer(int k, const Room *room)
{
	char path[48];
	const IceMask *e = layerEntry(k, room, path, sizeof(path));
	if (!e)
		return NULL;
	size_t want = (size_t)(e->w + 7) / 8 * e->h, size = 0;
	void *bits = NULL;
	if (!aheadTake(path, &bits, &size)) {
		FILE *f = fopen(path, "rb");
		bits = f ? malloc(want) : NULL;
		size = bits ? fread(bits, 1, want, f) : 0;
		if (f)
			fclose(f);
	}
	if (size != want) {
		free(bits);
		return NULL;
	}
	layerMask[k] = *e;
	layerMask[k].bits = bits;
	return &layerMask[k];
}

void colPrefetch(const Room *room, int prio)
{
	aheadWant(solidPath(room), prio);
	aheadWant(room->semi_path, prio);
	char path[48];
	for (int k = 0; k < 4; k++)
		if (layerEntry(k, room, path, sizeof(path)))
			aheadWant(path, prio);
}

bool colLoad(const Room *room)
{
	lavaRectOn = false;
	width = room->width;
	height = room->height;
	stride = (width + 7) / 8;
	originX = room->origin_x;
	originY = room->origin_y;

	for (int i = 0; i < MAX_RECTS; i++)
		rects[i].used = false;
	colClearShapes();
	freeMask(&solid);
	freeMask(&semi);
	freeLayers();
	tiles = ldIs(room);
	if (tiles)
		return true;
	loadMask(&solid, solidPath(room));
	loadMask(&semi, room->semi_path);
	ice = loadLayer(0, room);
	invis = loadLayer(1, room);
	lava = loadLayer(2, room);
	puddle = loadLayer(3, room);
	return solid.index != NULL;
}

void colReloadMasks(const Room *room)
{
	freeMask(&solid);
	freeMask(&semi);
	loadMask(&solid, room->solid_path);
	loadMask(&semi, room->semi_path);
}

void colFree(void)
{
	freeMask(&solid);
	freeMask(&semi);
	freeLayers();
	tiles = false;
}

static bool test(const Mask *mask, float x, float y)
{
	int px = (int)floorf(x) + originX;
	int py = (int)floorf(y) + originY;

	if (!mask->index || px < 0 || py < 0 || px >= width || py >= height)
		return false;
	u16 n = mask->index[(py / BLK) * mask->bw + px / BLK];
	if (n < BLOCK_FIRST)
		return n == BLOCK_FULL;
	const u8 *b = mask->blocks + (n - BLOCK_FIRST) * BLK_BYTES;
	return b[(py % BLK) * (BLK / 8) + (px % BLK) / 8] & (0x80 >> (px & 7));
}

int colAddRect(float x0, float y0, float x1, float y1)
{
	for (int i = 0; i < MAX_RECTS; i++) {
		if (!rects[i].used) {
			rects[i].x0 = x0;
			rects[i].y0 = y0;
			rects[i].x1 = x1;
			rects[i].y1 = y1;
			rects[i].used = true;
			return i;
		}
	}
	return -1;
}

void colRemoveRect(int id)
{
	if (id >= 0 && id < MAX_RECTS)
		rects[id].used = false;
}

void colClearShapes(void)
{
	for (int i = 0; i < MAX_SHAPES; i++)
		shapes[i].used = false;
	shapeTop = 0;
}

int colAddShape(const void *mask, bool semi)
{
	for (int i = 0; i < MAX_SHAPES; i++) {
		if (!shapes[i].used) {
			shapes[i] = (Shape){ mask, true, false, semi, 0, 0, 1, 0, 1, 1, false, 0, 0, 0, 0 };
			if (i >= shapeTop)
				shapeTop = i + 1;
			return i;
		}
	}
	return -1;
}

int colAddIceShape(const void *mask)
{
	int id = colAddShape(mask, false);
	if (id >= 0)
		shapes[id].ice = true;
	return id;
}

void colSetShapeMask(int id, const void *mask)
{
	if (id >= 0 && id < MAX_SHAPES && shapes[id].used)
		shapes[id].mask = mask;
}

void colEnableShape(int id, bool on)
{
	if (id >= 0 && id < MAX_SHAPES)
		shapes[id].on = on;
}

void colPlaceShape(int id, float x, float y, float rot, float sx, float sy)
{
	if (id < 0 || id >= MAX_SHAPES)
		return;
	Shape *s = &shapes[id];
	s->x = x;
	s->y = y;
	s->cs = cosf(rot * (float)M_PI / 180);
	s->sn = sinf(rot * (float)M_PI / 180);
	s->sx = sx;
	s->sy = sy;
	s->on = true;
	// corners of the mask through the matrix
	const ShapeMask *m = s->mask;
	float cx[2] = { m->x * sx, (m->x + m->w) * sx }, cy[2] = { m->y * sy, (m->y + m->h) * sy };
	s->bx0 = s->by0 = INFINITY;
	s->bx1 = s->by1 = -INFINITY;
	for (int i = 0; i < 2; i++) {
		for (int j = 0; j < 2; j++) {
			float wx = x + cx[i] * s->cs - cy[j] * s->sn, wy = y + cx[i] * s->sn + cy[j] * s->cs;
			s->bx0 = fminf(s->bx0, wx);
			s->bx1 = fmaxf(s->bx1, wx);
			s->by0 = fminf(s->by0, wy);
			s->by1 = fmaxf(s->by1, wy);
		}
	}
}

static bool shapeTest(const Shape *s, float x, float y)
{
	if (!s->on || x < s->bx0 || x > s->bx1 || y < s->by0 || y > s->by1 || s->sx == 0 || s->sy == 0)
		return false;
	float dx = x - s->x, dy = y - s->y;
	float lx = (s->cs * dx + s->sn * dy) / s->sx, ly = (-s->sn * dx + s->cs * dy) / s->sy;
	const ShapeMask *m = s->mask;
	int px = (int)floorf(lx) - m->x, py = (int)floorf(ly) - m->y;
	if (px < 0 || py < 0 || px >= m->w || py >= m->h)
		return false;
	return m->bits[py * ((m->w + 7) / 8) + (px >> 3)] & (0x80 >> (px & 7));
}

bool colShapeHit(int id, float x, float y)
{
	return id >= 0 && id < MAX_SHAPES && shapes[id].used && shapeTest(&shapes[id], x, y);
}

bool colShapeBoxHit(int id, float x, float y)
{
	if (id < 0 || id >= MAX_SHAPES || !shapes[id].used || !shapes[id].on)
		return false;
	const Shape *s = &shapes[id];
	return x >= s->bx0 && x <= s->bx1 && y >= s->by0 && y <= s->by1;
}

static bool shapesAt(bool semi, float x, float y)
{
	for (int i = 0; i < shapeTop; i++)
		if (shapes[i].used && !shapes[i].ice && shapes[i].semi == semi && shapeTest(&shapes[i], x, y))
			return true;
	return false;
}

static bool inMask(const IceMask *k, float x, float y);

void colPassInvisible(bool on)
{
	passInvis = on;
}

bool colInvisible(float x, float y)
{
	return tiles ? ldInvisible(x, y) : inMask(invis, x, y);
}

bool colSolid(float x, float y)
{
	if (tiles && ldSolid(x, y, passInvis))
		return true;
	// invisground is part of Platforms: solid even where the exported mask left it
	// out (3-3's is a Blank Movieclip), but not for Mario with the vanish cap
	bool inv = inMask(invis, x, y);
	if (((test(&solid, x, y) || inv) && !(passInvis && inv)) || shapesAt(false, x, y))
		return true;
	// same pixel grid as the mask
	x = floorf(x);
	y = floorf(y);
	for (int i = 0; i < MAX_RECTS; i++)
		if (rects[i].used && x >= rects[i].x0 && x < rects[i].x1 && y >= rects[i].y0 && y < rects[i].y1)
			return true;
	return false;
}

static bool inMask(const IceMask *k, float x, float y)
{
	if (!k)
		return false;
	int px = (int)floorf(x) - k->x;
	int py = (int)floorf(y) - k->y;
	if (px < 0 || py < 0 || px >= k->w || py >= k->h)
		return false;
	return k->bits[py * ((k->w + 7) / 8) + (px >> 3)] & (0x80 >> (px & 7));
}

bool colIce(float x, float y)
{
	if (tiles ? ldIce(x, y) : inMask(ice, x, y))
		return true;
	for (int i = 0; i < shapeTop; i++)
		if (shapes[i].used && shapes[i].ice && shapeTest(&shapes[i], x, y))
			return true;
	return false;
}

bool colPuddle(float x, float y)
{
	return inMask(puddle, x, y);
}

void colSetLavaRect(bool on, float x0, float y0, float x1, float y1)
{
	lavaRectOn = on;
	lavaRect[0] = x0;
	lavaRect[1] = y0;
	lavaRect[2] = x1;
	lavaRect[3] = y1;
}

bool colLava(float x, float y)
{
	if (lavaRectOn && x >= lavaRect[0] && x < lavaRect[2] && y >= lavaRect[1] && y < lavaRect[3])
		return true;
	return tiles ? ldLava(x, y) : inMask(lava, x, y);
}

bool colSemi(float x, float y)
{
	return (tiles ? ldSemi(x, y) : test(&semi, x, y)) || shapesAt(true, x, y);
}
