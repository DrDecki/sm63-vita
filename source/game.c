#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "paths.h"
#include "game.h"
#include "sfx.h"
#include "rooms.h"
#include "params.h"
#include "ldlevel.h"
#include "world.h"

Game game;

static unsigned char coinData[MAX_ROOMS][MAX_ROOM_ENTITIES / 8];
static unsigned char starCoins[MAX_ROOMS][MAX_ROOM_ENTITIES / 8];

void gameInit(void)
{
	game = (Game){ .lives = 4, .hp = MAX_HP };
	gameRestartCoins();
	memset(starCoins, 0, sizeof(starCoins));
}

void gameRestartCoins(void)
{
	memset(coinData, 0, sizeof(coinData));
	game.saveFludd = 0;
}

void gameRestartAll(void)
{
	gameRestartCoins();
	game.hpCoinCount = 0;
	game.coins = game.lifeCoins = game.redCoins = game.silverStars = 0;
	game.invincible = game.metal = game.invisible = game.wingCap = false;
	game.powerTimer = 0;
	game.hp = MAX_HP;
	game.waterHP = MAX_HP;
}

static bool valid(int room, int entity)
{
	return room >= 0 && room < MAX_ROOMS && entity >= 0 && entity < MAX_ROOM_ENTITIES;
}

void gameStartCourse(int starnum)
{
	gameRestartCoins();
	game.coins = game.lifeCoins = game.redCoins = game.silverStars = 0;
	game.hpCoinCount = 0;
	game.waterHP = MAX_HP;
	game.hp = MAX_HP;
	game.starnum = starnum;
	game.level = starnum ? 1 : 0;
	game.wingCap = false;
	game.invisible = false;
	game.powerTimer = 0;
	game.playpause = false;
	game.hitGrace = 0;
	game.paused = false;
	// StartNewCourse: "if (_root.Playinglevel == 1) _root.kingBombdefeated = false;"
	// the King is back every time the course starts; it's not part of the save
	game.kingBombDefeated = false;
	game.bigBullyDefeated = false;
	// "if (_root.Playinglevel == 4)": the same for Boo's Mansion
	game.lvl4GreenSwitch = game.lvl4YellowSwitch = false;
	game.lvl4BooMessage = false;
	game.lvl4KeyA = game.lvl4KeyB = false;
	game.kingBooDefeated = false;
	game.l5VolErupt = game.l5VolStar = false;
}

int gameRoomState(void)
{
	return (game.lvl4GreenSwitch ? STATE_GREEN_SWITCH : 0) | (game.lvl4YellowSwitch ? STATE_YELLOW_SWITCH : 0) |
	       (game.gardenClosed ? STATE_GARDEN_CLOSED : 0) | (game.bowserKey2 || cheatCastleUnlock ? STATE_KEY2 : 0);
}

int gameShineCount(void)
{
	int n = 0;
	for (int i = 1; i < GAME_STARS; i++)
		n += i != 39 && game.star[i];
	return n + game.castleStar;
}

int gameStarCoinCount(void)
{
	int n = 0;
	for (int r = 0; r < MAX_ROOMS; r++)
		for (int i = 0; i < MAX_ROOM_ENTITIES / 8; i++)
			n += __builtin_popcount(starCoins[r][i]);
	return n;
}

int gameStarCoinsIn(int first, int count)
{
	// a coin can be in two versions of a room (1-2 and its night...): counted once
	unsigned long long got = 0;
	for (int r = 0; r < room_count && r < MAX_ROOMS; r++)
		for (int i = 0; i < rooms[r].entity_count && i < MAX_ROOM_ENTITIES; i++) {
			const RoomEntity *e = &rooms[r].entities[i];
			int n = e->kind == ENT_STAR_COIN ? (int)paramNum(e->text, "StarCoinNum", 0) - first : -1;
			if (n >= 0 && n < count && n < 64 && starCoins[r][i >> 3] & 1 << (i & 7))
				got |= 1ull << n;
		}
	return __builtin_popcountll(got);
}

unsigned long long gameStarCoinMask(void)
{
	unsigned long long got = 0;
	for (int r = 0; r < room_count && r < MAX_ROOMS; r++)
		for (int i = 0; i < rooms[r].entity_count && i < MAX_ROOM_ENTITIES; i++) {
			const RoomEntity *e = &rooms[r].entities[i];
			int n = e->kind == ENT_STAR_COIN ? (int)paramNum(e->text, "StarCoinNum", 0) : 0;
			if (n >= 1 && n <= 64 && starCoins[r][i >> 3] & 1 << (i & 7))
				got |= 1ull << (n - 1);
		}
	return got;
}

bool cheatCastleUnlock;

void gameToggleShine(int n)
{
	if (n < 1 || n >= GAME_STARS)
		return;
	game.star[n] = !game.star[n];
	if (n == 39)
		game.castleStar = game.star[n];
	game.shines = gameShineCount();
}

bool gameStarCoinGot(int n)
{
	return n >= 1 && n <= 64 && (gameStarCoinMask() >> (n - 1) & 1);
}

// got: all its places (a room can come in two versions) are cleared; not got: the
// first one is taken
void gameToggleStarCoin(int n)
{
	bool got = gameStarCoinGot(n);
	for (int r = 0; r < room_count && r < MAX_ROOMS; r++)
		for (int i = 0; i < rooms[r].entity_count && i < MAX_ROOM_ENTITIES; i++) {
			const RoomEntity *e = &rooms[r].entities[i];
			if (e->kind != ENT_STAR_COIN || (int)paramNum(e->text, "StarCoinNum", 0) != n)
				continue;
			if (got) {
				starCoins[r][i >> 3] &= ~(1 << (i & 7));
			} else {
				starCoins[r][i >> 3] |= 1 << (i & 7);
				game.starCoins = gameStarCoinCount();
				return;
			}
		}
	game.starCoins = gameStarCoinCount();
}

bool gameTaken(int room, int entity)
{
	if (room < 0) // a Level Designer level's
		return ldTaken(worldRoom(), entity);
	return valid(room, entity) && coinData[room][entity >> 3] & (1 << (entity & 7));
}

void gameTake(int room, int entity)
{
	if (room < 0)
		ldTake(worldRoom(), entity);
	if (valid(room, entity))
		coinData[room][entity >> 3] |= 1 << (entity & 7);
}

bool gameStarCoinTaken(int room, int entity)
{
	return valid(room, entity) && starCoins[room][entity >> 3] & (1 << (entity & 7));
}

void gameTakeStarCoin(int room, int entity)
{
	if (valid(room, entity))
		starCoins[room][entity >> 3] |= 1 << (entity & 7);
}

void gameUpdate(void)
{
	while (game.lifeCoins >= 100) {
		game.lifeCoins -= 100;
		game.lives++;
		sfxPlay(SFX_ONE_UP);
	}
	while (game.hpCoinCount >= 5 && game.hp < MAX_HP) {
		game.hpCoinCount -= 5;
		game.hp++;
		game.hpCoinPlay = true;
	}
	if (game.hpCoinCount > 5)
		game.hpCoinCount = 5;
	if (game.invincible) // the star: CharHP++ every tick
		game.hp++;
	if (game.hp > MAX_HP)
		game.hp = MAX_HP;
	if (game.hp == MAX_HP)
		game.hpCoinCount = 0;
}

// The save files: the stars and Star Coins got, and the nozzles found.
// Four of them like the original's files A to D; the single save.bin of
// earlier versions becomes file A.
#define SAVE_DIR SD_DIR
#define OLD_SAVE_PATH SAVE_DIR "/save.bin"
#define SAVE_MAGIC 0x32333653 // "S632": star[] is a bit per Shine
#define SAVE_MAGIC_1 0x31333653 // "S631" (up to v0.5.2): a byte per Shine 0 to 7

// the Rocket and Turbo nozzles found (rocketLevels, turboLevels) are kept in the
// Star Coins of the last room, which doesn't exist (always 0 before v0.7.0)
#define NOZZLE_ROW (MAX_ROOMS - 1)

typedef struct {
	u32 magic;
	u8 star[8]; // bit n of byte n / 8: _root.Star[n] up to 63 (Star[64]: bit 3 of the nozzle row's byte 6)
	u8 hoverFound; // before v0.5.0: the hover nozzle found somewhere; read as Bob-omb Battlefield's
	u8 fluddLevelsHi; // levels 8 to 15 of fluddLevels (was the King's defeat, which the original doesn't save)
	u8 castleStar; // _root.Star[39] (was padding, always 0 before)
	u8 fluddLevels; // _root.FluddArray[level][1] (was padding, always 0 before)
	s32 lives;
	unsigned char starCoins[MAX_ROOMS][MAX_ROOM_ENTITIES / 8];
} SaveFile;

static SaveFile file;
static int current; // 0 to 3: A to D, -1: none (gameNoFile)

static void savePath(char *out, size_t n, int idx)
{
	snprintf(out, n, SAVE_DIR "/file%c.bin", 'A' + idx);
}

static void moveOldSave(void)
{
	char a[64];
	savePath(a, sizeof(a), 0);
	FILE *f = fopen(a, "rb");
	if (f) {
		fclose(f);
		return;
	}
	rename(OLD_SAVE_PATH, a);
}

static bool readPath(const char *path, SaveFile *out)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return false;
	bool ok = fread(out, sizeof(*out), 1, f) == 1 && (out->magic == SAVE_MAGIC || out->magic == SAVE_MAGIC_1);
	fclose(f);
	return ok;
}

static bool readFile(int idx, SaveFile *out)
{
	char path[64], bak[72];
	savePath(path, sizeof(path), idx);
	snprintf(bak, sizeof(bak), "%s.bak", path);
	// port: the copy before the last save, if the file was cut short (the SD card
	// out while saving)
	bool ok = readPath(path, out) || readPath(bak, out);
	if (ok && out->magic == SAVE_MAGIC_1) {
		u8 bits = 0;
		for (int i = 0; i < 8; i++)
			bits |= (out->star[i] != 0) << i;
		memset(out->star, 0, sizeof(out->star));
		out->star[0] = bits;
		out->magic = SAVE_MAGIC;
	}
	return ok;
}

static bool writeFile(int idx, const SaveFile *in)
{
	char path[64];
	savePath(path, sizeof(path), idx);
	mkdir(SD_ROOT, 0777);
	mkdir(SAVE_DIR, 0777);
	// port: written to a new file first, the old one kept as .bak, so that the SD
	// card coming out while saving can't leave only a cut-short file
	char tmp[72], bak[72];
	snprintf(tmp, sizeof(tmp), "%s.new", path);
	snprintf(bak, sizeof(bak), "%s.bak", path);
	FILE *f = fopen(tmp, "wb");
	if (!f)
		return false;
	bool ok = fwrite(in, sizeof(*in), 1, f) == 1;
	ok = fflush(f) == 0 && ok;
	ok = fclose(f) == 0 && ok;
	if (!ok) {
		remove(tmp);
		return false;
	}
	remove(bak);
	rename(path, bak); // fails harmlessly when there's no file yet
	if (rename(tmp, path) != 0) {
		rename(bak, path);
		return false;
	}
	return true;
}

static int countBits(const unsigned char *p, size_t n)
{
	int c = 0;
	for (size_t i = 0; i < n; i++)
		for (int b = p[i]; b; b >>= 1)
			c += b & 1;
	return c;
}

bool gameFileInfo(int idx, int *shines, int *starCoinCount, int *keys)
{
	static bool moved;
	if (!moved) {
		moveOldSave();
		moved = true;
	}
	SaveFile *tmp = malloc(sizeof(SaveFile));
	if (!tmp)
		return false;
	bool ok = readFile(idx, tmp);
	int s = 0, c = 0, k = 0;
	if (ok) {
		// _root["File"+file+"BowserKey"+i], i = 1 to 3 (the nozzle row's byte 6, bits 0 to 2)
		k = __builtin_popcount(tmp->starCoins[NOZZLE_ROW][6] & 7);
		for (int i = 1; i < 64; i++)
			s += i != 39 && (tmp->star[i / 8] >> (i % 8) & 1);
		s += tmp->starCoins[NOZZLE_ROW][6] >> 3 & 1; // Star[64]
		s += tmp->castleStar != 0;
		c = countBits(&tmp->starCoins[0][0], sizeof(tmp->starCoins) - sizeof(tmp->starCoins[NOZZLE_ROW])); // without the nozzle row (the last)
	}
	free(tmp);
	*shines = s;
	*starCoinCount = c;
	*keys = k;
	// _root["File"+file+"TotalStars"] == 0: shown as a new file
	return ok && s > 0;
}

void gameNoFile(void)
{
	gameInit();
	current = -1;
}

bool gameSave(void)
{
	if (current < 0)
		return true;
	file.magic = SAVE_MAGIC;
	memset(file.star, 0, sizeof(file.star));
	for (int i = 0; i < 64; i++)
		file.star[i / 8] |= game.star[i] << (i % 8);
	file.hoverFound = 0;
	file.fluddLevels = game.fluddLevels & 0xff;
	file.fluddLevelsHi = game.fluddLevels >> 8;
	file.castleStar = game.castleStar;
	file.lives = game.lives;
	memcpy(file.starCoins, starCoins, sizeof(starCoins));
	unsigned char *n = file.starCoins[NOZZLE_ROW];
	n[0] = game.rocketLevels & 0xff;
	n[1] = game.rocketLevels >> 8;
	n[2] = game.turboLevels & 0xff;
	n[3] = game.turboLevels >> 8;
	n[4] = game.doorsOpened & 0xff;
	n[5] = game.doorsOpened >> 8;
	n[6] = game.bowserKey1 | game.bowserKey3 << 1 | game.bowserKey2 << 2 | game.star[64] << 3;
	n[7] = game.luigi; // port: the brother, written but not used (the menu's pick decides)
	return writeFile(current, &file);
}

bool gameLoad(int idx)
{
	moveOldSave();
	current = idx;
	gameInit();
	if (!readFile(idx, &file))
		return false;
	for (int i = 0; i < 64; i++)
		game.star[i] = file.star[i / 8] >> (i % 8) & 1;
	game.star[64] = file.starCoins[NOZZLE_ROW][6] >> 3 & 1;
	game.castleStar = file.castleStar;
	game.lives = file.lives;
	memcpy(starCoins, file.starCoins, sizeof(starCoins));
	// the nozzle row isn't Star Coins: cleared before they're counted
	memset(starCoins[NOZZLE_ROW], 0, sizeof(starCoins[NOZZLE_ROW]));
	game.starCoins = gameStarCoinCount();
	game.shines = gameShineCount();
	game.fluddLevels = file.fluddLevels | file.fluddLevelsHi << 8 | (file.hoverFound ? 1 << 1 : 0);
	const unsigned char *n = file.starCoins[NOZZLE_ROW];
	game.rocketLevels = n[0] | n[1] << 8;
	game.turboLevels = n[2] | n[3] << 8;
	game.doorsOpened = n[4] | n[5] << 8;
	game.bowserKey1 = n[6] & 1;
	game.bowserKey3 = n[6] >> 1 & 1;
	game.bowserKey2 = n[6] >> 2 & 1;
	game.luigi = n[7] & 1;
	return true;
}

int gameFile(void)
{
	return current;
}

bool gameDeleteFile(int idx)
{
	char path[64], bak[72];
	savePath(path, sizeof(path), idx);
	snprintf(bak, sizeof(bak), "%s.bak", path);
	remove(bak); // or readFile would bring the file back
	return remove(path) == 0;
}

bool gameCopyFile(int from, int to)
{
	SaveFile *tmp = malloc(sizeof(SaveFile));
	if (!tmp)
		return false;
	bool ok = readFile(from, tmp) && writeFile(to, tmp);
	free(tmp);
	return ok;
}
