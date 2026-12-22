#ifndef LDSHARE_H
#define LDSHARE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// A Level Designer code cut in QR codes, and put back together (not in the
// original, whose levels went through Runouw's site). A code is packed, then cut
// in parts, one a QR code:
//   "SM63L1", the part's number and the number of parts (2 bytes each, the low
//   one first), a CRC-32 of the whole pack (4 bytes), then the part's bytes.
// The pack: 0 and the code as it is, or 1, the code's length (4 bytes) and its
// LZ77 (ldshare.c). A QR code with a PC code's plain text is taken too.
//
// All of it comes from outside: sizes are checked before anything is allocated
// or written, and what comes out is only given to ldParse().

#define LDS_MAGIC "SM63L1"
#define LDS_HEAD 14             // bytes before a part's own
#define LDS_MAX_PARTS 400
#define LDS_MAX_PART 2953       // the largest QR code
#define LDS_MAX_PACK (256u << 10)
#define LDS_MAX_CODE (1u << 20) // unpacked

// malloc'd, NULL on failure
uint8_t *ldsPack(const char *code, size_t len, size_t *outLen);
char *ldsUnpack(const uint8_t *pack, size_t len, size_t *outLen);

// How many parts a pack makes with `room` bytes a QR code (header included), 0 if
// it can't be; part i written to out (room bytes), returns its length
int ldsParts(size_t packLen, size_t room);
size_t ldsPart(const uint8_t *pack, size_t packLen, size_t room, int i, uint8_t *out);

// Parts read in any order, each as often as the camera sees it
typedef struct {
	uint8_t *part[LDS_MAX_PARTS];
	uint16_t size[LDS_MAX_PARTS];
	int total, got; // total: 0 before the first one
	uint32_t crc;
	size_t bytes;
} LdsReader;

typedef enum {
	LDS_NOTHING, // not a level
	LDS_AGAIN,   // a part already read
	LDS_NEW,     // one more part
	LDS_DONE,    // the last one: *code is the level (malloc'd)
	LDS_BROKEN,  // all read, but damaged: starts over
} LdsResult;

void ldsReset(LdsReader *r); // also frees
LdsResult ldsRead(LdsReader *r, const uint8_t *data, size_t len, char **code, size_t *codeLen);

#endif
