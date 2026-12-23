#include <port.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdlib.h>

static PortInput now;
static u32 before;
static touchPosition touch;
static float pointX = 212, pointY = 120;
static bool pointing;

void hidScanInput(void)
{
	before = now.held;
	platInput(&now);
	int x, y;
	if (now.touching && portTouchToBottom(now.touchX, now.touchY, &x, &y)) {
		touch.px = x;
		touch.py = y;
		now.held |= KEY_TOUCH;
		pointing = false;
	} else if (portTouchToBottom(0, 0, &x, &y)) {
		if (abs(now.rx) > 24 || abs(now.ry) > 24) {
			pointX = fminf(fmaxf(pointX + now.rx * abs(now.rx) / 5000.0f, 0), 423);
			pointY = fminf(fmaxf(pointY + now.ry * abs(now.ry) / 5000.0f, 0), 239);
			pointing = true;
		}
		if (pointing && now.held & KEY_A) {
			touch.px = pointX;
			touch.py = pointY;
			now.held |= KEY_TOUCH;
		}
	}
	if (now.dx > 40)
		now.held |= KEY_CPAD_RIGHT;
	if (now.dx < -40)
		now.held |= KEY_CPAD_LEFT;
	if (now.dy > 40)
		now.held |= KEY_CPAD_UP;
	if (now.dy < -40)
		now.held |= KEY_CPAD_DOWN;
}

bool portPointer(int *x, int *y)
{
	*x = pointX;
	*y = pointY;
	return pointing;
}

u32 hidKeysHeld(void)
{
	return now.held;
}

u32 hidKeysDown(void)
{
	return now.held & ~before;
}

void hidTouchRead(touchPosition *pos)
{
	*pos = touch;
	if (!(now.held & KEY_TOUCH))
		pos->px = pos->py = 0;
}

void hidCircleRead(circlePosition *pos)
{
	pos->dx = now.dx;
	pos->dy = now.dy;
}

bool aptMainLoop(void)
{
	return platRunning();
}

Result APT_CheckNew3DS(bool *out)
{
	*out = true;
	return 0;
}

Result APT_SetAppCpuTimeLimit(u32 percent)
{
	(void)percent;
	return 0;
}

u64 osGetTime(void)
{
	return platMicros() / 1000;
}

u32 osGetMemRegionSize(int region)
{
	(void)region;
	return 256 << 20;
}

u64 svcGetSystemTick(void)
{
	return platMicros() * 268111856ULL / 1000000ULL;
}

Result svcGetThreadPriority(s32 *out, Handle thread)
{
	(void)thread;
	*out = 0x30;
	return 0;
}

void *linearAlloc(size_t size)
{
	return malloc(size);
}

void linearFree(void *mem)
{
	free(mem);
}

u32 linearSpaceFree(void)
{
	return 64 << 20;
}

Result romfsInit(void)
{
	if (!pakOpen(platPak())) {
		portLog("missing %s", platPak());
		return -1;
	}
	return 0;
}

Result romfsExit(void)
{
	return 0;
}

void gfxInitDefault(void)
{
	platInit();
}

void gfxExit(void)
{
	platExit();
}

void gfxSetScreenFormat(gfxScreen_t screen, int format)
{
	(void)screen;
	(void)format;
}

void gfxSetDoubleBuffering(gfxScreen_t screen, bool enable)
{
	(void)screen;
	(void)enable;
}

void *consoleInit(gfxScreen_t screen, void *console)
{
	(void)screen;
	return console;
}

void consoleClear(void)
{
}

void swkbdInit(SwkbdState *kbd, int type, int buttons, int letters)
{
	(void)buttons;
	*kbd = (SwkbdState){ .type = type, .letters = letters };
}

void swkbdSetHintText(SwkbdState *kbd, const char *text)
{
	kbd->hint = text;
}

void swkbdSetInitialText(SwkbdState *kbd, const char *text)
{
	kbd->initial = text;
}

void swkbdSetFeatures(SwkbdState *kbd, u32 features)
{
	(void)kbd;
	(void)features;
}

void swkbdSetNumpadKeys(SwkbdState *kbd, int left, int right)
{
	(void)kbd;
	(void)left;
	(void)right;
}

void swkbdSetValidation(SwkbdState *kbd, int valid, u32 filter, int digits)
{
	(void)filter;
	(void)digits;
	kbd->valid = valid;
}

SwkbdButton swkbdInputText(SwkbdState *kbd, char *out, size_t size)
{
	char *text = malloc(size);
	if (!text)
		return SWKBD_BUTTON_LEFT;
	bool ok = platKeyboard(kbd, text, size);
	if (ok && kbd->valid == SWKBD_NOTEMPTY_NOTBLANK && !text[strspn(text, " \t\r\n")])
		ok = false;
	if (ok)
		memcpy(out, text, strlen(text) + 1);
	free(text);
	return ok ? SWKBD_BUTTON_CONFIRM : SWKBD_BUTTON_LEFT;
}
