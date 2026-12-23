// Level Designer levels on the SD card (ldstore.h)

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "paths.h"
#include "ldshare.h"
#include "ldstore.h"

#define ROOT_PATH SD_DIR
#define DIR_PATH ROOT_PATH "/levels"
#define TAIL 1600 // a name of LD_MAX_TEXT characters, all escaped (%uXXXX)

static void makeDir(const char *path)
{
	mkdir(SD_ROOT, 0777);
	mkdir(ROOT_PATH, 0777);
	mkdir(path, 0777);
}

static void pathOf(char *out, size_t n, int slot)
{
	snprintf(out, n, DIR_PATH "/level%02d.txt", slot + 1);
}

// a file of a size that can be a level's
static FILE *openLevel(const char *path, long *size)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	if (fseek(f, 0, SEEK_END) || (*size = ftell(f)) <= 0 || *size > (long)LDS_MAX_CODE || fseek(f, 0, SEEK_SET)) {
		fclose(f);
		return NULL;
	}
	return f;
}

static FILE *openSlot(int slot, long *size)
{
	char path[64];
	if (slot < 0 || slot >= LDS_SLOTS)
		return NULL;
	pathOf(path, sizeof path, slot);
	return openLevel(path, size);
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

static char *readAll(FILE *f, long size, size_t *len)
{
	if (!f)
		return NULL;
	char *s = malloc(size + 1);
	size_t n = s ? fread(s, 1, size, f) : 0;
	fclose(f);
	if (n >= 3 && !memcmp(s, "\xEF\xBB\xBF", 3)) // Notepad's mark
		memset(s, ' ', 3);
	if (n)
		n = ldStoreClean(s, n);
	if (!n) {
		free(s);
		return NULL;
	}
	s[n] = 0;
	*len = n;
	return s;
}

char *ldStoreRead(int slot, size_t *len)
{
	long size = 0;
	FILE *f = openSlot(slot, &size);
	return readAll(f, size, len);
}

size_t ldStoreClean(char *s, size_t len)
{
	size_t n = 0;
	for (size_t i = 0; i < len; i++)
		if ((unsigned char)s[i] > ' ')
			s[n++] = s[i];
	return n;
}

// written beside the old one first: the card coming out can't leave half a level
static bool writeLevel(const char *path, const char *code, size_t len)
{
	char tmp[72];
	snprintf(tmp, sizeof tmp, "%s.new", path);
	FILE *f = fopen(tmp, "wb");
	if (!f)
		return false;
	bool ok = fwrite(code, 1, len, f) == len;
	ok = fclose(f) == 0 && ok;
	if (ok) {
		remove(path); // the 3DS's rename doesn't replace
		ok = rename(tmp, path) == 0;
	} else {
		remove(tmp);
	}
	return ok;
}

static bool writeSlot(int slot, const char *code, size_t len)
{
	char path[64];
	pathOf(path, sizeof path, slot);
	return writeLevel(path, code, len);
}

bool ldStoreReplace(int slot, const char *code, size_t len)
{
	return slot >= 0 && slot < LDS_SLOTS && len && len <= LDS_MAX_CODE && writeSlot(slot, code, len);
}

int ldStoreAdd(const char *code, size_t len)
{
	if (!len || len > LDS_MAX_CODE)
		return -2;
	makeDir(DIR_PATH);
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
	if (!writeSlot(slot, code, len))
		return -2;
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

static int byName(const void *a, const void *b)
{
	return strcasecmp(a, b);
}

static bool isImport(const char *name)
{
	size_t n = strlen(name);
	return n > 4 && n < LDS_FILE && *name != '.' && !strcasecmp(name + n - 4, ".txt") && !strpbrk(name, "/\\:");
}

int ldStoreImports(char names[LDS_IMPORTS][LDS_FILE])
{
	int n = 0;
	makeDir(ROOT_PATH "/import");
	DIR *d = opendir(ROOT_PATH "/import");
	if (!d)
		return 0;
	for (struct dirent *e; n < LDS_IMPORTS && (e = readdir(d));)
		if (isImport(e->d_name))
			strcpy(names[n++], e->d_name);
	closedir(d);
	qsort(names, n, LDS_FILE, byName);
	return n;
}

char *ldStoreImport(const char *name, size_t *len)
{
	char path[128];
	long size = 0;
	if (!isImport(name))
		return NULL;
	snprintf(path, sizeof path, ROOT_PATH "/import/%s", name);
	FILE *f = openLevel(path, &size);
	return readAll(f, size, len);
}

bool ldStoreExport(int slot, const char *code, size_t len)
{
	char path[64];
	if (slot < 0 || slot >= LDS_SLOTS || !len || len > LDS_MAX_CODE)
		return false;
	makeDir(ROOT_PATH "/export");
	snprintf(path, sizeof path, ROOT_PATH "/export/level%02d.txt", slot + 1);
	return writeLevel(path, code, len);
}
