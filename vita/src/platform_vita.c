#include <port.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <psp2/apputil.h>
#include <psp2/audioout.h>
#include <psp2/common_dialog.h>
#include <psp2/ctrl.h>
#include <psp2/ime_dialog.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/message_dialog.h>
#include <psp2/power.h>
#include <psp2/touch.h>

int _newlib_heap_size_user = 112 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;

#define AUDIO_FRAMES 512

#define CAMERA_BLOCK (5 * 256 * 1024)

static SceUID cameraBlock = -1;
static int audioPort = -1;
static SceUID audioThread = -1;
static volatile bool audioOn;
static void (*audioMix)(s16 *, int);

static SceKernelLwMutexWork fileLock __attribute__((aligned(8)));

__attribute__((constructor)) static void fileLockInit(void)
{
	sceKernelCreateLwMutex(&fileLock, "sm63 files", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
}

void platFileLock(void)
{
	sceKernelLockLwMutex(&fileLock, 1, NULL);
}

void platFileUnlock(void)
{
	sceKernelUnlockLwMutex(&fileLock, 1);
}

FILE *__real_fmemopen(void *data, size_t size, const char *mode);
FILE *__wrap_fmemopen(void *data, size_t size, const char *mode);
FILE *__wrap_fmemopen(void *data, size_t size, const char *mode)
{
	platFileLock();
	FILE *f = __real_fmemopen(data, size, mode);
	platFileUnlock();
	return f;
}

int __real_fclose(FILE *f);
int __wrap_fclose(FILE *f);
int __wrap_fclose(FILE *f)
{
	platFileLock();
	int r = __real_fclose(f);
	platFileUnlock();
	return r;
}

void portLog(const char *fmt, ...)
{
	char line[512];
	va_list a;
	va_start(a, fmt);
	vsnprintf(line, sizeof(line), fmt, a);
	va_end(a);
	sceIoMkdir(SD_ROOT, 0777);
	sceIoMkdir(SD_DIR, 0777);
	FILE *f = fopen(SD_DIR "/log.txt", "a");
	if (f) {
		fprintf(f, "%s\n", line);
		fclose(f);
	}
}

static bool exists(const char *path)
{
	SceIoStat st;
	return sceIoGetstat(path, &st) >= 0;
}

static void clearFrame(bool dialog)
{
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT);
	vglSwapBuffers(dialog);
}

static void fatal(const char *text)
{
	SceMsgDialogUserMessageParam message;
	SceMsgDialogParam param;
	memset(&message, 0, sizeof(message));
	message.buttonType = SCE_MSG_DIALOG_BUTTON_TYPE_OK;
	message.msg = (const SceChar8 *)text;
	sceMsgDialogParamInit(&param);
	param.mode = SCE_MSG_DIALOG_MODE_USER_MSG;
	param.userMsgParam = &message;
	if (sceMsgDialogInit(&param) >= 0) {
		while (sceMsgDialogGetStatus() == SCE_COMMON_DIALOG_STATUS_RUNNING)
			clearFrame(true);
		sceMsgDialogTerm();
	}
	sceKernelExitProcess(0);
}

bool platInit(void)
{
	SceAppUtilInitParam init;
	SceAppUtilBootParam boot;
	SceCommonDialogConfigParam dialog;
	memset(&init, 0, sizeof(init));
	memset(&boot, 0, sizeof(boot));
	sceAppUtilInit(&init, &boot);
	sceCommonDialogConfigParamInit(&dialog);
	sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, (int *)&dialog.language);
	sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, (int *)&dialog.enterButtonAssign);
	sceCommonDialogSetConfigParam(&dialog);
	sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
	sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
	cameraBlock = sceKernelAllocMemBlock("camera", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, CAMERA_BLOCK, NULL);
	vglInitExtended(0, PORT_W, PORT_H, 12 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE);
	vglWaitVblankStart(GL_TRUE);
	if (!exists("ur0:/data/libshacccg.suprx") && !exists("ur0:/data/external/libshacccg.suprx"))
		fatal("libshacccg.suprx is missing.\nInstall it with ShaRKBR33D or VitaDB Downloader and start the game again.");
	return true;
}

void platAlignUpload(void)
{
	uintptr_t at = (uintptr_t)vglAllocFromScratch(16);
	if (at & 15)
		vglAllocFromScratch(16 - (at & 15));
}

void *portCameraMemory(void)
{
	void *base = NULL;
	return cameraBlock >= 0 && sceKernelGetMemBlockBase(cameraBlock, &base) >= 0 ? base : NULL;
}

void platExit(void)
{
	sceKernelExitProcess(0);
}

bool platRunning(void)
{
	return true;
}

void platSwap(void)
{
	vglSwapBuffers(GL_FALSE);
}

static s16 axis(int v)
{
	return (v - 128) * 156 / 127;
}

void platInput(PortInput *in)
{
	static const struct { u32 from, to; } map[] = {
		{ SCE_CTRL_CROSS, KEY_A }, { SCE_CTRL_CIRCLE, KEY_B }, { SCE_CTRL_SQUARE, KEY_X }, { SCE_CTRL_TRIANGLE, KEY_Y },
		{ SCE_CTRL_LTRIGGER, KEY_L }, { SCE_CTRL_RTRIGGER, KEY_R }, { SCE_CTRL_START, KEY_START }, { SCE_CTRL_SELECT, KEY_SELECT },
		{ SCE_CTRL_UP, KEY_DUP }, { SCE_CTRL_DOWN, KEY_DDOWN }, { SCE_CTRL_LEFT, KEY_DLEFT }, { SCE_CTRL_RIGHT, KEY_DRIGHT },
	};
	SceCtrlData pad;
	SceTouchData touch;
	memset(in, 0, sizeof(*in));
	memset(&pad, 0, sizeof(pad));
	memset(&touch, 0, sizeof(touch));
	pad.lx = pad.ly = pad.rx = pad.ry = 128;
	sceCtrlPeekBufferPositive(0, &pad, 1);
	for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
		if (pad.buttons & map[i].from)
			in->held |= map[i].to;
	if (pad.ry < 64)
		in->held |= KEY_ZR;
	if (pad.ry > 192)
		in->held |= KEY_ZL;
	in->dx = axis(pad.lx);
	in->dy = -axis(pad.ly);
	in->rx = axis(pad.rx);
	in->ry = axis(pad.ry);
	sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
	if (touch.reportNum > 0) {
		in->touching = true;
		in->touchX = touch.report[0].x / 2;
		in->touchY = touch.report[0].y / 2;
	}
}

u64 platMicros(void)
{
	return sceKernelGetProcessTimeWide();
}

const char *platPak(void)
{
	return "app0:sm63.pak";
}

void osSetSpeedupEnable(bool enable)
{
	if (!enable)
		return;
	scePowerSetArmClockFrequency(444);
	scePowerSetBusClockFrequency(222);
	scePowerSetGpuClockFrequency(222);
	scePowerSetGpuXbarClockFrequency(166);
}

static int audioLoop(SceSize size, void *arg)
{
	static s16 out[2][AUDIO_FRAMES * 2];
	int k = 0;
	(void)size;
	(void)arg;
	while (audioOn) {
		audioMix(out[k], AUDIO_FRAMES);
		sceAudioOutOutput(audioPort, out[k]);
		k ^= 1;
	}
	return 0;
}

bool platAudioStart(void (*mix)(s16 *, int))
{
	audioPort = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, AUDIO_FRAMES, 48000, SCE_AUDIO_OUT_MODE_STEREO);
	if (audioPort < 0) {
		portLog("audio port 0x%08X", audioPort);
		return false;
	}
	audioMix = mix;
	audioOn = true;
	audioThread = sceKernelCreateThread("sm63 audio", audioLoop, 0x10000100 - 32, 64 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL);
	if (audioThread < 0 || sceKernelStartThread(audioThread, 0, NULL) < 0) {
		portLog("audio thread 0x%08X", audioThread);
		sceAudioOutReleasePort(audioPort);
		return false;
	}
	return true;
}

void platAudioStop(void)
{
	audioOn = false;
	sceKernelWaitThreadEnd(audioThread, NULL, NULL);
	sceKernelDeleteThread(audioThread);
	sceAudioOutReleasePort(audioPort);
}

static void toUtf16(u16 *out, size_t max, const char *s)
{
	size_t n = 0;
	const u8 *p = (const u8 *)(s ? s : "");
	while (*p && n + 1 < max) {
		u32 c = *p++;
		int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
		if (more)
			c &= 0x3F >> more;
		while (more-- && (*p & 0xC0) == 0x80)
			c = c << 6 | (*p++ & 0x3F);
		out[n++] = c > 0xFFFF ? '?' : c;
	}
	out[n] = 0;
}

static void toUtf8(char *out, size_t size, const u16 *s)
{
	size_t n = 0;
	for (; *s; s++) {
		u32 c = *s;
		size_t need = c < 0x80 ? 1 : c < 0x800 ? 2 : 3;
		if (n + need >= size)
			break;
		if (need == 1) {
			out[n++] = c;
		} else if (need == 2) {
			out[n++] = 0xC0 | c >> 6;
			out[n++] = 0x80 | (c & 0x3F);
		} else {
			out[n++] = 0xE0 | c >> 12;
			out[n++] = 0x80 | (c >> 6 & 0x3F);
			out[n++] = 0x80 | (c & 0x3F);
		}
	}
	out[n] = 0;
}

bool platKeyboard(const SwkbdState *kbd, char *out, size_t size)
{
	static u16 title[SCE_IME_DIALOG_MAX_TITLE_LENGTH + 1], initial[SCE_IME_DIALOG_MAX_TEXT_LENGTH + 1], text[SCE_IME_DIALOG_MAX_TEXT_LENGTH + 1];
	SceImeDialogParam param;
	toUtf16(title, SCE_IME_DIALOG_MAX_TITLE_LENGTH, kbd->hint);
	toUtf16(initial, SCE_IME_DIALOG_MAX_TEXT_LENGTH, kbd->initial);
	memset(text, 0, sizeof(text));
	sceImeDialogParamInit(&param);
	param.type = kbd->type == SWKBD_TYPE_NUMPAD ? SCE_IME_TYPE_EXTENDED_NUMBER : SCE_IME_TYPE_DEFAULT;
	param.title = title;
	param.maxTextLength = kbd->letters > 0 && kbd->letters < SCE_IME_DIALOG_MAX_TEXT_LENGTH ? kbd->letters : SCE_IME_DIALOG_MAX_TEXT_LENGTH;
	param.initialText = initial;
	param.inputTextBuffer = text;
	int r = sceImeDialogInit(&param);
	if (r < 0) {
		portLog("keyboard 0x%08X", r);
		return false;
	}
	while (sceImeDialogGetStatus() == SCE_COMMON_DIALOG_STATUS_RUNNING)
		clearFrame(true);
	SceImeDialogResult result;
	memset(&result, 0, sizeof(result));
	sceImeDialogGetResult(&result);
	sceImeDialogTerm();
	if (result.button != SCE_IME_DIALOG_BUTTON_ENTER)
		return false;
	toUtf8(out, size, text);
	return true;
}

struct PortThread {
	SceUID id;
	void (*entry)(void *);
	void *arg;
};

static int threadRun(SceSize size, void *arg)
{
	(void)size;
	Thread t = *(Thread *)arg;
	t->entry(t->arg);
	return 0;
}

Thread threadCreate(void (*entry)(void *), void *arg, size_t stack, int prio, int core, bool detached)
{
	(void)core;
	(void)detached;
	Thread t = malloc(sizeof(*t));
	if (!t)
		return NULL;
	t->entry = entry;
	t->arg = arg;
	int behind = prio - 0x30;
	int mask = behind == 1 ? SCE_KERNEL_CPU_MASK_USER_1 : SCE_KERNEL_CPU_MASK_USER_2;
	int after = behind * 12 > 31 ? 31 : behind * 12;
	t->id = sceKernelCreateThread("sm63 worker", threadRun, 0x10000100 + after, stack < 0x10000 ? 0x10000 : stack, 0, mask, NULL);
	if (t->id < 0 || sceKernelStartThread(t->id, sizeof(t), &t) < 0) {
		portLog("thread 0x%08X", t->id);
		free(t);
		return NULL;
	}
	return t;
}

Result threadJoin(Thread t, u64 timeout)
{
	(void)timeout;
	return sceKernelWaitThreadEnd(t->id, NULL, NULL);
}

void threadFree(Thread t)
{
	sceKernelDeleteThread(t->id);
	free(t);
}

void svcSleepThread(s64 ns)
{
	sceKernelDelayThread(ns < 1000 ? 1 : ns / 1000);
}

void LightLock_Init(LightLock *l)
{
	l->impl = memalign(8, sizeof(SceKernelLwMutexWork));
	sceKernelCreateLwMutex(l->impl, "sm63 lock", 0, 0, NULL);
}

void LightLock_Lock(LightLock *l)
{
	sceKernelLockLwMutex(l->impl, 1, NULL);
}

void LightLock_Unlock(LightLock *l)
{
	sceKernelUnlockLwMutex(l->impl, 1);
}

void LightEvent_Init(LightEvent *e, int reset)
{
	(void)reset;
	e->impl = (void *)(intptr_t)sceKernelCreateSema("sm63 event", 0, 0, 1, NULL);
}

void LightEvent_Signal(LightEvent *e)
{
	sceKernelSignalSema((SceUID)(intptr_t)e->impl, 1);
}

void LightEvent_Wait(LightEvent *e)
{
	sceKernelWaitSema((SceUID)(intptr_t)e->impl, 1, NULL);
}
