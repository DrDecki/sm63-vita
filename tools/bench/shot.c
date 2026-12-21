#include "shot.h"
#include <math.h>
#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool shotOn;
static int W, H;
static float K = 1; // SHOTSCALE: pictures that many times larger, the same drawing
static uint8_t *px;

void shotBegin(int w, int h, uint32_t c)
{
	if (getenv("SHOTSCALE"))
		K = atof(getenv("SHOTSCALE"));
	W = w *= K;
	H = h *= K;
	px = malloc(w * h * 3);
	for (int i = 0; i < w * h; i++)
		px[i * 3] = c, px[i * 3 + 1] = c >> 8, px[i * 3 + 2] = c >> 16;
	shotOn = true;
}

void shotEnd(const char *path)
{
	FILE *f = fopen(path, "wb");
	if (f) {
		fprintf(f, "P6 %d %d 255\n", W, H);
		fwrite(px, 3, W * H, f);
		fclose(f);
	}
	free(px);
	shotOn = false;
}

ShotImage *shotLoad(const char *path)
{
	png_image p = { .version = PNG_IMAGE_VERSION };
	if (!png_image_begin_read_from_file(&p, path))
		return NULL;
	p.format = PNG_FORMAT_RGBA;
	ShotImage *im = malloc(sizeof *im);
	*im = (ShotImage){ p.width, p.height, malloc(PNG_IMAGE_SIZE(p)) };
	png_image_finish_read(&p, NULL, im->rgba, 0, NULL);
	return im;
}

void shotFree(ShotImage *im)
{
	if (im)
		free(im->rgba);
	free(im);
}

static void put(int x, int y, float r, float g, float b, float a)
{
	uint8_t *d = px + (y * W + x) * 3;
	d[0] += (r - d[0]) * a;
	d[1] += (g - d[1]) * a;
	d[2] += (b - d[2]) * a;
}

void shotTriangle(const float at[6], uint32_t c)
{
	float p[6];
	for (int i = 0; i < 6; i++)
		p[i] = at[i] * K;
	float d = (p[2] - p[0]) * (p[5] - p[1]) - (p[4] - p[0]) * (p[3] - p[1]);
	if (fabsf(d) < 1e-6f)
		return;
	int x0 = fmaxf(0, floorf(fminf(p[0], fminf(p[2], p[4])))), x1 = fminf(W - 1, ceilf(fmaxf(p[0], fmaxf(p[2], p[4]))));
	int y0 = fmaxf(0, floorf(fminf(p[1], fminf(p[3], p[5])))), y1 = fminf(H - 1, ceilf(fmaxf(p[1], fmaxf(p[3], p[5]))));
	for (int y = y0; y <= y1; y++)
		for (int x = x0; x <= x1; x++) {
			float X = x + 0.5f - p[0], Y = y + 0.5f - p[1];
			float s = (X * (p[5] - p[1]) - Y * (p[4] - p[0])) / d, t = (Y * (p[2] - p[0]) - X * (p[3] - p[1])) / d;
			if (s >= 0 && t >= 0 && s + t <= 1)
				put(x, y, c & 255, c >> 8 & 255, c >> 16 & 255, (c >> 24) / 255.0f);
		}
}

void shotImage(const ShotImage *im, const float at[6], float u0, float v0, float u1, float v1, float alpha, uint32_t tint, float blend)
{
	float q[6];
	for (int i = 0; i < 6; i++)
		q[i] = at[i] * K;
	float ax = q[2] - q[0], ay = q[3] - q[1], bx = q[4] - q[0], by = q[5] - q[1], d = ax * by - ay * bx;
	if (fabsf(d) < 1e-6f)
		return;
	float ex = q[2] + bx, ey = q[3] + by;
	int x0 = fmaxf(0, floorf(fminf(fminf(q[0], q[2]), fminf(q[4], ex)))), x1 = fminf(W - 1, ceilf(fmaxf(fmaxf(q[0], q[2]), fmaxf(q[4], ex))));
	int y0 = fmaxf(0, floorf(fminf(fminf(q[1], q[3]), fminf(q[5], ey)))), y1 = fminf(H - 1, ceilf(fmaxf(fmaxf(q[1], q[3]), fmaxf(q[5], ey))));
	for (int y = y0; y <= y1; y++)
		for (int x = x0; x <= x1; x++) {
			float X = x + 0.5f - q[0], Y = y + 0.5f - q[1];
			float s = (X * by - Y * bx) / d, t = (Y * ax - X * ay) / d;
			if (s < 0 || t < 0 || s >= 1 || t >= 1)
				continue;
			int u = (u0 + (u1 - u0) * s) * im->w, v = (v0 + (v1 - v0) * t) * im->h;
			u = u < 0 ? 0 : u >= im->w ? im->w - 1 : u;
			v = v < 0 ? 0 : v >= im->h ? im->h - 1 : v;
			const uint8_t *c = im->rgba + (v * im->w + u) * 4;
			float r = c[0] + ((tint & 255) - (float)c[0]) * blend, g = c[1] + ((tint >> 8 & 255) - (float)c[1]) * blend,
			      b = c[2] + ((tint >> 16 & 255) - (float)c[2]) * blend;
			put(x, y, r, g, b, c[3] / 255.0f * alpha);
		}
}
