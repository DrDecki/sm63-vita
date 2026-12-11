#ifndef ROOM_H
#define ROOM_H

#include <string.h>

enum { LAYER_BACK, LAYER_FRONT };

typedef enum {
	ENT_COIN,
	ENT_RED_COIN,
	ENT_STAR_COIN,
	ENT_SHINE,
	ENT_GOOMBA,
	ENT_BOBOMB,
	ENT_ENEMY,          // any other enemy
	ENT_SIGN,
	ENT_BOX,            // breakable box
	ENT_BOTTLE,         // small water bottle
	ENT_NOZZLE_BOX,     // the hover nozzle's box
	ENT_TURBO_BOX,      // the Turbo nozzle's box, locked for now
	ENT_TIPPING_LOG, ENT_MOVING_GREEN, ENT_GREEN_CIRCLE, ENT_TOUCH_GREEN, ENT_ROT_BLOCK, ENT_FALLING_LOG,
	ENT_KOOPA, ENT_GOONIE, ENT_SHYGUY, ENT_BUTTERFLY, ENT_KING_BOBOMB,
	ENT_CANNON, ENT_CANNON_PL, ENT_BLUE_COIN, ENT_SILVER_STAR, ENT_HEART, ENT_ROCKET_BOX, ENT_CAMERA_BOX,
	ENT_BOWLING, ENT_RAINBOW_STAR,
	ENT_WATERFALL,      // Tall Tall Mountain's waterfalls (minifx.c)
	ENT_SLING,          // "Sling Star BackGFX" (sling.c); its FrontGFX half stays ENT_OTHER
	ENT_TOAD,           // "Toad Main Clip" (toads.c)
	ENT_DOOR,           // "Main Door Clip" (doors.c)
	ENT_STAR_DOOR,      // "Star Door" (doors.c; the closed door is in the tiles)
	ENT_CHEEP,          // "Cheep Cheep Code" (cheeps.c)
	ENT_ONE_UP,         // "1 Up Code" (oneup.c)
	ENT_FLIPPING_PL,    // "Flipping PL" (platforms.c)
	ENT_SAND, ENT_SAND2, // M1-2's "Sand Clip" and "Sand Clip 2" (minifx.c)
	ENT_BULLY, ENT_BIG_BULLY, // "Bully Code", "Big Bully Code" (trap.c)
	ENT_THWOMP,         // "Thwomp Clip" (trap.c)
	ENT_THWOMP_PATH,    // "8-E2-1 Thwomp Elevator Path" (trap.c)
	ENT_BULLET_LAUNCHER, // "Golden Bullet Bill Launcher" (trap.c)
	ENT_BOWSER,         // "Bowser Code" (bowser.c)
	ENT_TRAP_BOMB,      // "Bowsers Trap Bomb" (bowser.c)
	ENT_PENGUIN,        // "Penguin Code" (trap.c)
	ENT_SWITCH,         // "Switch" (trap.c, 2-2A's)
	ENT_WATER_BOTTLE,   // "Water Bottle Clip" (trap.c)
	ENT_TRIANGLES,      // "2-3 Triangles" (trap.c)
	ENT_WATER_PL,       // "Water PL" (hazy.c, 3-3's)
	ENT_BOO,            // "Ghost Code" (mansion.c)
	ENT_KING_BOO,       // "King Boo Code" (mansion.c)
	ENT_BOO_KEY,        // "4-Boo's Key" (mansion.c)
	ENT_CAP_ARROW,      // "Invis Cap Arrows", "Metal Cap Arrows" (mansion.c)
	ENT_SNAP_BOOK,      // "Snapping Book" (mansion.c, 4-11's)
	ENT_FLAME_TOWER,    // "Flame Tower Clip" (lavaland.c)
	ENT_SINK_PL,        // "Sinking Lava Platform Code" (lavaland.c)
	ENT_SKELETON,       // "Skeleton Goonie Code" (lavaland.c)
	ENT_BLAST_CANNON,   // "Enemy Blast Cannon" (lavaland.c)
	ENT_BLARG,          // "Blarg Clip" (lavaland.c)
	ENT_LAVA_RAY,       // "5-1 Lava FG Ray": the red glow over the lava (lavaland.c)
	ENT_ROT_TRIANGLE,   // "Rotating Triangle" (rainbow.c)
	ENT_FALLING_BLOCK,  // "Falling Block" (rainbow.c)
	ENT_SWING_SHIP,     // "Swinging Ship Platforms" (rainbow.c)
	ENT_BOBBING_PL,     // "8-1 Bobbing PL" (kamek.c)
	ENT_BOBBING_POLE,   // "8-1 Bobbing Pole" (kamek.c)
	ENT_BIG_DOOR,       // "8-Front Door Animation": Bowser's castle's doors (doors.c)
	ENT_KEY8,           // "8-Bowsers Keys", lvl8keyA to D (castle8.c)
	ENT_CANNON_LOCK,    // "8-2LockedCannonGFX": the locks on 8-2's cannon (castle8.c)
	ENT_DIP_PL,         // "Triangle Dipping PL" (castle8.c)
	ENT_METEOR8,        // "8-Randomized Metoer": a meteor falling on Mario (meteor8.c)
	ENT_PENDULUM,       // "Pendulum Code" (C-12, M3-1): castlefx.c
	ENT_PENDULUM_ARROW, // "Pendulum Arrow" (M3-3): a clock hand going round, castlefx.c
	ENT_SOUNDFX,        // "Sound FX Clip": a sound heard near it, looping (ambient.c)
	ENT_CONVEYOR,       // "Conveyor Belt Top Repeat" 64 Px / (Small) 8 Px (M3-2, M3-3): conveyor.c
	ENT_ZONE,
	ENT_OTHER,
} EntityKind;

// 256x256 piece of scenery, loaded from romfs:/gfx/<name>.t3x
typedef struct {
	const char *name;
	int x, y;
	int layer;
} RoomTile;

typedef struct {
	EntityKind kind;
	int x, y;
	// signs: the message, or "@" and the picture's name; boxes: what's inside;
	// others: their onClipEvent(load) settings, "name=value;..." (see params.h)
	const char *text;
	float m[4];         // a, b, c, d of the placement, all 0 for none (no scale or turn)
} RoomEntity;

typedef enum {
	WARP_ZONE,   // invisible "warpN" zone: Mario goes through when his feet touch it
	WARP_DOOR,   // a door (doorplace): Up in front of it, on the ground
} WarpKind;

// what is relative to where Mario was, eg "2000+(_root.Course.Char._x-_root.Course.CamEdge._x)"
enum { REL_CAM_X = 1, REL_CAM_Y = 2, REL_X = 4, REL_Y = 8,
       REL_X_Y = 16 };  // the relative x added to y (6-2's warp4: -1400+(Char._x-CamEdge._x))
// extra condition on the zone
enum { WARP_RISING = 1,     // only while Mario isn't falling (yspeed <= 0)
       WARP_MUSIC = 2,      // the room's music starts over (resetmusic)
       WARP_PIPE = 4,       // a door with walk = "warppipe": Down on top of it
       WARP_STAR = 8,       // only once the Shine (flags >> 8) is got: _root.Star[n] == true
       WARP_NO_NOZZLE = 16,  // Fluddpow = "" before it (5-7 to 5-9)
       WARP_UP = 32,         // only while Mario goes up (yspeed < 0)
       WARP_DOWN = 64,       // only while Mario falls (yspeed > 0)
       WARP_GATED = 128 };   // only once it's there: 8-12's after the Clown Car (lvl8keyE), C-13's pipe with BowserKey3

// A way out of a room: _root.changecourse(in, room, camX, camY, x, y)
typedef struct {
	WarpKind kind;
	int x0, y0, x1, y1;         // the zone, in pixels from the room's top-left corner
	const char *room;           // where it leads
	const char *out, *in;       // transitions played before and after (see transitions.h)
	float camX, camY;           // where the view starts, and Mario, in the ActionScript
	float x, y;                 // coordinates of the room it leads to
	int rel;
	int flags;
	float minX, maxX;           // X = Math.max(minX, Math.min(maxX, X)) on the relative x, when not both 0
} RoomWarp;

// A parallax background: a clip drawn behind the room, which follows the view
// by a fraction of its moves. Tiles are placed from its top-left corner,
// where the clip's origin is at (origin_x, origin_y).
typedef struct {
	const char *id;
	int origin_x, origin_y;
	const RoomTile *tiles;
	int tile_count;
} RoomBackground;

// _root[room + "FarBackground"], "Background", "MidBackground", "CloseBackground"
// an object that only shows up once a Switch is pressed (2-2A's BackGFX frame 3)
#define ENTITY_SWITCHED(e) ((e)->text && strstr((e)->text, "switch=1"))

enum { BG_FAR, BG_BACK, BG_MID, BG_CLOSE, BG_COUNT };

// Positions are in pixels from the top-left corner of the room.
// origin_x/origin_y is where (0, 0) is in the original ActionScript code.
typedef struct {
	const char *id;
	int width, height;
	int origin_x, origin_y;
	const char *solid_path; // collision masks, see tools/export_rooms.py
	const char *semi_path;
	const RoomTile *tiles;
	int tile_count;
	const RoomEntity *entities;
	int entity_count;
	const RoomWarp *warps;
	int warp_count;
	const RoomBackground *backgrounds[BG_COUNT]; // NULL when the room has none
} Room;

#endif
