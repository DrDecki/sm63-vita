#ifndef OBJECTS_H
#define OBJECTS_H

#include <citro2d.h>
#include "room.h"
#include "mario.h"

typedef enum {
	ICON_RED_COIN,  // origin at its center
	ICON_STAR_COIN, // the full size coin, origin at its center
	ICON_STAR_COIN_HUD, // the coin at 75%, origin at its center
	ICON_SHINE,     // the HUD bitmap, origin at its top-left corner
} ObjectIcon;

// red coins and Star Coins
bool objectsInit(const Room *room);
void objectsExit(void);
C2D_SpriteSheet objectsSheet(void);
// port: the colors of an instance's AdjustColorFilter ("tint=<n>" in its settings,
// tools/export_tints.py) for what's drawn next, 0 for none
void objectsSetTint(int tint);
int objectsTintOf(const char *params);
// an image of the objects atlas, in the tint set
C2D_Image objectsImage(int image);
void objectsUpdate(Mario *m);
void objectsDraw(float camX, float camY);
// any image of the objects atlas (object_sprites.h), its origin at (x, y)
void objectsDrawSprite(int idx, float x, float y);
void objectsDrawSpriteScaled(int idx, float x, float y, float scale);
void objectsDrawSpriteAlpha(int idx, float x, float y, float scale, float alpha);
// scaled (negative to mirror) and turned (degrees) around its origin, tinted or not
// what's drawn next turns by `angle` degrees around (x, y) on the screen, until
// C2D_ViewRestore(saved)
void objectsTurnView(C3D_Mtx *saved, float x, float y, float angle);
void objectsDrawSpriteEx(int idx, float x, float y, float sx, float sy, float angle, const C2D_ImageTint *tint);
// cut off below a line, unscaled across and scaled by sy down
void objectsDrawSpriteAbove(int idx, float x, float y, float sy, float below);
// the part (u0, v0)-(u1, v1) of the image (0 to 1 across and down), unscaled, its top-left corner at (x, y)
void objectsDrawSpritePart(int idx, float x, float y, float u0, float v0, float u1, float v1);
void objectsDrawSpritePartAlpha(int idx, float x, float y, float u0, float v0, float u1, float v1, float alpha);
void objectsDrawIcon(ObjectIcon icon, float x, float y, float scale, float alpha);

#endif
