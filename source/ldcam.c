// The outer camera and the QR codes it sees (ldcam.h)

#include <3ds.h>
#include <citro2d.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#include "ldcam.h"
#include "qr/quirc.h"

#define CAM_W 640
#define CAM_H 480
#define SEEN_W 320
#define SEEN_H 240
#define FRAME_BYTES (CAM_W * CAM_H * 2)

static Thread takeThread, readThread;
static Handle quitEvent;
static LightEvent pictureEvent;
static LightLock lock;
static volatile bool quit, reading;
static struct quirc *qr;
static u16 *frame;        // the camera's, RGB565
static u16 *seen;         // half its size, for the screen
static volatile bool seenNew;
static uint8_t found[QUIRC_MAX_PAYLOAD];
static size_t foundLen;
static C3D_Tex tex;
static bool texOk, camOk;

// the picture the camera has just finished, before it starts on the next one
static void keepFrame(void)
{
	LightLock_Lock(&lock);
	for (int y = 0; y < SEEN_H; y++)
		for (int x = 0; x < SEEN_W; x++)
			seen[y * SEEN_W + x] = frame[y * 2 * CAM_W + x * 2];
	seenNew = true;
	LightLock_Unlock(&lock);
	if (reading)
		return;
	int w, h;
	uint8_t *g = quirc_begin(qr, &w, &h);
	for (int i = 0; i < CAM_W * CAM_H; i++) {
		unsigned p = frame[i];
		// (red + 2 green + blue) / 4, each 0 to 255
		g[i] = ((p >> 11) * 8 + (p >> 5 & 63) * 8 + (p & 31) * 8) >> 2;
	}
	reading = true;
	LightEvent_Signal(&pictureEvent);
}

static void taker(void *arg)
{
	Handle ev[3] = { quitEvent, 0, 0 }; // to stop, an error, a picture done
	s16 unit = 0;
	u32 bytes = 0;
	(void)arg;
	CAMU_GetBufferErrorInterruptEvent(&ev[1], PORT_CAM1);
	CAMU_GetMaxBytes(&bytes, CAM_W, CAM_H);
	unit = (s16)bytes;
	CAMU_SetTransferBytes(PORT_CAM1, bytes, CAM_W, CAM_H);
	CAMU_Activate(SELECT_OUT1);
	CAMU_ClearBuffer(PORT_CAM1);
	CAMU_StartCapture(PORT_CAM1);
	bool start = true;
	while (!quit) {
		if (start && R_FAILED(CAMU_SetReceiving(&ev[2], frame, PORT_CAM1, FRAME_BYTES, unit))) {
			ev[2] = 0;
			svcSleepThread(50000000);
			continue;
		}
		start = false;
		s32 which = -1;
		Result r = svcWaitSynchronizationN(&which, ev, 3, false, 1000000000);
		if (R_FAILED(r) || r == 0x09401BFE) { // nothing for a second: once more
			which = 1;
		}
		if (which == 0)
			break;
		svcCloseHandle(ev[2]);
		ev[2] = 0;
		start = true;
		if (which == 2) {
			svcInvalidateProcessDataCache(CUR_PROCESS_HANDLE, (u32)frame, FRAME_BYTES);
			keepFrame();
		} else { // the buffer ran over, or the camera was taken by the HOME Menu
			CAMU_ClearBuffer(PORT_CAM1);
			CAMU_StartCapture(PORT_CAM1);
		}
	}
	CAMU_StopCapture(PORT_CAM1);
	bool busy = true;
	for (int i = 0; i < 100 && busy && R_SUCCEEDED(CAMU_IsBusy(&busy, PORT_CAM1)); i++)
		if (busy)
			svcSleepThread(1000000);
	CAMU_ClearBuffer(PORT_CAM1);
	CAMU_Activate(SELECT_NONE);
	if (ev[2])
		svcCloseHandle(ev[2]);
	if (ev[1])
		svcCloseHandle(ev[1]);
}

static void reader(void *arg)
{
	static struct quirc_code code;
	static struct quirc_data data;
	(void)arg;
	while (true) {
		LightEvent_Wait(&pictureEvent);
		if (quit)
			break;
		quirc_end(qr);
		int n = quirc_count(qr);
		for (int i = 0; i < n && !quit; i++) {
			quirc_extract(qr, i, &code);
			quirc_decode_error_t e = quirc_decode(&code, &data);
			if (e == QUIRC_ERROR_DATA_ECC) { // seen in a mirror
				quirc_flip(&code);
				e = quirc_decode(&code, &data);
			}
			if (e || data.payload_len <= 0 || data.payload_len > QUIRC_MAX_PAYLOAD)
				continue;
			LightLock_Lock(&lock);
			memcpy(found, data.payload, data.payload_len);
			foundLen = data.payload_len;
			LightLock_Unlock(&lock);
			break;
		}
		reading = false;
	}
}

bool ldcamOpen(void)
{
	quit = reading = seenNew = false;
	foundLen = 0;
	LightLock_Init(&lock);
	LightEvent_Init(&pictureEvent, RESET_ONESHOT);
	frame = memalign(0x1000, (FRAME_BYTES + 0xFFF) & ~0xFFF);
	seen = calloc(SEEN_W * SEEN_H, 2);
	qr = quirc_new();
	texOk = C3D_TexInit(&tex, 512, 256, GPU_RGB565);
	if (texOk) {
		C3D_TexSetFilter(&tex, GPU_LINEAR, GPU_LINEAR);
		memset(tex.data, 0, tex.size);
	}
	if (!frame || !seen || !qr || !texOk || quirc_resize(qr, CAM_W, CAM_H) || R_FAILED(camInit())) {
		ldcamClose();
		return false;
	}
	camOk = true;
	CAMU_SetSize(SELECT_OUT1, SIZE_VGA, CONTEXT_A);
	CAMU_SetOutputFormat(SELECT_OUT1, OUTPUT_RGB_565, CONTEXT_A);
	CAMU_SetFrameRate(SELECT_OUT1, FRAME_RATE_15);
	CAMU_SetNoiseFilter(SELECT_OUT1, true);
	CAMU_SetAutoExposure(SELECT_OUT1, true);
	CAMU_SetAutoWhiteBalance(SELECT_OUT1, true);
	CAMU_SetTrimming(PORT_CAM1, false);
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	if (R_SUCCEEDED(svcCreateEvent(&quitEvent, RESET_STICKY))) {
		// the pictures come first, reading them takes what time is left
		takeThread = threadCreate(taker, NULL, 0x4000, prio - 1, -2, false);
		readThread = threadCreate(reader, NULL, 0x10000, prio + 3, -2, false);
	}
	if (!takeThread || !readThread) {
		ldcamClose();
		return false;
	}
	return true;
}

void ldcamClose(void)
{
	quit = true;
	if (quitEvent)
		svcSignalEvent(quitEvent);
	LightEvent_Signal(&pictureEvent);
	if (takeThread) {
		threadJoin(takeThread, U64_MAX);
		threadFree(takeThread);
	}
	if (readThread) {
		LightEvent_Signal(&pictureEvent);
		threadJoin(readThread, U64_MAX);
		threadFree(readThread);
	}
	takeThread = readThread = NULL;
	if (quitEvent)
		svcCloseHandle(quitEvent);
	quitEvent = 0;
	if (camOk)
		camExit();
	camOk = false;
	if (texOk)
		C3D_TexDelete(&tex);
	texOk = false;
	if (qr)
		quirc_destroy(qr);
	qr = NULL;
	free(frame);
	free(seen);
	frame = seen = NULL;
}

size_t ldcamTake(uint8_t *out, size_t size)
{
	LightLock_Lock(&lock);
	size_t n = foundLen <= size ? foundLen : 0;
	memcpy(out, found, n);
	foundLen = 0;
	LightLock_Unlock(&lock);
	return n;
}

void ldcamDraw(float x, float y)
{
	if (!texOk)
		return;
	if (seenNew) {
		// the GPU's tiles of 8x8 pixels, in Z order
		static const u8 z[8] = { 0, 1, 4, 5, 16, 17, 20, 21 };
		u16 *t = tex.data;
		LightLock_Lock(&lock);
		for (int yy = 0; yy < SEEN_H; yy++)
			for (int xx = 0; xx < SEEN_W; xx++)
				t[((yy >> 3) * (512 >> 3) + (xx >> 3)) * 64 + z[xx & 7] + 2 * z[yy & 7]] = seen[yy * SEEN_W + xx];
		seenNew = false;
		LightLock_Unlock(&lock);
		C3D_TexFlush(&tex);
	}
	Tex3DS_SubTexture sub = { SEEN_W, SEEN_H, 0, 1, SEEN_W / 512.0f, 1 - SEEN_H / 256.0f };
	C2D_Image im = { &tex, &sub };
	C2D_DrawImageAt(im, x, y, 0.5f, NULL, 1, 1);
}
