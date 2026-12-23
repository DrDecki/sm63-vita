#ifndef PORT_3DS_H
#define PORT_3DS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
typedef volatile u32 vu32;
typedef s32 Result;
typedef u32 Handle;

#define BIT(n) (1U << (n))
#define U64_MAX UINT64_MAX
#define R_FAILED(r) ((r) < 0)
#define R_SUCCEEDED(r) ((r) >= 0)
#define SYSCLOCK_ARM11 268111856
#define CUR_THREAD_HANDLE 0xFFFF8000

enum {
	KEY_A = BIT(0), KEY_B = BIT(1), KEY_SELECT = BIT(2), KEY_START = BIT(3),
	KEY_DRIGHT = BIT(4), KEY_DLEFT = BIT(5), KEY_DUP = BIT(6), KEY_DDOWN = BIT(7),
	KEY_R = BIT(8), KEY_L = BIT(9), KEY_X = BIT(10), KEY_Y = BIT(11),
	KEY_ZL = BIT(14), KEY_ZR = BIT(15), KEY_TOUCH = BIT(20),
	KEY_CPAD_RIGHT = BIT(28), KEY_CPAD_LEFT = BIT(29), KEY_CPAD_UP = BIT(30), KEY_CPAD_DOWN = BIT(31),
	KEY_UP = KEY_DUP | KEY_CPAD_UP, KEY_DOWN = KEY_DDOWN | KEY_CPAD_DOWN,
	KEY_LEFT = KEY_DLEFT | KEY_CPAD_LEFT, KEY_RIGHT = KEY_DRIGHT | KEY_CPAD_RIGHT,
};

typedef struct { u16 px, py; } touchPosition;
typedef struct { s16 dx, dy; } circlePosition;

void hidScanInput(void);
u32 hidKeysHeld(void);
u32 hidKeysDown(void);
void hidTouchRead(touchPosition *pos);
void hidCircleRead(circlePosition *pos);

bool aptMainLoop(void);
Result APT_CheckNew3DS(bool *out);
Result APT_SetAppCpuTimeLimit(u32 percent);

u64 osGetTime(void);
void osSetSpeedupEnable(bool enable);
enum { MEMREGION_APPLICATION = 1 };
u32 osGetMemRegionSize(int region);

u64 svcGetSystemTick(void);
void svcSleepThread(s64 ns);
Result svcGetThreadPriority(s32 *out, Handle thread);

typedef struct PortThread *Thread;
Thread threadCreate(void (*entry)(void *), void *arg, size_t stack, int prio, int core, bool detached);
Result threadJoin(Thread thread, u64 timeout);
void threadFree(Thread thread);

typedef struct { void *impl; } LightLock;
typedef struct { void *impl; } LightEvent;
enum { RESET_ONESHOT, RESET_STICKY };
void LightLock_Init(LightLock *lock);
void LightLock_Lock(LightLock *lock);
void LightLock_Unlock(LightLock *lock);
void LightEvent_Init(LightEvent *event, int reset);
void LightEvent_Signal(LightEvent *event);
void LightEvent_Wait(LightEvent *event);

void *linearAlloc(size_t size);
void linearFree(void *mem);
u32 linearSpaceFree(void);

Result romfsInit(void);
Result romfsExit(void);

typedef enum { GFX_TOP, GFX_BOTTOM } gfxScreen_t;
typedef enum { GFX_LEFT, GFX_RIGHT } gfx3dSide_t;
enum { GSP_BGR8_OES = 1 };
void gfxInitDefault(void);
void gfxExit(void);
void gfxSetScreenFormat(gfxScreen_t screen, int format);
void gfxSetDoubleBuffering(gfxScreen_t screen, bool enable);
void *consoleInit(gfxScreen_t screen, void *console);
void consoleClear(void);

enum { NDSP_OUTPUT_MONO, NDSP_OUTPUT_STEREO };
enum { NDSP_INTERP_POLYPHASE, NDSP_INTERP_LINEAR, NDSP_INTERP_NONE };
enum { NDSP_FORMAT_MONO_PCM16 = 1, NDSP_FORMAT_STEREO_PCM16 };
enum { NDSP_WBUF_FREE, NDSP_WBUF_QUEUED, NDSP_WBUF_PLAYING, NDSP_WBUF_DONE };
typedef struct ndspWaveBuf {
	union {
		s16 *data_pcm16;
		const void *data_vaddr;
	};
	u32 nsamples;
	bool looping;
	volatile u8 status;
	struct ndspWaveBuf *next;
} ndspWaveBuf;
Result ndspInit(void);
void ndspExit(void);
void ndspSetOutputMode(int mode);
void ndspSetCallback(void (*callback)(void *), void *arg);
void ndspChnReset(int id);
void ndspChnSetInterp(int id, int type);
void ndspChnSetRate(int id, float rate);
void ndspChnSetFormat(int id, u16 format);
void ndspChnSetMix(int id, float mix[12]);
bool ndspChnIsPlaying(int id);
void ndspChnWaveBufClear(int id);
void ndspChnWaveBufAdd(int id, ndspWaveBuf *buf);
#define DSP_FlushDataCache(address, size) ((void)(address), (void)(size))

enum { SWKBD_TYPE_NORMAL, SWKBD_TYPE_QWERTY, SWKBD_TYPE_NUMPAD, SWKBD_TYPE_WESTERN };
enum { SWKBD_ANYTHING, SWKBD_NOTEMPTY, SWKBD_NOTEMPTY_NOTBLANK };
enum { SWKBD_DEFAULT_QWERTY = BIT(9) };
typedef enum { SWKBD_BUTTON_NONE, SWKBD_BUTTON_LEFT, SWKBD_BUTTON_MIDDLE, SWKBD_BUTTON_RIGHT, SWKBD_BUTTON_CONFIRM = SWKBD_BUTTON_RIGHT } SwkbdButton;
typedef struct {
	int type, letters, valid;
	const char *hint, *initial;
} SwkbdState;
void swkbdInit(SwkbdState *kbd, int type, int buttons, int letters);
void swkbdSetHintText(SwkbdState *kbd, const char *text);
void swkbdSetInitialText(SwkbdState *kbd, const char *text);
void swkbdSetFeatures(SwkbdState *kbd, u32 features);
void swkbdSetNumpadKeys(SwkbdState *kbd, int left, int right);
void swkbdSetValidation(SwkbdState *kbd, int valid, u32 filter, int digits);
SwkbdButton swkbdInputText(SwkbdState *kbd, char *out, size_t size);

#endif
