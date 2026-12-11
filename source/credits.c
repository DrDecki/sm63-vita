// The credits: "Cinema End" from frame 29 (see credits.h).
//
// Frame 29: StartCreditsCourse("1-1", ...), starttime = bgsong.position,
// endtime = bgsong.duration, stop(); onEnterFrame:
//     position = bgsong.position - starttime;
//     frame = (1 - (endtime - (starttime + position)) / (endtime - starttime)) * ((4142 - 30) + 450);
//     while (_currentframe < frame) nextFrame();
//     (if the frame doesn't move, count++ and after 32 nextFrame() anyway: no sound card)
//     if (bgsong.position >= endtime) { play(); onEnterFrame = null; }
// so the names follow the song ("Super Mario 64 Ending Theme", started by "Cinema End
// Stuff" on its frame 949, played once). Each StartCreditsCourse() of Layer 12
// shows a course (BackGFX, FrontGFX, its backgrounds, no Mario) through the
// "CreditsStageCam" of Layer 1: its camControl() snaps on the first 2 frames of a
// course, then moves a fifth of the way each frame. Frame 4110: RemoveCreditsCourse().
// Frame 4141 ("castle"): onEnterFrame = null, play(): "Cinema End Castle Course".
#include <math.h>
#include <stddef.h>
#include <string.h>
#include <3ds.h>
#include "credits.h"
#include "movie.h"
#include "credits_table.h"
#include "rooms.h"

#define SONG_TICKS 5297      // 165.53 s at 32 ticks a second
#define CASTLE_FRAME 4141
// After the names: the castle ("Cinema End Castle Stuff", 330 frames) and "Thanks for
// playing" (frames 4166-4425 of "Cinema End"). The original reaches the castle at
// 4141 / (4142 - 30 + 450) of the song: the song ends some 4 s before the title, more
// when the game runs slower than 32 frames a second. Here the names are spread so
// that the castle comes END_TICKS before the song's end, and the castle and "Thanks
// for playing" follow the clock (movie.c, creditsEndTick): the song ends with them.
#define END_TICKS (330 + 260)

static bool songOn;
static int songTicks;        // since the song started
static u64 songStartMs;      // osGetTime() when it started
static bool active;
static int frame;            // of "Cinema End"
static int startTicks;       // starttime
static int count;
static float lastTarget;     // lastframe
static int course = -1;      // in credits_courses
static const char *pending;  // a course to show
static bool pendingSet;
static float camX, camY, camS;
static int camFirst;

static void camControl(void);

void creditsSongStart(void)
{
	songOn = true;
	songTicks = 0;
	songStartMs = osGetTime();
}

void creditsSongTick(void)
{
	if (!songOn)
		return;
	// bgsong.position: the song plays on in real time even when the game runs
	// slower than 32 ticks a second (a frame counts for at most 0.05 s), so the
	// names follow the clock and not the ticks, as the original follows the song
	songTicks++;
	int real = (int)((osGetTime() - songStartMs) * 32 / 1000);
	if (real > songTicks)
		songTicks = real;
}

bool creditsActive(void)
{
	return active;
}

// the scripts of Layer 12 at frame f
static void frameScript(int f)
{
	for (int i = 0; i < (int)(sizeof(credits_courses) / sizeof(credits_courses[0])); i++)
		if (credits_courses[i].frame == f) {
			course = i;
			const char *r = credits_courses[i].room;
			pending = r && roomFind(r) ? r : NULL;
			pendingSet = true;
			camFirst = 0; // _root.CreditsCamFirstFrame = 0
		}
}

void creditsStart(void)
{
	active = true;
	frame = CREDITS_FIRST;
	startTicks = songTicks;
	count = 0;
	lastTarget = 0;
	course = -1;
	camFirst = 0;
	frameScript(frame);
	camControl();
}

void creditsStop(void)
{
	active = false;
	songOn = false;
	pending = NULL;
	pendingSet = false;
}

bool creditsTakeRoom(const char **room)
{
	if (!pendingSet)
		return false;
	pendingSet = false;
	*room = pending;
	return true;
}

// camControl() at the current frame
static void camControl(void)
{
	const float *c = credits_cam[frame - CREDITS_FIRST];
	if (camFirst < 2) {
		camX = c[0];
		camY = c[1];
		camS = c[2];
	} else {
		camX += (c[0] - camX) / 5;
		camY += (c[1] - camY) / 5;
		camS += (c[2] - camS) / 5;
	}
	camFirst++;
}

bool creditsTick(void)
{
	if (!active)
		return false;
	int span = SONG_TICKS - END_TICKS - startTicks;
	float target = span > 32 ? (float)(songTicks - startTicks) / span * CASTLE_FRAME : 0;
	while (frame < target && frame < CASTLE_FRAME) {
		frame++;
		frameScript(frame);
	}
	// "to work on computers with no sound card": the song's position (the target)
	// doesn't move, count++, past 32 nextFrame() each time it doesn't
	if (lastTarget >= target && ++count > 32 && frame < CASTLE_FRAME) {
		frame++;
		frameScript(frame);
	}
	lastTarget = target;
	if (frame >= CASTLE_FRAME - 64)
		moviePrefetch(MOVIE_CREDITS_END); // v1.0.0: its sheets read ahead
	if (frame >= CASTLE_FRAME) {
		active = false;
		return true;
	}
	if (frame <= CREDITS_LAST)
		camControl();
	return false;
}

int creditsEndTick(void)
{
	return songOn ? songTicks - (SONG_TICKS - END_TICKS) : -1;
}

int creditsTextFrame(void)
{
	return frame - CREDITS_FIRST;
}

bool creditsView(float *x, float *y, float *scale)
{
	if (!active || frame > CREDITS_LAST)
		return false;
	*x = camX;
	*y = camY;
	*scale = camS;
	return true;
}
