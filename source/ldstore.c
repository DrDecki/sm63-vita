// Level Designer levels on the SD card (ldstore.h)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "ldshare.h"
#include "ldstore.h"

#define DIR_PATH "sdmc:/3ds/sm63_3ds/levels"
#define TAIL 1600 // a name of LD_MAX_TEXT characters, all escaped (%uXXXX)

static void pathOf(char *out, size_t n, int slot)
{
	snprintf(out, n, DIR_PATH "/level%02d.txt", slot + 1);
}

static FILE *openSlot(int slot, long *size)
{
	char path[64];
	if (slot < 0 || slot >= LDS_SLOTS)
		return NULL;
	pathOf(path, sizeof path, slot);
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	if (fseek(f, 0, SEEK_END) || (*size = ftell(f)) <= 0 || *size > (long)LDS_MAX_CODE || fseek(f, 0, SEEK_SET)) {
		fclose(f);
		return NULL;
	}
	return f;
}

void ldStoreList(LdSlot slots[LDS_SLOTS])
{
	for (int i = 0; i < LDS_SLOTS; i++) {
		LdSlot *s = &slots[i];
		memset(s, 0, sizeof *s);
		long size;
		FILE *f = openSlot(i, &size);
		if (!f)
			continue;
		char b[TAIL + 1];
		size_t n = fread(b, 1, 16, f);
		b[n] = 0;
		int w = 0, h = 0;
		if (sscanf(b, "%3dx%3d~", &w, &h) == 2) {
			s->w = w;
			s->h = h;
		}
		long from = size > TAIL ? size - TAIL : 0;
		n = fseek(f, from, SEEK_SET) ? 0 : fread(b, 1, TAIL, f);
		fclose(f);
		while (n && (unsigned char)b[n - 1] <= ' ')
			n--;
		b[n] = 0;
		const char *name = strrchr(b, '~');
		if (name)
			ldUnescape(name + 1, b + n - (name + 1), s->name, sizeof s->name);
		s->used = true;
	}
}

char *ldStoreRead(int slot, size_t *len)
{
	long size;
	FILE *f = openSlot(slot, &size);
	if (!f)
		return NULL;
	char *s = malloc(size + 1);
	size_t n = s ? fread(s, 1, size, f) : 0;
	fclose(f);
	while (n && (unsigned char)s[n - 1] <= ' ') // an editor's last line
		n--;
	if (!n) {
		free(s);
		return NULL;
	}
	s[n] = 0;
	*len = n;
	return s;
}

int ldStoreAdd(const char *code, size_t len)
{
	if (!len || len > LDS_MAX_CODE)
		return -2;
	mkdir("sdmc:/3ds", 0777);
	mkdir("sdmc:/3ds/sm63_3ds", 0777);
	mkdir(DIR_PATH, 0777);
	char path[64];
	int slot = 0;
	for (; slot < LDS_SLOTS; slot++) {
		pathOf(path, sizeof path, slot);
		FILE *f = fopen(path, "rb"); // even one that can't be read as a level is kept
		if (!f)
			break;
		fclose(f);
	}
	if (slot == LDS_SLOTS)
		return -1;
	FILE *f = fopen(path, "wb");
	if (!f)
		return -2;
	bool ok = fwrite(code, 1, len, f) == len;
	ok = fclose(f) == 0 && ok;
	if (!ok) {
		remove(path);
		return -2;
	}
	return slot;
}

bool ldStoreDelete(int slot)
{
	char path[64];
	if (slot < 0 || slot >= LDS_SLOTS)
		return false;
	pathOf(path, sizeof path, slot);
	return remove(path) == 0;
}
