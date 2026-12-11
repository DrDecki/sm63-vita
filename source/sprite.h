#ifndef SPRITE_H
#define SPRITE_H

#include <3ds.h>

// One image of an atlas, with the offset of its top-left corner from the
// object's origin (Mario's feet) when facing left, which is how the art is drawn.
typedef struct {
	u16 image;
	s16 x, y;
} SpriteFrame;

// A frame of an object, with its size for bounding box tests
typedef struct {
	SpriteFrame f;
	u16 w, h;
} ObjectFrame;

// Where a clip puts a child clip that's drawn separately
typedef struct {
	float x, y;
	u8 mirrored;
} PartPlacement;

// A placed copy of an image: the Flash matrix (a, b, c, d, tx, ty) from the
// image's origin to the object's origin, and whether it's drawn over the object.
typedef struct {
	float a, b, c, d, tx, ty;
	u8 front;
} JetPlacement;

typedef struct {
	u8 count;
	JetPlacement jets[2];
} JetFrame;

#endif
