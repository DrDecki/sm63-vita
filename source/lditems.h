#ifndef LDITEMS_H
#define LDITEMS_H

#include <stdint.h>
#include "room.h"

// Level Designer items drawn as they are ("LD - Main Item", tools/export_lditems.py)
enum { LDI_BACK, LDI_FRONT_BACK, LDI_FRONT }; // BackGFX, under FrontGFX's tiles, over them
enum { LDI_SEMI = 1,                          // its ground is in BPlatforms, else in Platforms
       LDI_ODD = 2 };                         // image is in romfs:/gfx/ldodd.t3x
typedef struct {
	uint8_t type;
	int8_t image;        // in romfs:/gfx/lditems.t3x, -1: none
	int16_t x, y, w, h;  // the picture from the item's origin
	uint8_t layer, flags;
	const void *mask;    // ShapeMask (platform_masks.h), NULL: no ground
} LdItemInfo;
extern const LdItemInfo ldItemInfo[];
extern const int ldItemInfoCount;
// the pictures of the other types, for items whose type is oddly written ("05"):
// they do nothing in the original, which only finds their frame
extern const LdItemInfo ldOddInfo[];
extern const int ldOddInfoCount;

// each type's box in the palette, in romfs:/gfx/ldicons.t3x (32x32), -1: none
#define LDI_TYPES 146
extern const int8_t ldIcons[LDI_TYPES];

// background 12's "LD-CastleLavaCloseBG", which no room has
extern const RoomBackground ldLavaBackground;

#endif
