#ifndef LDCAM_H
#define LDCAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The outer camera, looking for QR codes: one thread takes its pictures, another
// reads them (quirc, source/qr), and what they say is only bytes here (ldshare.h).

bool ldcamOpen(void); // false: no camera, or no memory
#ifdef SM63_VITA
int ldcamError(void);
#endif
void ldcamClose(void);
// the bytes of a QR code read since the last call (at most `size`), 0 if none
size_t ldcamTake(uint8_t *out, size_t size);
// what the camera sees, on the top screen: 320x240 from (x, y)
void ldcamDraw(float x, float y);

#endif
