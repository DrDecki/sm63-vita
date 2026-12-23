#include <port.h>
#include <psp2/camera.h>
#include <psp2/kernel/dmac.h>
#include <malloc.h>
#include <stdlib.h>
#include "../../source/ldcam.h"
#include "../../source/qr/quirc.h"

#define CAM_W 640
#define CAM_H 480
#define SEEN_W 320
#define SEEN_H 240

static Thread takeThread, readThread;
static LightLock lock;
static LightEvent pictureEvent;
static bool made, camOk;
static volatile bool quit, reading, seenNew;
static struct quirc *qr;
static u32 *seen, *frame;
static void *cameraMemory;
static int error;
static uint8_t found[QUIRC_MAX_PAYLOAD];
static size_t foundLen;
static C3D_Tex tex;

static void keepFrame(void)
{
	LightLock_Lock(&lock);
	for (int y = 0; y < SEEN_H; y++)
		for (int x = 0; x < SEEN_W; x++)
			seen[y * SEEN_W + x] = frame[y * 2 * CAM_W + x * 2] | 0xFF000000;
	seenNew = true;
	LightLock_Unlock(&lock);
	if (reading)
		return;
	uint8_t *g = quirc_begin(qr, NULL, NULL);
	for (int i = 0; i < CAM_W * CAM_H; i++) {
		u32 p = frame[i];
		g[i] = ((p & 255) + (p >> 8 & 255) * 2 + (p >> 16 & 255)) >> 2;
	}
	reading = true;
	LightEvent_Signal(&pictureEvent);
}

static void taker(void *arg)
{
	(void)arg;
	while (!quit) {
		SceCameraRead r;
		memset(&r, 0, sizeof(r));
		r.size = sizeof(r);
		if (sceCameraRead(SCE_CAMERA_DEVICE_BACK, &r) < 0 || r.status) {
			svcSleepThread(10000000);
			continue;
		}
		sceDmacMemcpy(frame, cameraMemory, CAM_W * CAM_H * 4);
		keepFrame();
	}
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
			if (e == QUIRC_ERROR_DATA_ECC) {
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
	SceCameraInfo info;
	quit = reading = seenNew = false;
	foundLen = 0;
	if (!made) {
		LightLock_Init(&lock);
		LightEvent_Init(&pictureEvent, RESET_ONESHOT);
		made = true;
	}
	seen = calloc(SEEN_W * SEEN_H, 4);
	frame = memalign(64, CAM_W * CAM_H * 4);
	cameraMemory = portCameraMemory();
	error = 1;
	qr = quirc_new();
	if (!seen || !frame || !cameraMemory || !qr || quirc_resize(qr, CAM_W, CAM_H)) {
		ldcamClose();
		return false;
	}
	memset(&info, 0, sizeof(info));
	info.size = sizeof(info);
	info.format = SCE_CAMERA_FORMAT_ABGR;
	info.resolution = SCE_CAMERA_RESOLUTION_640_480;
	info.framerate = SCE_CAMERA_FRAMERATE_30_FPS;
	info.sizeIBase = CAM_W * CAM_H * 4;
	info.pIBase = cameraMemory;
	int r = sceCameraOpen(SCE_CAMERA_DEVICE_BACK, &info);
	if (r == (int)SCE_CAMERA_ERROR_ALREADY_OPEN) {
		sceCameraClose(SCE_CAMERA_DEVICE_BACK);
		r = sceCameraOpen(SCE_CAMERA_DEVICE_BACK, &info);
	}
	error = r;
	if (r < 0) {
		portLog("camera 0x%08X", r);
		ldcamClose();
		return false;
	}
	camOk = true;
	r = sceCameraStart(SCE_CAMERA_DEVICE_BACK);
	error = r;
	if (r < 0) {
		portLog("camera start 0x%08X", r);
		ldcamClose();
		return false;
	}
	GLuint id = 0;
	glGenTextures(1, &id);
	glBindTexture(GL_TEXTURE_2D, id);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SEEN_W, SEEN_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, seen);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	tex = (C3D_Tex){ id, SEEN_W, SEEN_H };
	portTextureChanged();
	takeThread = threadCreate(taker, NULL, 0x4000, 0x31, 0, false);
	readThread = threadCreate(reader, NULL, 0x10000, 0x32, 0, false);
	if (!takeThread || !readThread) {
		error = 2;
		ldcamClose();
		return false;
	}
	return true;
}

int ldcamError(void)
{
	return error;
}

void ldcamClose(void)
{
	quit = true;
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
	if (camOk) {
		sceCameraStop(SCE_CAMERA_DEVICE_BACK);
		sceCameraClose(SCE_CAMERA_DEVICE_BACK);
	}
	camOk = false;
	if (tex.id) {
		glDeleteTextures(1, &tex.id);
		portTextureChanged();
	}
	tex.id = 0;
	if (qr)
		quirc_destroy(qr);
	qr = NULL;
	free(seen);
	free(frame);
	seen = frame = NULL;
	cameraMemory = NULL;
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
	static const Tex3DS_SubTexture sub = { SEEN_W, SEEN_H, 0, 1, 1, 0 };
	if (!tex.id)
		return;
	if (seenNew) {
		C2D_Flush();
		LightLock_Lock(&lock);
		glBindTexture(GL_TEXTURE_2D, tex.id);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SEEN_W, SEEN_H, GL_RGBA, GL_UNSIGNED_BYTE, seen);
		seenNew = false;
		LightLock_Unlock(&lock);
		portTextureChanged();
	}
	C2D_DrawImageAt((C2D_Image){ &tex, &sub }, x, y, 0.5f, NULL, 1, 1);
}
