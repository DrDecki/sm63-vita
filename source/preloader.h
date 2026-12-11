#ifndef PRELOADER_H
#define PRELOADER_H

#include <3ds.h>
#include <stdbool.h>

// The original's preloader (the root's frame 0, " Menu/Preloader Mario Running"):
// Mario runs on a white page and picks up the coins that come from the right, bumps
// the three ? blocks, and when he has 100 coins "Done Loading" flashes in. The game
// is all there from the start (percentloaded = 100, as when the original runs from
// the disk), so Skip (A or START here) works at once.
bool preloaderOpen(void);
void preloaderClose(void);
// one tick (32 a second); false once the root goes on (_root.play()): the disclaimer
bool preloaderUpdate(u32 down);
void preloaderDraw(void);
// the Skip button shows (once its fade in has started)
bool preloaderCanSkip(void);

#endif
