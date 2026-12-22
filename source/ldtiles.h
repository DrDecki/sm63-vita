#ifndef LDTILES_H
#define LDTILES_H

#include <stdint.h>

// The Level Designer's tiles (tools/export_ldtiles.py): a 32x32 square each,
// numbered 100 (empty) to 760 as in the codes.
#define LD_TILE_FIRST 100
#define LD_TILE_LAST 760
#define LD_TILE 32
#define LD_TILE_SHEETS 5

enum {
	LDT_BACK = 1,    // drawn behind Mario (BackGFX), else in front (FrontGFX)
	LDT_ICE = 2,     // its square is ice
	LDT_LAVA = 4,    // its square is lava
	LDT_BOX = 8,     // a breakable box (BreakableBox), not a tile
	LDT_CANNON = 16, // a cannon (CannonClip)
	LDT_INVIS = 32,  // ground the vanish cap goes through (Platforms.invisground)
	LDT_SWITCH = 64, // there only while a switch's timer runs (LDSwitchControlledBlock)
};

typedef struct {
	int8_t sheet;        // romfs:/gfx/ldtiles<sheet>.t3x, -1: no picture
	int16_t image;       // in that sheet
	int8_t x, y;         // the picture's top-left from the square's middle
	uint16_t solid, semi; // ldTileMasks[]: 0 is empty
	uint8_t flags;
} LdTileInfo;

extern const uint32_t ldTileMasks[][32]; // a row of 32 bits each, the left pixel highest
extern const LdTileInfo ldTileInfo[LD_TILE_LAST - LD_TILE_FIRST + 1];

static inline const LdTileInfo *ldTileOf(int n)
{
	if (n < LD_TILE_FIRST || n > LD_TILE_LAST)
		n = LD_TILE_FIRST;
	return &ldTileInfo[n - LD_TILE_FIRST];
}

// is pixel (x, y) of tile n's square (0..31) in its solid or semi-solid mask
static inline int ldTileHit(int n, int x, int y, int semi)
{
	const LdTileInfo *t = ldTileOf(n);
	int m = semi ? t->semi : t->solid;
	if (!m || x < 0 || y < 0 || x >= LD_TILE || y >= LD_TILE)
		return 0;
	return (ldTileMasks[m][y] >> (31 - x)) & 1;
}

#endif
