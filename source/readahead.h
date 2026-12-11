#ifndef READAHEAD_H
#define READAHEAD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

// Files read ahead of time, on threads of their own: the next room's pictures
// and masks while the transition covers the screen, the tiles that the view is
// coming to, the films' next sheets. A picture (.t3x) comes out inflated (zlib
// or tex3ds's own compression), ready for C2D_SpriteSheetLoadFromMem(); any
// other file as it is. Whatever isn't ready when it's needed is read the usual
// way, right then.

// how soon it's needed (wanted again every frame by the streams). LOAD_IDLE:
// what may be needed some time (a nozzle, a sound), read only into room that is
// free, and the first to go when anything else needs that room
enum { LOAD_NOW, LOAD_SOON, LOAD_LATER, LOAD_IDLE };

bool aheadInit(void);
void aheadExit(void);
// the threads are there
bool aheadRunning(void);
// read it ahead; a path already wanted keeps its place, with the lower prio
void aheadWant(const char *path, int prio);
// it has been read
bool aheadReady(const char *path);
// its bytes, if it was read ahead (waits while a thread is reading it): the
// caller frees them. False if it wasn't wanted, or couldn't be read
bool aheadTake(const char *path, void **data, size_t *size);
// once a frame: what hasn't been wanted for a while is let go
void aheadTick(void);
// lets go of all that wasn't wanted on this frame (a room has started: what
// was read for the last one, or for a way out not taken)
void aheadForget(void);
// fopen(path, "rb"), from memory if it was read ahead; closed with aheadClose()
FILE *aheadOpen(const char *path);
void aheadClose(FILE *f);
// a picture's bytes, inflated (what the threads do), for one that wasn't read ahead
bool aheadRead(const char *path, void **data, size_t *size);
// the sheets the game has now, by path (C2D_SpriteSheetLoad / Free)
bool aheadLive(const char *path);
void aheadSheetLoaded(const void *sheet, const char *path);
void aheadSheetFreed(const void *sheet);
// how many files were taken ready, and how many had to be read right then
void aheadStats(int *hits, int *misses, size_t *held);

#endif
