// Sound effects: every one of them is loaded at start (about 1 MB of 16 bit
// mono PCM at 22050 Hz) and played on DSP channels 2 to 17, taking turns.
// Channel 1 holds the one loop, FLUDD's spray (or C-13's volcano, which is
// only loaded while it loops: sfxLazy). The long sounds of the last film (the
// castle blowing up, Bowser's rage) are loaded when played and let go once done.
// v1.0.0: those lazy sounds are read ahead (readahead.c) before they're played
// (sfxPrefetch), and Luigi's voice is loaded with his atlas (sfxLoadLuigi).
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sfx.h"
#include "game.h"
#include "readahead.h"

#define RATE 22050
#define LOOP_CHANNEL 1
#define FIRST 2
// v1.1: 16 voices (6 before): Flash plays up to 32 sounds at once, and "Coin
// (Small)" is almost 3 seconds long: the preloader's coins cut each other short
#define VOICES 16

static s16 *data[SFX_COUNT];
static u32 length[SFX_COUNT]; // in samples
static ndspWaveBuf bufs[VOICES], loopBuf;
static int voiceSfx[VOICES]; // what each voice plays
static int next;
static bool ready, looping;

// the ambient loops (sfxAmbient): channels 18 and 19
#define AMBIENT_CHANNEL 18
#define AMBIENTS 2
static int ambSfx[AMBIENTS] = { -1, -1 };
static ndspWaveBuf ambBuf[AMBIENTS];


static void setup(int ch, bool loop)
{
	ndspChnReset(ch);
	ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
	ndspChnSetRate(ch, RATE);
	ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
	float mix[12] = { 0.8f, 0.8f };
	ndspChnSetMix(ch, mix);
	(void)loop;
}

static bool sfxLazy(int s)
{
	return s == SFX_VOLCANO || s == SFX_M_LARGE_EXPLOSION || s == SFX_M_RAGING || s == SFX_WIND || s == SFX_WATERFALL;
}

// Luigi's voice: loaded the first time he says something, and kept
static bool luigiVoice(int s)
{
	return s >= SFX_L_YAH && s <= SFX_L_CRY;
}

// CurrentPlayer == "Luigi": the clips and CharCode attach his sounds instead
// of Mario's (-1: none). Not all: "Mario-Squish" (Luigi Main's "Squish" frame
// is "Mario Squish Animation", MarioHit attaches f as it is), "mario-goodnews"
// (his Newstar clip) and "mario-solongbowser" (his Grab Spin) stay Mario's
static int forLuigi(int s)
{
	switch (s) {
	case SFX_JUMP1:
	case SFX_JUMP1B:
	case SFX_DIVE:   return rand() % 2 ? SFX_L_YAH : SFX_L_YUH;
	case SFX_JUMP2:  return SFX_L_YOHO;
	case SFX_JUMP3:  return SFX_L_YAHOO;
	case SFX_DOH:    return SFX_L_OWOWOW;
	case SFX_UH:     return SFX_L_WAH;
	case SFX_OHHHH:  return SFX_L_FAINT;
	case SFX_MOAN:   return rand() % 2 ? SFX_L_MAMAMIA1 : SFX_L_MAMAMIA2; // "Luigi - Mamamia"+(random(2)+1)
	case SFX_FIRE:   return SFX_L_CRY;    // "Luigi Lava Animation"
	case SFX_LETS_GO: return SFX_L_OKEY;  // the star select
	default:         return s;
	}
}

static void load(int i)
{
	void *ahead;
	size_t aheadSize;
	if ((sfxLazy(i) || luigiVoice(i)) && aheadTake(sfx_files[i], &ahead, &aheadSize)) {
		data[i] = linearAlloc(aheadSize);
		if (data[i]) {
			memcpy(data[i], ahead, aheadSize);
			length[i] = aheadSize / 2;
			DSP_FlushDataCache(data[i], aheadSize);
		}
		free(ahead);
		return;
	}
	{
		FILE *f = fopen(sfx_files[i], "rb");
		if (!f)
			return;
		fseek(f, 0, SEEK_END);
		long size = ftell(f);
		fseek(f, 0, SEEK_SET);
		data[i] = linearAlloc(size);
		if (data[i] && fread(data[i], 1, size, f) == (size_t)size) {
			length[i] = size / 2;
			DSP_FlushDataCache(data[i], size);
		} else if (data[i]) {
			linearFree(data[i]);
			data[i] = NULL;
		}
		fclose(f);
	}
}

void sfxPrefetch(int s, int prio)
{
	if (ready && s >= 0 && s < SFX_COUNT && !data[s] && (sfxLazy(s) || luigiVoice(s)))
		aheadWant(sfx_files[s], prio);
}

void sfxLoadLuigi(void)
{
	if (!ready || !game.luigi)
		return;
	for (int i = SFX_L_YAH; i <= SFX_L_CRY; i++)
		sfxPrefetch(i, LOAD_NOW);
	for (int i = SFX_L_YAH; i <= SFX_L_CRY; i++)
		if (!data[i])
			load(i);
}

bool sfxInit(void)
{
	for (int i = 0; i < SFX_COUNT; i++)
		if (!sfxLazy(i) && !luigiVoice(i))
			load(i);
	for (int i = 0; i < VOICES; i++)
		setup(FIRST + i, false);
	setup(LOOP_CHANNEL, true);
	memset(bufs, 0, sizeof(bufs));
	memset(&loopBuf, 0, sizeof(loopBuf));
	ready = true;
	return true;
}

void sfxExit(void)
{
	if (!ready)
		return;
	for (int i = 0; i < VOICES; i++)
		ndspChnWaveBufClear(FIRST + i);
	ndspChnWaveBufClear(LOOP_CHANNEL);
	for (int a = 0; a < AMBIENTS; a++) {
		ndspChnWaveBufClear(AMBIENT_CHANNEL + a);
		ambSfx[a] = -1;
	}
	for (int i = 0; i < SFX_COUNT; i++) {
		if (data[i])
			linearFree(data[i]);
		data[i] = NULL;
	}
	ready = false;
}

static bool quiet;

void sfxQuiet(bool on)
{
	quiet = on;
}

static int loopSfx = -1;

static bool held(int i)
{
	if (i == loopSfx)
		return true;
	for (int a = 0; a < AMBIENTS; a++)
		if (ambSfx[a] == i)
			return true;
	return false;
}

// lazy sounds played once whose voice is done: freed
static void freeDone(void)
{
	for (int i = 0; i < SFX_COUNT; i++) {
		if (!data[i] || !sfxLazy(i) || held(i))
			continue;
		bool busy = false;
		for (int v = 0; v < VOICES; v++)
			if (voiceSfx[v] == i && (bufs[v].status == NDSP_WBUF_QUEUED || bufs[v].status == NDSP_WBUF_PLAYING))
				busy = true;
		if (!busy) {
			for (int v = 0; v < VOICES; v++)
				if (voiceSfx[v] == i) {
					ndspChnWaveBufClear(FIRST + v);
					voiceSfx[v] = -1;
				}
			linearFree(data[i]);
			data[i] = NULL;
		}
	}
}

// Flash's setVolume (0 to 1 here) and setPan (-1 left to 1 right: the other side fades)
static void play(Sfx s, float volume, float pan)
{
	if (!ready || quiet || s >= SFX_COUNT || volume <= 0)
		return;
	if (game.luigi && (int)(s = forLuigi(s)) < 0)
		return;
	freeDone();
	if (!data[s] && (sfxLazy(s) || luigiVoice(s)))
		load(s);
	if (!data[s])
		return;
	// a free voice, or else the oldest one
	int v = -1;
	for (int i = 0; i < VOICES && v < 0; i++) {
		int k = (next + i) % VOICES;
		if (bufs[k].status == NDSP_WBUF_FREE || bufs[k].status == NDSP_WBUF_DONE)
			v = k;
	}
	if (v < 0)
		v = next;
	next = (v + 1) % VOICES;
	ndspChnWaveBufClear(FIRST + v);
	memset(&bufs[v], 0, sizeof(bufs[v]));
	bufs[v].data_pcm16 = data[s];
	bufs[v].nsamples = length[s];
	voiceSfx[v] = s;
	float mix[12] = { 0.8f * volume * (pan > 0 ? 1 - pan : 1), 0.8f * volume * (pan < 0 ? 1 + pan : 1) };
	ndspChnSetMix(FIRST + v, mix);
	ndspChnWaveBufAdd(FIRST + v, &bufs[v]);
}

void sfxPlay(Sfx s)
{
	play(s, 1, 0);
}

void sfxPlayAt(Sfx s, float volume, float pan)
{
	play(s, volume > 1 ? 1 : volume, pan < -1 ? -1 : pan > 1 ? 1 : pan);
}

bool sfxPlaying(Sfx s)
{
	for (int i = 0; ready && i < VOICES; i++)
		if (voiceSfx[i] == (int)s && (bufs[i].status == NDSP_WBUF_QUEUED || bufs[i].status == NDSP_WBUF_PLAYING))
			return true;
	return false;
}

void sfxLoop(Sfx s, bool on)
{
	if (!ready || s >= SFX_COUNT || on == looping)
		return;
	if (on && !data[s] && sfxLazy(s))
		load(s);
	if (!data[s])
		return;
	looping = on;
	ndspChnWaveBufClear(LOOP_CHANNEL);
	sfxLoopVolume(1);
	if (!on) {
		if (loopSfx >= 0 && sfxLazy(loopSfx) && data[loopSfx]) {
			// the DSP lets go of it before it's freed
			while (ndspChnIsPlaying(LOOP_CHANNEL))
				svcSleepThread(1000000);
			linearFree(data[loopSfx]);
			data[loopSfx] = NULL;
		}
		loopSfx = -1;
		return;
	}
	loopSfx = s;
	memset(&loopBuf, 0, sizeof(loopBuf));
	loopBuf.data_pcm16 = data[s];
	loopBuf.nsamples = length[s];
	loopBuf.looping = true;
	ndspChnWaveBufAdd(LOOP_CHANNEL, &loopBuf);
}

void sfxLoopVolume(float v)
{
	if (!ready)
		return;
	float mix[12] = { 0.8f * v, 0.8f * v };
	ndspChnSetMix(LOOP_CHANNEL, mix);
}

static void ambientStop(int a)
{
	if (ambSfx[a] < 0)
		return;
	int s = ambSfx[a];
	ndspChnWaveBufClear(AMBIENT_CHANNEL + a);
	ambSfx[a] = -1;
	if (sfxLazy(s) && data[s] && !held(s)) {
		// the DSP lets go of it before it's freed
		while (ndspChnIsPlaying(AMBIENT_CHANNEL + a))
			svcSleepThread(1000000);
		linearFree(data[s]);
		data[s] = NULL;
	}
}

void sfxAmbient(int a, int s, float volume, float pan)
{
	if (!ready || a < 0 || a >= AMBIENTS)
		return;
	if (s < 0 || s >= SFX_COUNT || volume <= 0 || quiet) {
		ambientStop(a);
		return;
	}
	if (ambSfx[a] != s) {
		ambientStop(a);
		if (!data[s] && sfxLazy(s))
			load(s);
		if (!data[s])
			return;
		setup(AMBIENT_CHANNEL + a, true);
		memset(&ambBuf[a], 0, sizeof(ambBuf[a]));
		ambBuf[a].data_pcm16 = data[s];
		ambBuf[a].nsamples = length[s];
		ambBuf[a].looping = true;
		ndspChnWaveBufAdd(AMBIENT_CHANNEL + a, &ambBuf[a]);
		ambSfx[a] = s;
	}
	// Flash's setPan: -100 is all left (the other side fades)
	float mix[12] = { 0.8f * volume * (pan > 0 ? 1 - pan : 1), 0.8f * volume * (pan < 0 ? 1 + pan : 1) };
	ndspChnSetMix(AMBIENT_CHANNEL + a, mix);
}
