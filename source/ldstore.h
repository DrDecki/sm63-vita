#ifndef LDSTORE_H
#define LDSTORE_H

#include <stdbool.h>
#include <stddef.h>
#include "ldcode.h"

// The levels kept on the SD card: one text file each, the level's code (the
// original kept its one level the same way, in a SharedObject). The files are
// levels/level01.txt to level40.txt: their names are the game's own, never taken
// from a level.

#define LDS_SLOTS 40

typedef struct {
	bool used;
	int w, h;
	char name[LD_MAX_TEXT + 1];
} LdSlot;

// what each slot holds, from the start and the end of its file
void ldStoreList(LdSlot slots[LDS_SLOTS]);
// the code of a slot, malloc'd and ended by a 0; NULL if there is none
char *ldStoreRead(int slot, size_t *len);
// spaces and line ends taken out, as the original does with a pasted code; the new length
size_t ldStoreClean(char *s, size_t len);
// a slot for a code: its number, -1: they are all taken, -2: the card
int ldStoreAdd(const char *code, size_t len);
bool ldStoreDelete(int slot);
// another code in a slot that is taken (the editor's)
bool ldStoreReplace(int slot, const char *code, size_t len);

// Levels from and to a PC: the .txt files put in import/ (found in the folder's own
// list, never by a name out of a level), and export/levelNN.txt, with the level's number
#define LDS_IMPORTS 60
#define LDS_FILE 64
int ldStoreImports(char names[LDS_IMPORTS][LDS_FILE]); // how many; makes the folder
char *ldStoreImport(const char *name, size_t *len);    // as ldStoreRead()
bool ldStoreExport(int slot, const char *code, size_t len);

#endif
