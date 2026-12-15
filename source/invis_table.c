// Made by tools/export_ice.py, do not edit
#include "ice.h"

// the bits are romfs:/col/invis_<room>.bin, read with the room (collision.c)
const IceMask invis_masks[] = {
	{"2-5", -518, -361, 2087, 856, NULL},
	{"3-3", 793, -90, 15, 156, NULL},
	{"6-5", -839, 580, 1430, 399, NULL},
	{"M1-1", 707, -469, 910, 570, NULL},
	{"4-2", -98, -779, 196, 118, NULL},
	{"4-7", 254, -475, 694, 208, NULL},
	{"4-8", -964, -420, 1928, 157, NULL},
	{"9-03-2", 631, -495, 441, 136, NULL},
	{"8-2", -32, -232, 64, 64, NULL},
	{"8-4", 1047, -254, 213, 149, NULL},
	{"8-6", 835, 894, 105, 47, NULL},
	{"M2-3", -1984, 122, 963, 1043, NULL},
	{"M2-2", -661, 324, 133, 71, NULL},
	{"K-1", -123, -96, 2652, 264, NULL},
};

const int invis_mask_count = 14;
