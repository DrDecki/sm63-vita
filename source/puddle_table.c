// Made by tools/export_ice.py, do not edit
#include "ice.h"

// the bits are romfs:/col/puddle_<room>.bin, read with the room (collision.c)
const IceMask puddle_masks[] = {
	{"M1-1", 1702, 123, 125, 16, NULL},
	{"4-10", -3009, 185, 4219, 69, NULL},
	{"M2-1", -177, 422, 1343, 20, NULL},
	{"M2-2", -1074, 422, 1343, 87, NULL},
};

const int puddle_mask_count = 4;
