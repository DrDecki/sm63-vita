// The paintings of Peach's Castle. Each one is a clip with an invisible "box"
// at its foot: standing in it on the ground with Up held makes Mario jump in
// (attackFrame "Painting"); on the clip's frame 99, gotoCourseSelect(n).

#include <math.h>
#include <string.h>
#include "castle.h"
#include "camera.h"
#include "world.h"
#include "doors.h"
#include "music.h"
#include "sfx.h"
#include "signs.h"
#include "cinema.h"
#include "game.h"
#include "params.h"

typedef struct {
	const char *room;
	float x, y;      // the box, in the room's coordinates
	float halfW;
	int course;
	float clipX, clipY;  // the painting clip: _root.Camcenter while Mario jumps in
	float fx0, fy0, fx1, fy1; // its white flash, frames 30 to 40
	int need;        // _root.TotalStars needed (9-01 Painting: 1)
	int key2;        // 1: only without BowserKey2, 2: only with it (C-2 Back GFX frame 3)
	bool round;      // the flash is the ellipse in (fx0, fy0, fx1, fy1)
} Painting;

// "1- Painting" at (-168, -66.1), scale 0.75, its box at (-0.75, 89.8) in it
static const Painting paintings[] = {
	{ "C-2", -168.6f, 1.25f, 30, 1, -168, -66.1f, -223, -106, -111, -11, 0, 1 },
	// with BowserKey2 (C-2 Back GFX, frame 3), the painting is 10 px to the left
	{ "C-2", -178.6f, 1.25f, 30, 1, -178, -66.1f, -233, -106, -121, -11, 0, 2 },
	// "M1 Painting Clip" (Sinking Sand Land) at (154.5, -61.95), its box at (-0.5, 67) in it:
	// gotoMiniCourseSelect(1), Playinglevel = 9
	{ "C-3", 154.0f, 5.05f, 27, 9, 154.5f, -61.95f, 108.5f, -76.6f, 199.5f, -8.6f },
	// "2- Painting" (Snowman's Land) at (-262.95, -20.95) in C-2-2, its box at
	// (-0.5, 77) scaled 0.944 x 0.637: gotoCourseSelect(2)
	{ "C-2-2", -263.45f, 56.05f, 25.5f, 2, -262.95f, -20.95f, -317.95f, -65.95f, -207.95f, 44.05f },
	// "3-Painting" (Hazy Maze Cave) at (-435.05, -13.45) in C-7, its box at
	// (-0.5, 67) scaled 0.944 x 0.6375: gotoCourseSelect(3); "3-Picture" flashes
	{ "C-7", -435.55f, 53.55f, 25.5f, 3, -435.05f, -13.45f, -485.05f, -60.45f, -387.05f, 40.55f },
	// "Tall Tall Mountian Painting" at (135.45, -73.7) in C-10, its box at (-0.5, 77)
	// scaled 0.944 x 0.6375: gotoCourseSelect(6)
	{ "C-10", 134.95f, 3.3f, 25.5f, 6, 135.45f, -73.7f, 84.15f, -100.75f, 188.15f, -18.75f },
	// "Lethal Lava Land Painting" at (-338.95, -74.7) in C-10, its box at (-0.5, 77)
	// scaled 0.944 x 0.637: gotoCourseSelect(5); "5-Picture" flashes
	{ "C-10", -339.45f, 2.3f, 25.5f, 5, -338.95f, -74.7f, -377.95f, -101.7f, -295.95f, -19.7f },
	// "4- Painting" (Boo's Mansion) at (331.6, -70.65) in C-8, its box at (-0.5, 67)
	// scaled 0.944 x 0.637: gotoCourseSelect(4); "4-Picture" flashes
	{ "C-8", 331.1f, -3.65f, 25.5f, 4, 331.6f, -70.65f, 282.6f, -117.65f, 380.6f, 23.35f },
	// "Raibow Ride Picture" at (-679.15, -155.15) in C-12, its box at (-0.5, 77)
	// scaled 0.944 x 0.637: gotoCourseSelect(7); "7-Picture" (at (0.7, 19.95)) flashes
	{ "C-12", -679.65f, -78.15f, 25.5f, 7, -679.15f, -155.15f, -720.45f, -168.2f, -637.45f, -104.2f },
	// "9-01 Painting" (Secret of the Mushroom), above the door of C-9, twice in
	// C-1's BackGFX, at (0.5, -806.05) and (1, -289.45), its box at (-0.5, 54)
	// scaled 0.472 x 0.6375; only with TotalStars >= 1. Frame 99: Starnamenum =
	// 44, StartNewCourse("9-01"), no star select
	{ "C-1", 0.0f, -752.05f, 13.3f, PAINTING_DIRECT + 44, 0.5f, -806.05f, -44.5f, -851.0f, 45.5f, -761.0f, 1 },
	{ "C-1", 0.5f, -235.45f, 13.3f, PAINTING_DIRECT + 44, 1.0f, -289.45f, -44.0f, -334.0f, 46.0f, -244.0f, 1 },
	// "9-02 Secret Painting" (Tropical Island) at (126.85, -84.3) in C-3-2, its
	// box at (-0.75, 89.8) scaled 1.416: Starnamenum = 45, StartNewCourse("9-02")
	{ "C-3-2", 126.1f, 5.5f, 40, PAINTING_DIRECT + 45, 126.85f, -84.3f, 71.85f, -129.3f, 181.85f, -19.3f },
	// "6-Painting" (Tick Tock Clock), the face of C-12's clock, at (151.9, -129.7),
	// its box at (-0.5, 42) scaled 0.944 x 0.6375 (a Blank Movieclip is 53 x 16, so
	// 50 x 10 from its top left): gotoMiniCourseSelect(3), Playinglevel = 11. No
	// condition. "6- Picture" (the round face, radius 31.5 at (0, 5.35)) flashes
	// "M2-Painting" (Wet-Dry World) at (552.95, -82.1) in C-8, its box at (-0.5, 67)
	// scaled 0.944 x 0.637: gotoMiniCourseSelect(2), Playinglevel = 10. "M2-Picture"
	// (at (0, 20)) flashes
	{ "C-8", 552.45f, -15.1f, 25.0f, 10, 552.95f, -82.1f, 514.95f, -111.1f, 590.95f, -33.1f },
	// "Level Designer Painting Entrance" (C-4's Level Designer Room), three of them,
	// their box at (-0.75, 61.8) scaled 1.416 x 0.956: StartLevelDesigner(num). They
	// ask for nothing: the room's door takes 5 Star Coins
	{ "C-4", 147.05f, -59.45f, 37.5f, PAINTING_LEVELS, 147.8f, -121.25f, 116.65f, -153.25f, 180.4f, -89.5f },
	{ "C-4", 277.05f, -59.45f, 37.5f, PAINTING_LEVELS, 277.8f, -121.25f, 246.65f, -153.25f, 310.4f, -89.5f },
	{ "C-4", 407.05f, -59.45f, 37.5f, PAINTING_LEVELS, 407.8f, -121.25f, 376.65f, -153.25f, 440.4f, -89.5f },
	{ "C-12", 151.4f, -87.7f, 25.0f, 11, 151.9f, -129.7f, 120.4f, -155.85f, 183.4f, -92.85f, 0, 0, true },
};

// _root.PaintingPosition[n]: where Mario lands when he comes back with a star
static const struct { const char *room; float x, y; } positions[] = {
	{ "C-1", 0, -80 }, { "C-2", -160, -66 }, { "C-2-2", -262, 0 }, { "C-7", -435, 20 }, { "C-8", 331, -70 },
	{ "C-10", -338, -50 }, { "C-10", 137, -50 }, { "C-12", -680, -130 }, { "C-13", 943, -287 },
	{ "C-3", 154, -35 }, { "C-8", 553, -65 }, { "C-12", 155, -115 },
};

// a locked door's message: ticks since it opened, -2 down once it closes, -1 none
static int lockTicks = -1;
static const Painting *active;
static int frame;        // the painting clip's frame: play() from 1, gotoCourseSelect at 99
static int marioFrame;   // "Mario (none) Painting"
static int whiteout;     // _root.Whiteout(), from Mario's frame 67
static float zoomCount; // how fast _root.CameraZoom grows (camera.c)
// the castle's music waits for the end of "mario-goodnews" (asked for: in the
// original, PlayMusicAndIntro starts it as soon as the message is closed)
static bool musicAfterNews;

void castleReset(void)
{
	if (lockTicks != -1)
		game.playpause = false;
	lockTicks = -1;
	active = NULL;
	frame = 0;
	marioFrame = -1;
	whiteout = -1;
	zoomCount = 0;
}

bool castlePainting(void)
{
	return active != NULL;
}

int castlePaintingCourse(void)
{
	return active ? active->course : 0;
}

int castleMarioFrame(void)
{
	return active ? marioFrame : -1;
}

static void marioScript(void)
{
	// Mario (none) Painting: 23 PaintingSound(), 29 the zoom grows, 54 it slows down, 67 Whiteout(); stop()
	if (marioFrame == 23) {
		musicStop();
		sfxPlay(SFX_ENTER_PAINTING);
	}
	if (marioFrame >= 29) {
		zoomCount = marioFrame >= 54 ? fmaxf(zoomCount - 0.5f, 0) : fminf(zoomCount + 0.5f, 7);
		cameraSetZoom(fminf(cameraZoomTarget() + zoomCount, 200)); // _root.Maxzoomin = 200
	}
	if (marioFrame == 67 && whiteout < 0)
		whiteout = 0;
}

// a painting Mario can jump into from where he stands
static const Painting *paintingAt(const Room *r, const Mario *m)
{
	for (unsigned i = 0; r && i < sizeof(paintings) / sizeof(paintings[0]); i++) {
		const Painting *p = &paintings[i];
		if (!strcmp(r->id, p->room) && fabsf(m->x - p->x) <= p->halfW && fabsf(m->y - p->y) <= 30 &&
		    game.shines >= p->need && (!p->key2 || (p->key2 == 2) == game.bowserKey2))
			return p;
	}
	return NULL;
}

bool castlePaintingHere(const Mario *m)
{
	return paintingAt(worldRoom(), m) != NULL;
}

int castleUpdate(Mario *m, bool up)
{
	if (musicAfterNews && !sfxPlaying(SFX_GOOD_NEWS)) {
		musicAfterNews = false;
		musicPlayRoom(worldRoom()->id);
	}
	if (active) {
		m->xspeed = 0;
		if (m->yspeed < 0)
			m->yspeed = 0;
		marioFrame = doorsMarioNext(MARIO_ANIM_PAINTING, marioFrame, m->fludd != FLUDD_NONE);
		marioScript();
		if (whiteout >= 0)
			whiteout++;
		if (++frame >= 99) {
			int c = active->course;
			castleReset();
			return c;
		}
		return 0;
	}
	const Room *r = worldRoom();
	if (!r || !up || m->air || m->action != ACT_NONE)
		return 0;
	const Painting *p = paintingAt(r, m);
	if (p) {
		active = p;
		frame = 1;
		marioFrame = 0;
		m->xspeed = 0;
		return 0;
	}
	return 0;
}

bool castleCamera(float *x, float *y)
{
	if (!active)
		return false;
	*x = active->clipX;
	*y = active->clipY;
	return true;
}

float castleWhiteout(void)
{
	// "Whiteout": alpha from 0.1 to 1, eased in, over 31 frames
	if (!active || whiteout < 0)
		return 0;
	float t = fminf(whiteout / 30.0f, 1);
	return 0.1f + 0.9f * t * t;
}

void castleDrawFlash(float camX, float camY, bool live)
{
	// the painting's white flash: alpha 0 at frame 30, 0.75 at 35, 0 at 40.
	// Over the paintings castlefx.c draws (Wet-Dry World's, the clock's face)
	// it comes after them (live), the others are in the room's tiles
	if (!active || frame <= 30 || frame >= 40 || (active->course == 10 || active->course == 11 || active->course == PAINTING_LEVELS) != live)
		return;
	float a = frame <= 35 ? (frame - 30) / 5.0f : (40 - frame) / 5.0f;
	const Painting *p = active;
	u32 c = C2D_Color32(255, 255, 255, (u8)(a * 0.75f * 255));
	if (p->round)
		C2D_DrawEllipseSolid(p->fx0 - camX, p->fy0 - camY, 0.5f, p->fx1 - p->fx0, p->fy1 - p->fy0, c);
	else
		C2D_DrawRectSolid(p->fx0 - camX, p->fy0 - camY, 0.5f, p->fx1 - p->fx0, p->fy1 - p->fy0, c);
}

const char *castleDirectRoom(int course)
{
	switch (course - PAINTING_DIRECT) {
	case 44: return "9-01";
	case 45: return "9-02";
	default: return NULL;
	}
}

void castlePaintingPosition(int course, const char **room, float *x, float *y)
{
	if (course < 0 || course >= (int)(sizeof(positions) / sizeof(positions[0])))
		course = 0;
	*room = positions[course].room;
	*x = positions[course].x;
	*y = positions[course].y;
}

// The castle's locked doors: their onClipEvent(load) sets "removelock" when
// the player has enough, and "doorlockfunction" says why it's shut. Matched by
// doorplace and dooropenarray (-1: none), as both sets of doors in C-1 have one.
typedef enum { NEED_SHINES, NEED_STAR_COINS, NEED_KEY1, NEED_KEY2, NEED_STAR, NEED_KEY1_STAR, NEED_SHINES_MARIO, NEED_NEVER } Need; // NEED_KEY1/2: _root.BowserKey1/2, NEED_STAR: _root.Star[count], NEED_KEY1_STAR: both
static const struct {
	const char *place;
	int array;
	Need need;
	int count;
	const char *text;
} lockedDoors[] = {
	// outside, in the moat: _root.Star[50] (9-07, the green Shine) and BowserKey1
	{ "C-8-3", 9, NEED_KEY1_STAR, 50, "This door is locked!" },
	// C-1
	{ "C-5-1", -1, NEED_SHINES, 8, "You need a total of 8 Shine Sprites to unlock this door!" },
	{ "C-5-1", 3, NEED_SHINES, 8, "You need a total of 8 Shine Sprites to unlock this door!" },
	{ "C-4-1", -1, NEED_STAR_COINS, 5, "You need a total of 5 Star Coins (Star COINS, not Shine Sprites) to unlock this door!" },
	{ "C-4-1", 6, NEED_STAR_COINS, 5, "You need a total of 5 Star Coins (Star COINS, not Shine Sprites) to unlock this door!" },
	{ "C-2-1", 0, NEED_SHINES, 1, "This door is locked.  You need 1 Shine Sprite to open it." },
	{ "C-3-1", 1, NEED_SHINES, 2, "You need a total of 2 Shines Sprites to unlock this door!" },
	{ "C-2-2", -1, NEED_SHINES, 3, "You need a total of 3 Shines Sprites to unlock this door!" },
	{ "C-2-2", 2, NEED_SHINES, 3, "You need a total of 3 Shines Sprites to unlock this door!" },
	{ "C-3-2", -1, NEED_SHINES, 2, "You need a total of 2 Shines Sprites to unlock this door!" },
	{ "C-3-2", 5, NEED_SHINES, 5, "You need a total of 5 Shines Sprites to unlock this door!" },
	// BowserKey2
	{ "C-9-1", -1, NEED_KEY2, 0, "This door is locked; you need a key from Bowser to open it!" },
	{ "C-9-1", 4, NEED_KEY2, 0, "This door is locked; you need a key from Bowser to open it!" },
	// C-4 (Star Coins)
	{ "C-4-L", -1, NEED_STAR_COINS, 32, "You need a total of 32 Star Coins (Star COINS, not Shine Sprites) to unlock this door!" },
	{ "C-4-SC1", -1, NEED_STAR_COINS, 16, "You need a total of 16 Star Coins (Star COINS, not Shine Sprites) to unlock this door!" },
	{ "C-4-SC2", -1, NEED_STAR_COINS, 48, "You need a total of 48 Star Coins (Star COINS, not Shine Sprites) to unlock this door!" },
	{ "C-MR", -1, NEED_STAR_COINS, 64, "You need a total of 64 Star Coins (Star COINS, not Shine Sprites) to unlock this door!" },
	// C-6: BowserKey1 for C-7-1
	{ "C-7-1", 8, NEED_KEY1, 0, "This door is locked; you need a key from Bowser to open it!" },
	{ "C-O-1", 7, NEED_SHINES, 10, "The back door is locked, you need 10 Shine Sprites to unlock it." },
	// C-7: _root.Star[50], the green Shine
	{ "C-8-1", 9, NEED_STAR, 50, "This door won't open with just any number of Shine Sprites....  You'll need a <i>special</i> Shine Sprite to get through" },
	// C-8
	{ "C-7-3", 10, NEED_SHINES, 20, "You need a total of 20 Shine Sprites to unlock this door!" },
	// C-10 (C-12-1: _root.Star[51], the red Shine)
	{ "C-11-1", 11, NEED_SHINES, 24, "You need a total of 24 Shine Sprites to unlock this door!" },
	{ "C-12-1", 12, NEED_STAR, 51, "You need a special <b>Red Shine Sprite</b> to open this door!" },
	// C-12: 32 Shines and playing as Mario ("Your are not my Rival!  Go Away and
	// bring Mario!" for Luigi with 32 Shines: CurrentPlayer !== "Mario")
	{ "C-13-1", -1, NEED_SHINES_MARIO, 32, "You need a total of 32 Shine Sprites to unlock this door" },
	// 2-2A: the house's door, no doorplace (its Bowser laugh is commented out)
	{ "", -1, NEED_NEVER, 0, "The door is locked.  You can't get in..." },
};

static float lockX;

// Boo's Mansion's locked doors: their settings are under "if (_root.Starnum == 1)"
// (left out by the export) or come with no doorplace. By the clip's place in the
// room. star: locked for that star only (0: always); key: 1 lvl4keyA, 2 lvl4keyB
// opens it ("openwithkey": Mario unlocks it every time); lock: keytype - 1.
static const struct {
	const char *room;
	float x, y;
	int star, key, lock;
	const char *text;
} mansionDoors[] = {
	{ "4-1", 996.4f, -1029.85f, 0, 0, -1, "From the other side of this door, you can almost hear the sound of a Shine Sprite..." },
	{ "4-1", 974.65f, -1029.85f, 0, 0, -1, "From the other side of this door, you can almost hear the sound of a Shine Sprite..." },
	{ "4-2", 250, -15.2f, 1, 1, 0, "This Door is Locked! Maybe there's a key somewhere nearby" },
	{ "4-2", -400, -15.2f, 1, 0, 6, "This Door is Locked!" },
	{ "4-2", -400, -371.75f, 1, 2, 0, "This Door is also Locked! There should be another Key somewhere here." },
	{ "4-3", -200, -1783.9f, 0, 0, -1, "There is no other side to this door, so it won't open!" },
	{ "4-4", -1285.55f, 6.45f, 1, 0, 0, "A Ghostly Green light glows from the other side of the door, but the door won't open." },
	{ "4-4", -100, -1787.9f, 0, 0, -1, "There is no other side to this door, so it won't open!" },
	{ "4-8", 800, 77, 0, 0, -1, "Both Green & Golden lights shimmer from the other side of this door, however, something is "
	                             "preventing you from opening it." },
	{ "4-8", 1380.2f, 76.95f, 0, 0, -1, "It seems as if this door leads outside, but unfortunately, it's locked" },
	{ "4-8", 1358.4f, 76.95f, 0, 0, -1, "It seems as if this door leads outside, but unfortunately, it's locked" },
};

static int mansionDoor(const Room *r, const RoomEntity *e)
{
	if (r->id[0] != '4' || e->kind != ENT_DOOR)
		return -1;
	for (unsigned i = 0; i < sizeof(mansionDoors) / sizeof(mansionDoors[0]); i++)
		if (!strcmp(mansionDoors[i].room, r->id) && fabsf(e->x - r->origin_x - mansionDoors[i].x) < 1 &&
		    fabsf(e->y - r->origin_y - mansionDoors[i].y) < 1)
			return i;
	return -1;
}

// for this star; -1 none, else the lock's picture (or -2 with none)
int castleMansionLock(const Room *r, const RoomEntity *e)
{
	int i = mansionDoor(r, e);
	if (i < 0 || (mansionDoors[i].star && mansionDoors[i].star != game.starnum))
		return -1;
	return mansionDoors[i].lock >= 0 ? mansionDoors[i].lock : -2;
}

static bool mansionKey(int i)
{
	return mansionDoors[i].key == 1 ? game.lvl4KeyA : mansionDoors[i].key == 2 ? game.lvl4KeyB : false;
}

static int findLocked(const char *params)
{
	if (!params || !paramIs(params, "locked", "true", false))
		return -1;
	float a = paramNum(params, "dooropenarray", -1);
	for (unsigned i = 0; i < sizeof(lockedDoors) / sizeof(lockedDoors[0]); i++)
		if ((lockedDoors[i].place[0] ? paramIs(params, "doorplace", lockedDoors[i].place, false)
		                             : !paramFind(params, "doorplace")) && lockedDoors[i].array == (int)a)
			return i;
	return -1;
}

bool castleDoorUnlocked(const char *params)
{
	int i = findLocked(params);
	if (i < 0)
		return true;
	// "|| _root.CheatCastleUnlock == true" in all their removelock conditions
	if (cheatCastleUnlock && lockedDoors[i].need != NEED_NEVER)
		return true;
	switch (lockedDoors[i].need) {
	case NEED_SHINES:     return game.shines >= lockedDoors[i].count;
	case NEED_STAR_COINS: return game.starCoins >= lockedDoors[i].count;
	case NEED_KEY1:       return game.bowserKey1; // removelock = true
	case NEED_KEY2:       return game.bowserKey2;
	case NEED_STAR:       return game.star[lockedDoors[i].count]; // 9-08's red Shine
	case NEED_KEY1_STAR:  return game.bowserKey1 && game.star[lockedDoors[i].count];
	case NEED_SHINES_MARIO: return game.shines >= lockedDoors[i].count && !game.luigi;
	default:              return false;
	}
}

// "Mario Item Clip" frame labels (gotoAndStop(_root.heldItemObtained))
static const char *const doorItems[] = { "BowserKeyA", "BowserKeyB", "lvl4keyA", "lvl4keyB", "lvl8keyA", "lvl8keyB",
                                         "lvl8keyC", "lvl8keyD", "GreenStar", "RedStar", "BlueStar" };

static int doorItem(const char *params)
{
	for (unsigned i = 0; i < sizeof(doorItems) / sizeof(doorItems[0]); i++)
		if (paramIs(params, "unlockitem", doorItems[i], false))
			return i;
	return -1;
}

bool castleDoorFirstOpen(const Room *r, float x, float y, int *item)
{
	*item = -1;
	// Boo's Mansion: a door opened with a key, every time (openwithkey, unlockitem
	// lvl4keyA or lvl4keyB)
	for (int k = 0; k < r->entity_count; k++) {
		const RoomEntity *e = &r->entities[k];
		int i = fabsf(e->x - x) > 0.5f || fabsf(e->y - y) > 0.5f ? -1 : mansionDoor(r, e);
		if (i >= 0 && castleMansionLock(r, e) != -1 && mansionKey(i)) {
			*item = mansionDoors[i].key == 1 ? 2 : 3;
			return true;
		}
	}
	// "Main Door Clip" / "Star Door" frame 3: Up with removelock true and
	// _root.DoorOpenedArray[dooropenarray] == false
	for (int k = 0; k < r->entity_count; k++) {
		const RoomEntity *e = &r->entities[k];
		if (fabsf(e->x - x) > 0.5f || fabsf(e->y - y) > 0.5f || findLocked(e->text) < 0)
			continue;
		int n = (int)paramNum(e->text, "dooropenarray", -1);
		if (n < 0 || n > 15 || !castleDoorUnlocked(e->text) || game.doorsOpened & 1 << n)
			continue;
		game.doorsOpened |= 1 << n;
		*item = doorItem(e->text);
		return true;
	}
	return false;
}

bool castleDoorLocked(const Room *r, float x, float y, Mario *m)
{
	// the door clip (or Star Door) at the door's place
	for (int k = 0; k < r->entity_count; k++) {
		const RoomEntity *e = &r->entities[k];
		if (fabsf(e->x - x) > 0.5f || fabsf(e->y - y) > 0.5f)
			continue;
		int i = mansionDoor(r, e);
		if (i >= 0) {
			// Boo's Mansion: its message and the "Boo" sound
			if (castleMansionLock(r, e) == -1 || mansionKey(i))
				return false;
			signsPlayMessage(mansionDoors[i].text);
			sfxPlay(SFX_BOO);
			m->action = ACT_SIGN;
			m->xspeed = 0;
			lockX = x - r->origin_x;
			lockTicks = 0;
			return true;
		}
		if (castleDoorUnlocked(e->text))
			continue;
		// doorlockfunction: Mario reads ("Sign"), the message, Bowser laughs
		int l = findLocked(e->text);
		signsPlayMessage(lockedDoors[l].need == NEED_SHINES_MARIO && game.luigi && game.shines >= lockedDoors[l].count ?
		                 "Your are not my Rival!  Go Away and bring Mario!" : lockedDoors[l].text);
		if (lockedDoors[l].place[0])
			sfxPlay(SFX_BOWSER_LAUGH);
		m->action = ACT_SIGN;
		m->xspeed = 0;
		lockX = x - r->origin_x;
		lockTicks = 0;
		return true;
	}
	return false;
}

// port: a door to a room that isn't in the port yet: the same as a locked door,
// with a message saying so (no sound)
// "C-13 BackGFX", frame 3 (hit = false when the room starts):
//     if ((TotalStars < 32 || CurrentPlayer == "Luigi") && CheatCastleUnlock == false) {
//         Char._x - BackGFX._x > 120: StartNewMusicAndIntroNoVar("EndlessStairs-Repeat")
//         once, else back to "InsidetheCastleWalls"
//         endlessbox.hitTest(charClip.feet): Char._x -= 240, Char._y += 240,
//         MoveAllPlats(-240, 240) (its arguments are Y, X: the room and Char go
//         +240, -240): Mario ends up 240 pixels back down the stairs, which look
//         the same every 240 pixels (two paintings), and stays in the middle of the view
// endlessbox: a Blank Movieclip (53 x 16) scaled 1 x 28 at (550.5, -586)
bool castleEndlessStairs(Mario *m)
{
	static const Room *seen;
	static bool hit;
	const Room *r = worldRoom();
	if (r != seen) {
		seen = r;
		hit = false;
	}
	if (!r || strcmp(r->id, "C-13") || !((game.shines < 32 || game.luigi) && !cheatCastleUnlock))
		return false;
	if (m->x > 120) {
		if (!hit)
			musicPlay(NULL, "romfs:/music/endlessstairs_repeat.ogg");
		hit = true;
	} else {
		if (hit)
			musicPlay(NULL, "romfs:/music/insidethecastlewalls.ogg");
		hit = false;
	}
	float x0, y0, x1, y1;
	if (marioFeetBox(m, &x0, &y0, &x1, &y1) && x1 >= 550.5f - 26.5f && x0 <= 550.5f + 26.5f &&
	    y1 >= -586 - 8 * 28 && y0 <= -586 + 8 * 28) {
		m->x -= 240;
		m->prevX -= 240;
		m->y += 240;
		m->prevY += 240;
		return true;
	}
	return false;
}

void castleDoorMessage(const char *text, float x, Mario *m)
{
	signsPlayMessage(text);
	m->action = ACT_SIGN;
	m->xspeed = 0;
	lockX = x;
	lockTicks = 0;
}

void castleDoorsUpdate(Mario *m, bool z)
{
	if (lockTicks == -1)
		return;
	if (lockTicks >= 0) {
		// Mario goes to the middle of the door; Z closes the message after 5 frames
		m->x += (lockX - m->x) / 5;
		game.playpause = true;
		if (++lockTicks > 5 && z) {
			signsStopMessage();
			lockTicks = -2;
		}
		return;
	}
	if (--lockTicks < -7) {
		game.playpause = false;
		m->action = ACT_NONE;
		lockTicks = -1;
	}
}

// "Mario Exit Painting" (Mario Main "ExitPainting"), back in the castle with a
// Shine (_root.newstar): hidden for 33 frames, then "gotstar" (a new Shine: he
// spins out, lands and holds it up) or "oldstar" (he jumps out), the
// Highscores Screen, and the message of _root["StarMessage" + TotalStars].
static int exitFrame = -1, exitCount;
static bool exitOld, exitMessage, exitKey, exitZ, exitOver, exitLevel;

static const char *starMessage(int n)
{
	switch (n) {
	case 1: return "Your First Shine Sprite! Yay!";
	case 2: return "The room on the far right side of the Castle has been unlocked!";
	case 3: return "A cold breeze whips through the castle.  Why? Because you unlocked a Door leading to a Frosty New Course.";
	case 5: return "Another Room has opened in the Castle!";
	case 8: return "You now have enough Shine Sprites to open another door;  maybe this one will lead to Bowser.";
	case 10: return "The Backyard of the Castle has opened up.  Maybe you can visit Peach's Garden; there might be a Shine Sprite there.";
	case 15: return "You have 15 Shine Sprites! But have you gone back and earned more Stars in the previous courses yet?";
	case 20: return "Great! You now have enough Shine Sprites to access the last room of the Basement!  Hopefully Bowser is hiding in there.";
	case 24: return "Another Room in the Upper Castle Hallway has opened up! You should go check it out.";
	case 31: return "Just 1 more Shine Sprite before Bowser's spell on the Endless Staircase is broken!";
	case 32: return "The Endless Staircase is no more!  You can finally go and defeat Bowser once and for all.";
	case 48: return "W00T!! Yeah!!  75% of the Shne Sprites completed!  I hope you're doing the same thing with Star Coins...";
	case 63: return "Congratulations! You have unlocked 1 short of Every Shine Sprite in the game.  But I doubt you can get the last Shine Sprite.  It's hidden so well, you'll have to be able to leap over Waterfalls to get it.  Oh, By the way, the Cannon outside the Castle is unlocked....";
	default: return NULL;
	}
}

void castleExitStart(bool oldStar)
{
	exitFrame = 0;
	exitCount = 0;
	exitOld = oldStar;
	exitMessage = false;
	exitKey = false;
	exitOver = false;
	exitLevel = false;
	doorsNeedSheet();
	musicStop(); // StopBGsong(); StartChar(...) with no new music yet
	// ReturnToCastle with newstar: SongIntro = "None", SongRepeat =
	// "InsidetheCastleWalls", for PlayMusicAndIntro after the star message
	musicKeepRoom("C-1");
}

// LastItemGot == "GameOver"
void castleExitStartGameOver(void)
{
	exitOver = true;
}

// LastItemGot == "Exit" (the pause menu's Exit button)
void castleExitStartExit(void)
{
	exitLevel = true;
}

void castleExitStartKey(void)
{
	castleExitStart(false);
	exitKey = true;
	exitZ = true;
	cinemaLoad();
}

// "bowserkey1" (frame 130) to the end of Mario Exit Painting
static CastleExit exitKeyUpdate(Mario *m, bool z)
{
	bool zNew = z && !exitZ;
	exitZ = z;
	if (exitFrame >= 177)
		cinemaUpdate(zNew);
	switch (exitFrame) {
	case 130:
		m->facing = 1; // _xscale = 100
		m->yspeed = -14.5f;
		m->xspeed = 6;
		break;
	case 131:
		if (m->yspeed <= -2)
			return EXIT_PLAYING;
		break;
	case 141:
		// stop(), with frame 132's onEnterFrame still waiting for the ground
		if (m->air)
			return EXIT_PLAYING;
		exitFrame = 142;
		return EXIT_PLAYING;
	case 142:
		musicPlay(NULL, "romfs:/music/insidethecastlewalls.ogg"); // StartNewMusicAndIntroNoVar
		break;
	case 153:
		signsPlayMessage("CONGRATULATIONS!\nYou have obtained the Bowser Key that unlocks the Basement of the Castle!");
		break;
	case 158:
		if (!z)
			return EXIT_PLAYING;
		signsStopMessage();
		break;
	case 166:
		// attachMovie("SaveMessage"); play() once DoneWithHighScores
		if (exitCount >= 0) {
			exitCount = -1;
			return EXIT_SAVE;
		}
		return EXIT_PLAYING;
	case 170:
		musicStop(); // StopBGsong()
		break;
	case 177:
	case 181:
		cinemaSay(exitFrame == 177 ? "Bowser: Mwahaha! Mario, you thought I was foolish enough to give you the Key to the Basement that easily?"
		                           : "Bowser: The key you have is cursed!   It will warp you far away from the Castle!  Mwahahahahaha!!!");
		if (!zNew || !cinemaFinished())
			return EXIT_PLAYING;
		cinemaSay(NULL);
		break;
	case 187: case 192: case 198: case 204: case 209: case 214: case 219:
		sfxPlay(SFX_TICK);
		break;
	case 224:
		sfxPlay(SFX_WARP_ENTER);
		break;
	case 254:
		// newstar = false; changecourse("StarIn", "8-E3-1", 0, 0, 0, 0, true)
		exitFrame = -1;
		exitKey = false;
		cinemaFree();
		return EXIT_WARP;
	}
	if (exitFrame >= 132 && exitFrame < 141 && !m->air) {
		exitFrame = 142; // gotoAndPlay("bowserkey1land")
		musicPlay(NULL, "romfs:/music/insidethecastlewalls.ogg");
	}
	exitFrame++;
	return EXIT_PLAYING;
}

int castleExitFrame(void)
{
	return exitFrame;
}

CastleExit castleExitUpdate(Mario *m, bool z)
{
	if (exitFrame < 0)
		return EXIT_NONE;
	m->action = ACT_NONE;
	if (exitFrame >= 130)
		return exitKeyUpdate(m, z);
	m->xspeed = 0;
	CastleExit r = EXIT_PLAYING;
	switch (exitFrame) {
	case 0:
		m->yspeed = -1; // yspeed = -gravity: held where StartChar put him
		if (++exitCount > 32) {
			musicPlay("romfs:/music/exit_painting.ogg", NULL); // PaintingSound2()
			exitFrame = exitKey ? 130 : exitOver ? 108 : exitLevel ? 92 : exitOld ? 1 : 18;
		}
		return r;
	case 9:
	case 28:
		// wait for the ground, then StartNewMusicAndIntroNoVar("InsidetheCastleWalls")
		if (m->air)
			return r;
		musicPlay(NULL, "romfs:/music/insidethecastlewalls.ogg");
		break;
	case 14:
	case 47:
		// attachMovie("HighscoresScreen"); play() once DoneWithHighScores
		if (exitCount >= 0) {
			exitCount = -1;
			return EXIT_HIGHSCORES;
		}
		return r;
	case 17:
		exitFrame = -1; // newstar = false, attack = false
		return EXIT_NONE;
	case 57:
		if (starMessage(game.shines)) {
			musicStop(); // StopBGsong()
			sfxPlay(SFX_GOOD_NEWS);
			signsPlayMessage(starMessage(game.shines));
			exitMessage = true;
		} else {
			exitFrame = 69; // gotoAndPlay("end")
			return r;
		}
		break;
	case 62:
		if (exitMessage && !z)
			return r;
		if (exitMessage)
			signsStopMessage();
		break;
	case 66:
		if (exitMessage && sfxPlaying(SFX_GOOD_NEWS))
			musicAfterNews = true;
		else
			musicPlayRoom(worldRoom()->id); // PlayMusicAndIntro()
		break;
	case 70:
		exitFrame = -1; // frame 71: newstar = false, attack = false
		return EXIT_NONE;
	// "exit": he jumps out of the painting without a Shine (stop() until he lands)
	case 100:
		if (m->air)
			return r;
		musicPlay(NULL, "romfs:/music/insidethecastlewalls.ogg"); // StartNewMusicAndIntroNoVar
		break;
	case 107:
		exitFrame = -1; // newstar = false, attack = false
		exitLevel = false;
		return EXIT_NONE;
	// "GameOver": hurt, he lands (stop() until then), lies down and gets up
	case 111:
		if (m->air)
			return r;
		break;
	case 125:
		musicPlay(NULL, "romfs:/music/insidethecastlewalls.ogg"); // StartNewMusicAndIntroNoVar
		break;
	case 129:
		exitFrame = -1; // newstar = false, attack = false
		exitOver = false;
		return EXIT_NONE;
	}
	exitFrame++;
	return r;
}

void castleExitResume(void)
{
	// DoneWithHighScores: play()
	if (exitFrame == 14 || exitFrame == 47 || exitFrame == 166)
		exitFrame++;
}

void castleExitReset(void)
{
	musicAfterNews = false;
	if (exitKey)
		cinemaFree();
	exitKey = false;
	exitFrame = -1;
}

// Mario Exit Painting, frame 224: "Mario Bowser Key 1 Warp Clip" at (40.75, -2.95)
// for its 19 frames, in the "invert" blend mode: an oval filled with a radial
// gradient, white up to 86% of the way out (80% on frame 14), then fading out
// to the edge. It grows from 7 x 7 around (0, -0.5) to 126 x 90 around
// (-38.5, -4) on frame 14, then to 180 x 180 around (-45.5, 2.4) on frame 18,
// where the gradient has faded away (white to 30%, all of it see-through).
// The screen under it is inverted as much as the gradient is opaque.
static void invertOval(float x, float y, float rx, float ry, float inner, float alpha)
{
	enum { STEPS = 40 };
	u32 in = C2D_Color32f(alpha, alpha, alpha, alpha), out = C2D_Color32(0, 0, 0, 0);
	for (int i = 0; i < STEPS; i++) {
		float a0 = i * 2 * (float)M_PI / STEPS, a1 = (i + 1) * 2 * (float)M_PI / STEPS;
		float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
		float ix0 = x + c0 * rx * inner, iy0 = y + s0 * ry * inner, ix1 = x + c1 * rx * inner, iy1 = y + s1 * ry * inner;
		float ox0 = x + c0 * rx, oy0 = y + s0 * ry, ox1 = x + c1 * rx, oy1 = y + s1 * ry;
		C2D_DrawTriangle(x, y, in, ix0, iy0, in, ix1, iy1, in, 0.5f);
		C2D_DrawTriangle(ix0, iy0, in, ox0, oy0, out, ox1, oy1, out, 0.5f);
		C2D_DrawTriangle(ix0, iy0, in, ox1, oy1, out, ix1, iy1, in, 0.5f);
	}
}

void castleKeyWarpDraw(const Mario *m, float camX, float camY)
{
	if (!exitKey || exitFrame < 224 || exitFrame > 242)
		return;
	int f = exitFrame - 224;
	float cx, cy, w, h, inner, alpha;
	if (f <= 14) {
		float t = f / 14.0f;
		cx = -38.5f * t;
		cy = -0.5f - 3.5f * t;
		w = 7 + 119 * t;
		h = 7 + 83 * t;
		inner = 0.863f - 0.059f * t;
		alpha = 1;
	} else if (f < 18) {
		float t = (f - 14) / 4.0f;
		cx = -38.5f - 7 * t;
		cy = -4.1f + 6.5f * t;
		w = 126 + 54 * t;
		h = 90 + 90 * t;
		inner = 0.804f - 0.502f * t;
		alpha = 1 - t;
	} else {
		return; // see-through
	}
	float x = m->x - camX + 40.75f + cx, y = m->y - camY - 2.95f + cy;
	// out = alpha * (1 - screen) + (1 - alpha) * screen, the color given premultiplied
	C2D_Flush();
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE_MINUS_DST_COLOR, GPU_ONE_MINUS_SRC_ALPHA, GPU_ZERO, GPU_ONE);
	invertOval(x, y, w / 2, h / 2, inner, alpha);
	C2D_Flush();
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
}
