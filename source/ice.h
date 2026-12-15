#ifndef ICE_H
#define ICE_H

#include <stddef.h>

// A room's "Ice" layer: rows of (w + 7) / 8 bytes, MSB first, with its
// top-left corner at (x, y) in the ActionScript coordinates. The tables have no
// bits: they are in romfs:/col/<layer>_<room>.bin (the room's id in lower case,
// '-' as '_'), read with the room (collision.c)
typedef struct {
	const char *room;
	int x, y, w, h;
	const unsigned char *bits;
} IceMask;

extern const IceMask ice_masks[];
extern const int ice_mask_count;
// the same for the "Puddle" layer (puddle_table.c)
extern const IceMask puddle_masks[];
extern const int puddle_mask_count;
// and the "invisground" clip in the "Platforms" layer (invis_table.c): solid, but
// not for Mario with the vanish cap
extern const IceMask invis_masks[];
extern const int invis_mask_count;
// and the "Lava" layer (lava_table.c): Mario is burnt and thrown up
extern const IceMask lava_masks[];
extern const int lava_mask_count;

#endif
