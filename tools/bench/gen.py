"""Writes the bench's driver from source/main.c: gen.py <repo> <out.c>

The driver plays the game's tick and camera (taken as they are from main.c) with
buttons read on stdin, a line a tick: L R J(ump) D U P(ound, Z) X(spin) F(LUDD)
S(witch nozzle) A(message). Other lines: "@x y" moves Mario, "^xs ys" throws him,
"!room x y" goes to a room, "#file.ppm" draws the next frame to a picture,
"%ms" sleeps, "?room x y" reads a room ahead. It prints a line a tick."""
import sys

src = open(sys.argv[1] + '/source/main.c').read()


def cut(a, b):
    i = src.index(a)
    return src[i:src.index(b, i)]


inc = src[:src.index('typedef enum { SCREEN_MENU')]
for h in ('movie', 'menu', 'pause', 'select'):
    inc = inc.replace(f'#include "{h}.h"\n', '')
mid = cut('static Mario mario;', '// "Life Lost Animation"')
body = cut('float midX = camX + viewW / 2 - room->origin_x', 'if (worldTakeIntro2())')
cam = cut('\t\tfloat alpha = paused ? 1 : ticks;', '\t\t\tworldStreamTiles(camX, camY')
cam = cam.replace('paused ? 1 : ticks', '1.0f') + '\t\t\tif (getenv("STREAM") || shot[0]) worldStreamTiles(camX, camY, (int)ceilf(vw), (int)ceilf(vh), shot[0]);\n}\n'
fell = cut('\t\t\tbool fell = !worldWarping()', '\t\t\tif (falling && ++falling > 90)')
draw = cut('\t\t\tfloat zoom = cameraScale();\n\t\t\tint vw', '\t\t\t// _root.Stats.screenfilter')

open(sys.argv[2], 'w').write('#include <stdlib.h>\n#include <unistd.h>\n#include "readahead.h"\n#include "shot.h"\n#include "bench.h"\n' + inc + '''
#ifndef SCREEN_W
#define SCREEN_W 400
#define SCREEN_H 240
#endif
static void drawRespawn(C2D_SpriteSheet s, float a, float x, float y) { }
''' + mid + '''
static int env(const char *n) { const char *v = getenv(n); return v ? atoi(v) : 0; }
int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!getenv("NOAHEAD")) aheadInit();
	gameInit(); hudInit(); gameStartCourse(env("STAR")); inCastle = true;
	if (getenv("SHINES")) game.shines = env("SHINES");
	if (getenv("SEED")) srand(env("SEED"));
	if (getenv("HP")) game.hp = env("HP");
	if (getenv("INVIS")) { game.invisible = true; game.powerTimer = 100000; }
	if (getenv("WING")) { game.wingCap = true; game.powerTimer = 100000; }
	if (getenv("METAL")) { game.metal = true; game.powerTimer = 100000; }
	if (getenv("LUIGI")) game.luigi = true;
	if (getenv("CHECKPOINT")) game.bossCheckpoint = true;
	if (getenv("REDS")) game.redCoins = env("REDS");
	if (getenv("KEY1")) game.bowserKey1 = true;
	if (getenv("KEY2")) game.bowserKey2 = true;
	if (getenv("KEY3")) game.bowserKey3 = true;
	if (getenv("GOT")) game.star[env("GOT")] = true;
	const char *startId;
	float startX, startY;
	int facing;
	if (!benchStart(&startId, &startX, &startY, &facing)) {
		if (!getenv("ROOM")) startFile(); else startRoom(getenv("ROOM"), atof(getenv("X")), atof(getenv("Y")), 0);
	} else {
		inCastle = false;
		startRoom(startId, startX, startY, facing);
		printf("skipped %d items\\n", ldSkipped());
	}
	if (getenv("FLUDD")) { mario.fludd = env("FLUDD"); mario.hasHover = mario.hasRocket = mario.hasTurbo = true; mario.water = 10000; mario.power = 100; }
	bool paintingDone = false;
	int falling = 0, lifeLost = 0;
	const Room *room = worldRoom(), *tickRoom = room;
	float viewW = 400, viewH = 240;
	char line[256], shot[200] = "";
	int t = 0;
	while (fgets(line, sizeof line, stdin)) {
		float a, b;
		char id[32];
		if (line[0] == '@') { sscanf(line + 1, "%f %f", &a, &b); mario.x = mario.prevX = a; mario.y = mario.prevY = b; mario.xspeed = mario.yspeed = 0; camSnap = true; falling = 0; continue; }
		if (line[0] == '^') { sscanf(line + 1, "%f %f", &a, &b); mario.xspeed = a; mario.yspeed = b; mario.air = true; continue; }
		if (line[0] == '!') { sscanf(line + 1, "%31s %f %f", id, &a, &b); startRoom(id, a, b, 0); room = worldRoom(); continue; }
		if (line[0] == '?') { sscanf(line + 1, "%31s %f %f", id, &a, &b); worldPrefetchRoom(roomFind(id), a, b, a, b); continue; }
		if (line[0] == '%') { usleep(atoi(line + 1) * 1000); continue; }
		if (line[0] == '#') { sscanf(line + 1, "%199s", shot); continue; }
		aheadTick();
		MarioInput in = { 0 };
		in.left = strchr(line, 'L'); in.right = strchr(line, 'R'); in.jump = strchr(line, 'J'); in.down = strchr(line, 'D'); in.up = strchr(line, 'U');
		in.pound = strchr(line, 'P'); in.spin = strchr(line, 'X'); in.fludd = strchr(line, 'F'); in.switchFludd = strchr(line, 'S');
		messageUpdate(strchr(line, 'A') ? KEY_A : 0);
		if (scoreActive() && scoreUpdate(strchr(line, 'A') ? KEY_A : 0) == SCORE_DONE) castleExitResume();
		if (game.askSave) { game.askSave = false; scoreOpenSave(); }
		if (game.paused || !room) { if (getenv("PLOG")) printf("%d paused msg=%d\\n", t, messageActive()); t++; continue; }
		tickRoom = room;
		''' + body + '''
		room = worldRoom();
		cameraUpdate(&mario);
		if (room != tickRoom || camSnap || !mario.air) camLost = false;
		else if (!camLost && mario.yspeed > 0 && edgesCamInside(mario.x + room->origin_x, mario.y - mario.tall / 2 + room->origin_y)) camLost = fallingIntoVoid(&mario, room);
''' + fell + '''
		if (fell && !falling) falling = 1;
		if (falling) camLost = true;
		if (falling && ++falling > 90) { printf("%d DEAD\\n", t); break; }
''' + cam + '''
		if (shot[0]) {
			static C2D_SpriteSheet marioSheet;
			if (!marioSheet) marioSheet = C2D_SpriteSheetLoad("romfs:/gfx/mario.t3x");
			float alpha = 1;
			float keepX = camX, keepY = camY, z = getenv("SHOTZOOM") ? atof(getenv("SHOTZOOM")) : 0;
			if (z) { // the same middle, seen from farther or closer, without the HUD
				camX += viewW / 2 - 200 / z; camY += viewH / 2 - 120 / z;
				viewW = 400 / z; viewH = 240 / z;
				cameraForceScale(z);
			}
			int cx = (int)camX, cy = (int)camY;
			shotBegin(SCREEN_W, SCREEN_H, roomClearColor(room, C2D_Color32(120, 180, 255, 255)));
			{
''' + draw + '''
			}
			if (!z) hudDraw(&mario, coinsCollected(), SCREEN_W, SCREEN_H);
			camX = keepX; camY = keepY;
			shotEnd(shot);
			shot[0] = 0;
		}
		printf("%d %s x=%.1f y=%.1f xs=%.2f ys=%.2f air=%d act=%d sh=%d pp=%d cam=%.1f,%.1f hp=%d fl=%d w=%d z=%.2f coins=%d\\n", t++, room->id, mario.x, mario.y,
		       mario.xspeed, mario.yspeed, mario.air, mario.action, mario.shownAction, game.playpause, camX, camY, game.hp, mario.fludd, mario.inWater, cameraScale(), game.coins);
	}
	return 0;
}
''')
