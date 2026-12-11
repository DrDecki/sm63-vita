#ifndef PARAMS_H
#define PARAMS_H

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

// The onClipEvent(load) settings of a placed object, "name=value;..." (see
// tools/export_rooms.py). Like in ActionScript, a value that isn't a number
// (rotwait = "none") makes every comparison with it false: NAN.
static inline const char *paramFind(const char *p, const char *key)
{
	size_t n = strlen(key);
	for (const char *s = p; s && *s; ) {
		if (!strncmp(s, key, n) && s[n] == '=')
			return s + n + 1;
		s = strchr(s, ';');
		if (s)
			s++;
	}
	return NULL;
}

static inline float paramNum(const char *p, const char *key, float def)
{
	const char *v = paramFind(p, key);
	if (!v)
		return def;
	char *end;
	float f = strtof(v, &end);
	return end != v && (*end == ';' || !*end) ? f : NAN;
}

static inline bool paramIs(const char *p, const char *key, const char *value, bool def)
{
	const char *v = paramFind(p, key);
	if (!v)
		return def;
	size_t n = strlen(value);
	return !strncmp(v, value, n) && (v[n] == ';' || !v[n]);
}

#endif
