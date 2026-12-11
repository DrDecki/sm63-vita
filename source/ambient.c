// "Sound FX Clip" (In-course Items/Other): an invisible clip that loops a sound
// ("waterfall" unless its load sets another, here "Wind Repeat") while the camera
// is near it. Every frame (not in the credits, CreditsQuiet):
//   d = min(100, distance(currentCamX/Y, the clip) * range), d = max(100 - maxvolume, d)
//   volume = 100 - d (heard when it's at least 1), pan = -(camX - clip x) / 2 in -100..100
// range is 15/100 and maxvolume 100 unless the load sets them. Tall Tall Mountain's
// wind and waterfalls, the castle's waterfall, the wind of 8-7 and 8-11. 5-4's
// volcano is lavaland.c's. Each clip has its own Sound in the original: here the
// clips of the same sound add up on one channel (two channels: two sounds at most).
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ambient.h"
#include "sfx.h"
#include "readahead.h"
#include "game.h"
#include "world.h"

#define MAX_CLIPS 8

// The birds ("Bird Chirp Code" of Castle Back GFX, C-O Back GFX, 9-05 Front GFX and
// the tutorial's 8-E1-1, 8-E1-1-2 and 8-E1-2 Front GFX): every bnum frames, one of
// "Birdy1" to "Birdy6" at random. The first after random(30) + 30 frames, then:
//   Castle: only with TotalStars > 20, MarioVolume / 2, every random(50) + (73 - TotalStars)
//   C-O: MarioVolume / 1.5, every random(50) + 10
//   9-05: MarioVolume / 2, every random(50) + 15 (not in the credits: CreditsQuiet)
//   8-E1-1, 8-E1-1-2: round(MarioVolume / 5) * TotalStars / 64, every random(50) + 15;
//   8-E1-2: round(MarioVolume / 5) * round(TotalStars / 64) (1 with CheatCastleRestore)
enum { BIRDS_NONE, BIRDS_CASTLE, BIRDS_CO, BIRDS_905, BIRDS_TUTORIAL, BIRDS_TUTORIAL2 };
static int birds, bcount, bnum, btype;

static struct {
	float x, y, range, maxv;
	int sfx;
} clips[MAX_CLIPS];
static int count;

static float param(const char *t, const char *key, float def)
{
	const char *p = t ? strstr(t, key) : NULL;
	return p ? strtof(p + strlen(key), NULL) : def;
}

static int rnd(int n)
{
	return rand() % n;
}

static void birdsInit(const Room *room)
{
	static const struct {
		const char *id;
		int birds;
	} rooms[] = { { "Castle", BIRDS_CASTLE }, { "C-O", BIRDS_CO }, { "9-05", BIRDS_905 },
	              { "8-E1-1", BIRDS_TUTORIAL }, { "8-E1-1-2", BIRDS_TUTORIAL }, { "8-E1-2", BIRDS_TUTORIAL2 } };
	birds = BIRDS_NONE;
	for (unsigned i = 0; room && i < sizeof(rooms) / sizeof(rooms[0]); i++)
		if (!strcmp(room->id, rooms[i].id))
			birds = rooms[i].birds;
	bnum = rnd(30) + 30;
	bcount = 0;
	btype = rnd(6) + 1;
}

void ambientBirds(void)
{
	int stars = game.shines;
	if (birds == BIRDS_NONE || (birds == BIRDS_CASTLE && stars <= 20))
		return;
	if (++bcount <= bnum)
		return;
	float vol;
	if (birds == BIRDS_CO)
		btype = rnd(6) + 1; // C-O picks the bird before it sings
	switch (birds) {
	case BIRDS_CASTLE: vol = 0.5f; break;
	case BIRDS_CO: vol = roundf(100 / 1.5f) / 100; break;
	case BIRDS_905: vol = 0.5f; break;
	case BIRDS_TUTORIAL: vol = 0.2f * (worldCastleRestore() ? 1 : stars / 64.0f); break;
	default: vol = 0.2f * (worldCastleRestore() ? 1 : roundf(stars / 64.0f)); break;
	}
	sfxPlayAt(SFX_BIRDY1 + btype - 1, vol, 0);
	bcount = 0;
	if (birds != BIRDS_CO)
		btype = rnd(6) + 1;
	bnum = rnd(50) + (birds == BIRDS_CASTLE ? 73 - stars : birds == BIRDS_CO ? 10 : 15);
}

void ambientInit(const Room *room)
{
	birdsInit(room);
	count = 0;
	for (int i = 0; room && i < room->entity_count && count < MAX_CLIPS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_SOUNDFX)
			continue;
		const char *s = e->text ? strstr(e->text, "sound=") : NULL;
		int sfx = SFX_WATERFALL;
		if (s && !strncmp(s + 6, "Wind Repeat", 11))
			sfx = SFX_WIND;
		else if (s)
			continue; // the volcano (lavaland.c)
		clips[count].x = e->x - room->origin_x;
		clips[count].y = e->y - room->origin_y;
		clips[count].range = param(e->text, "range=", 15 / 100.0f);
		clips[count].maxv = param(e->text, "maxvolume=", 100);
		clips[count].sfx = sfx;
		sfxPrefetch(sfx, LOAD_NOW); // heard from the room's start if it's near
		count++;
	}
	if (!count)
		ambientSilence();
}

void ambientUpdate(float camX, float camY)
{
	ambientBirds();
	int slotSfx[2] = { -1, -1 };
	float vol[2] = { 0, 0 }, loud[2] = { 0, 0 }, pan[2] = { 0, 0 };
	for (int i = 0; i < count; i++) {
		sfxPrefetch(clips[i].sfx, LOAD_IDLE);
		float d = fminf(100, hypotf(camX - clips[i].x, camY - clips[i].y) * clips[i].range);
		d = fmaxf(100 - clips[i].maxv, d);
		float v = 100 - d;
		if (v < 1)
			continue;
		int a = slotSfx[0] == clips[i].sfx || slotSfx[0] < 0 ? 0 : 1;
		if (slotSfx[a] >= 0 && slotSfx[a] != clips[i].sfx)
			continue;
		slotSfx[a] = clips[i].sfx;
		vol[a] += v;
		if (v > loud[a]) {
			loud[a] = v;
			pan[a] = fmaxf(-100, fminf(100, -(camX - clips[i].x) / 2));
		}
	}
	for (int a = 0; a < 2; a++)
		sfxAmbient(a, slotSfx[a], fminf(vol[a], 100) / 100, pan[a] / 100);
}

void ambientSilence(void)
{
	sfxAmbient(0, -1, 0, 0);
	sfxAmbient(1, -1, 0, 0);
}
