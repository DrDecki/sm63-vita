// Made by tools/export_ice.py, do not edit
#include "ice.h"

// the bits are romfs:/col/ice_<room>.bin, read with the room (collision.c)
const IceMask ice_masks[] = {
	{"8-E1-1", 1639, -20, 47, 56, NULL},
	{"M1-2", -1511, -315, 95, 185, NULL},
	{"2-1", -1179, -248, 2836, 1499, NULL},
	{"2-2", 9, -728, 295, 1254, NULL},
	{"2-2A", 131, 7, 1297, 585, NULL},
	{"2-3", 333, -691, 813, 741, NULL},
	{"2-4", -1883, -553, 1838, 1014, NULL},
	{"C-7", 424, -81, 109, 130, NULL},
	{"7-2", 210, -1061, 1820, 717, NULL},
	{"7-5", -1323, -1047, 672, 463, NULL},
	{"9-04", 643, -769, 3947, 962, NULL},
	{"8-2", -137, -250, 270, 123, NULL},
	{"8-6", -151, 59, 1793, 943, NULL},
	{"M3-1", -866, -100, 95, 234, NULL},
	{"8-E5-3", 146, -62, 1752, 490, NULL},
	{"K-2", -8, -931, 887, 1294, NULL},
};

const int ice_mask_count = 16;
