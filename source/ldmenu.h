#ifndef LDMENU_H
#define LDMENU_H

#include <3ds.h>
#include <citro2d.h>
#include <stdbool.h>
#include <stddef.h>

// The Level Designer's screen of Extras: the levels kept on the SD card, to play,
// to change, to share (QR codes, a file) or to delete, and the ways a new one comes
// in (the editor, the keyboard, the camera and files). The original opened its designer from here (its
// "LDMenu"); the layout is the port's, with the designer's own look.

// list: the levels read from the card too (not for the button in Extras alone)
bool ldmenuOpen(bool list);
void ldmenuClose(void);
// LDM_EDIT: ldmenuSlot()'s level, or a new one
typedef enum { LDM_STAY, LDM_BACK, LDM_PLAY, LDM_EDIT } LdmenuResult;
LdmenuResult ldmenuUpdate(u32 down); // a tick
void ldmenuDraw(void);               // over the menus' ground
// LDM_PLAY: the level's code, kept until the next one is picked
const char *ldmenuCode(size_t *len);
int ldmenuSlot(void); // LDM_EDIT: -1 for a new level (ldmenuCode() is empty)
// what can be done with a slot's level, as if it had been picked
void ldmenuShow(int slot);
// a line said under the list ("" for none)
void ldmenuSay(const char *s);
// the designer's button in Extras: (x, y) in the menu's coordinates
void ldmenuButton(bool open, float x, float y, float scale, float rot);
void ldPlayButton(C2D_TextBuf buf, float x, float y, float w, float h);

#endif
