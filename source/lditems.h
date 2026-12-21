#ifndef LDITEMS_H
#define LDITEMS_H

#include <stdint.h>
#include "room.h"

// Level Designer items drawn as they are ("LD - Main Item", tools/export_lditems.py)
enum { LDI_BACK, LDI_FRONT_BACK, LDI_FRONT }; // BackGFX, under FrontGFX's tiles, over them
enum { LDI_SEMI = 1 };                        // its ground is in BPlatforms, else in Platforms
typedef struct {
	uint8_t type;
	int8_t image;        // in romfs:/gfx/lditems.t3x, -1: none
	int16_t x, y, w, h;  // the picture from the item's origin
	uint8_t layer, flags;
	const void *mask;    // ShapeMask (platform_masks.h), NULL: no ground
} LdItemInfo;
extern const LdItemInfo ldItemInfo[];
extern const int ldItemInfoCount;

// background 12's "LD-CastleLavaCloseBG", which no room has
extern const RoomBackground ldLavaBackground;

#endif
