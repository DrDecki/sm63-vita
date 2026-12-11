#include "sheets.h"

bool sheetKeep(C2D_SpriteSheet *sheet, bool need, const char *path)
{
	if (need && !*sheet)
		*sheet = C2D_SpriteSheetLoad(path);
	else if (!need && *sheet) {
		C2D_SpriteSheetFree(*sheet);
		*sheet = NULL;
	}
	return !need || *sheet;
}
