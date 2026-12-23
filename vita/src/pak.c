#include <port.h>
#include <stdlib.h>
#include <psp2/io/fcntl.h>

typedef struct { u32 name, at, size; } Entry;
typedef struct { u32 at, size, pos; } Cookie;

static SceUID file = -1;
static u32 count;
static Entry *entries;
static char *names;

bool pakOpen(const char *path)
{
	u32 head[4];
	file = sceIoOpen(path, SCE_O_RDONLY, 0);
	if (file < 0 || sceIoPread(file, head, 16, 0) != 16 || memcmp(head, "SM6P", 4))
		return false;
	count = head[1];
	entries = malloc(count * sizeof(Entry));
	names = malloc(head[2]);
	return entries && names && sceIoPread(file, entries, count * sizeof(Entry), 16) == (int)(count * sizeof(Entry)) &&
	       sceIoPread(file, names, head[2], 16 + count * sizeof(Entry)) == (int)head[2];
}

static const Entry *find(const char *name)
{
	int lo = 0, hi = (int)count - 1;
	while (lo <= hi) {
		int mid = (lo + hi) / 2, c = strcmp(name, names + entries[mid].name);
		if (!c)
			return &entries[mid];
		if (c < 0)
			hi = mid - 1;
		else
			lo = mid + 1;
	}
	return NULL;
}

bool pakRead(const char *name, void **data, size_t *size)
{
	const Entry *e = find(name);
	void *d = e ? malloc(e->size ? e->size : 1) : NULL;
	if (!d)
		return false;
	if (sceIoPread(file, d, e->size, e->at) != (int)e->size) {
		free(d);
		return false;
	}
	*data = d;
	*size = e->size;
	return true;
}

static ssize_t cookieRead(void *arg, char *out, size_t size)
{
	Cookie *c = arg;
	if (size > c->size - c->pos)
		size = c->size - c->pos;
	int n = size ? sceIoPread(file, out, size, c->at + c->pos) : 0;
	if (n < 0)
		return -1;
	c->pos += n;
	return n;
}

static int cookieSeek(void *arg, off_t *at, int whence)
{
	Cookie *c = arg;
	s64 to = *at + (whence == SEEK_CUR ? c->pos : whence == SEEK_END ? c->size : 0);
	if (to < 0 || to > c->size)
		return -1;
	*at = c->pos = to;
	return 0;
}

static int cookieClose(void *arg)
{
	free(arg);
	return 0;
}

FILE *__wrap_fopen(const char *path, const char *mode);
FILE *__wrap_fopen(const char *path, const char *mode)
{
	if (strncmp(path, "romfs:/", 7)) {
		platFileLock();
		FILE *real = __real_fopen(path, mode);
		platFileUnlock();
		return real;
	}
	const Entry *e = find(path + 7);
	Cookie *c = e ? malloc(sizeof(*c)) : NULL;
	if (!c)
		return NULL;
	*c = (Cookie){ e->at, e->size, 0 };
	platFileLock();
	FILE *f = fopencookie(c, "rb", (cookie_io_functions_t){ .read = cookieRead, .seek = cookieSeek, .close = cookieClose });
	platFileUnlock();
	if (!f) {
		free(c);
		return NULL;
	}
	setvbuf(f, NULL, _IOFBF, 16384);
	return f;
}
