#ifndef PORT_LAYER_H
#define PORT_LAYER_H

#include <3ds.h>
#include <citro2d.h>

#include <vitaGL.h>

#define PORT_W 960
#define PORT_H 544

typedef struct {
	u32 held;
	s16 dx, dy;
	bool touching;
	int touchX, touchY;
	s16 rx, ry;
} PortInput;

enum { PORT_GAME, PORT_EDITOR };
void portLayout(int layout);
void portTextureChanged(void);
bool portTouchToBottom(int x, int y, int *outX, int *outY);
bool portPointer(int *x, int *y);
void *portCameraMemory(void);
void platAlignUpload(void);

bool platInit(void);
void platExit(void);
bool platRunning(void);
void platSwap(void);
void platInput(PortInput *in);
u64 platMicros(void);
const char *platPak(void);
bool platAudioStart(void (*mix)(s16 *out, int frames));
void platAudioStop(void);
bool platKeyboard(const SwkbdState *kbd, char *out, size_t size);

bool pakOpen(const char *path);
bool pakRead(const char *name, void **data, size_t *size);
FILE *__real_fopen(const char *path, const char *mode);
void platFileLock(void);
void platFileUnlock(void);

void portLog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#endif
