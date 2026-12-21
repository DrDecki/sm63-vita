// A 400x240 picture drawn by the bench (shot.c)
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct { int w, h; uint8_t *rgba; } ShotImage;
extern bool shotOn;
void shotBegin(int w, int h, uint32_t clear);
void shotEnd(const char *ppm);
ShotImage *shotLoad(const char *png);
void shotFree(ShotImage *);
void shotTriangle(const float p[6], uint32_t abgr);
// the picture's part (u0, v0)-(u1, v1) with its corners top-left, top-right, bottom-left at q
void shotImage(const ShotImage *im, const float q[6], float u0, float v0, float u1, float v1, float alpha, uint32_t tint, float blend);
