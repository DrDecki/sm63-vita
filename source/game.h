#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include <math.h>

#define MAX_HP 8

// The _root variables shared by the objects, the HUD and Mario
#define GAME_STARS 65  // _root.Star[0] to Star[64]
#define LVL8_KEY_E 16  // game.lvl8Keys: _root.lvl8keyE

typedef struct {
	int coins;          // _root.Coins
	int lifeCoins;      // _root.coincount: a 1-up every 100 coins
	int redCoins;       // _root.RedCoins
	int starCoins;      // _root.TotalStarCoins
	int shines;         // _root.TotalStars
	int lives;          // _root.CharLives
	int hp;             // _root.CharHP, 0 to 8
	int waterHP;        // _root.WaterHP, 0 to 8: Mario's air under water
	int hpCoinCount;    // _root.hpcoincount: every 5 coins give back one HP
	bool hpCoinPlay;    // _root.hpcoinplay: the power meter flashes
	bool paused;        // _root.PauseGame
	bool playpause;     // _root.playpause: cutscenes and messages stop enemies and platforms
	int hitGrace;       // port: ticks after a Shine's appearance in which nothing hurts Mario
	int silverStars;    // _root.SilverStars
	int starnum;        // _root.Starnum: the star picked before the course
	bool star[GAME_STARS]; // _root.Star[n] (Star[39] is castleStar)
	bool castleStar;    // _root.Star[39]: the first Shine, put in the castle's Shine Sprite Orb
	bool saveNow;       // _root.SaveFile() asked for by an object (main.c saves)
	int lastStar;       // _root.lastStarnamenum: the last Shine got (not saved)
	bool lastStarOld;   // _root.LastItemGot == "oldStar": it had been got before
	int lastCoins;      // _root.TotalCoins: the coins of the course just left
	int lastLevel;      // _root.lastPlayinglevel
	bool askSave;       // "SaveMessage" asked for (C-4's SaveGame, after Eddie)
	bool kingBombDefeated; // _root.kingBombdefeated
	bool bigBullyDefeated; // 2-4's bully.deadcount > 32 (not saved)
	bool goombossDefeated; // 9-07: the Goomboss beaten, BackGFX.gotoAndStop(6) (not saved)
	bool gardenClosed;     // 9-07: Kamek has closed the garden, Platforms on frame 2 (not saved)
	bool bowserKey1;    // _root.BowserKey1: Bowser beaten in Bowser's Trap, saved
	bool bowserKey2;    // _root.BowserKey2: Bowser beaten in 8-E5-4 (his film, frame 733), saved
	bool bowserKey3;    // _root.BowserKey3: the Clown Car beaten in 8-12 (C-13's pipe to 8-12), saved
	bool lastKey;       // _root.LastItemGot == "BowserKey1" (not saved)
	bool luigi;         // _root.CurrentPlayer == "Luigi" (port: saved with the file; the original
	                    // sets "Mario" on the file select and for a new file)
	int level;          // _root.Playinglevel: 0 for the castle and the tutorial, 1 for Bob-omb Battlefield
	unsigned short doorsOpened; // _root.DoorOpenedArray[n] (bit n, 14 doors), saved
	unsigned short fluddLevels; // _root.FluddArray[level][1]: the hover nozzle found in that level (bit per level), saved
	unsigned short rocketLevels, turboLevels; // _root.FluddArray[level][2] and [3], the same for the other nozzles
	// _root.SaveFluddH, R and T (bits 0, 1, 2): the nozzles picked since Restartcoins(),
	// the only ones level 0 (the tutorials) has: FluddArray[0] is "", it keeps nothing (not saved)
	unsigned char saveFludd;
	bool wingCap;       // _root.WingCap, while powerTimer runs
	bool canSwitchFludd; // _root.CanSwitchFludd: false in the igloo of 2-5 and in Bowser's fight (8-E2-2) (not saved)
	bool invisible;     // _root.Invisible (the vanish cap), the same
	bool metal;         // _root.Metal (the metal cap), the same
	bool invincible;    // _root.Invincible (the star), the same
	int powerTimer;     // _root.PowerTimer
	// Boo's Mansion, set back when the course starts (not saved)
	bool lvl4GreenSwitch, lvl4YellowSwitch; // the switches of 4-5 and 4-7
	bool lvl4BooMessage; // Big Boo has spoken in 4-2
	bool lvl4KeyA, lvl4KeyB; // the keys of 4-5 and 4-7, got
	// Bowser's castle: lvl8keyA to D (bits 0 to 3), kept until a warp of 8-12,
	// and lvl8keyE (LVL8_KEY_E: the Clown Car beaten); 8-2's cannon unlocked
	// (its "coindata"); not saved
	int lvl8Keys;
	bool cannon82Open;
	bool kingBooDefeated; // _root.kingBoodefeated
	bool l5VolErupt, l5VolStar; // _root.L5VolErupt (5-6's top: the volcano erupts), L5VolStar (Mario landed: Shine 22)
	bool bossCheckpoint;  // _root.BossCheckpoint: 9-08's Kamek has summoned his Big Bully (not saved)
	float m21WaterLevel;  // _root["M2-1WaterLevel"]: Wet-Dry World's water, -200 when the course starts (not saved)
} Game;

// what rooms can look different for (rooms.h StarRoom): bits of course state
enum { STATE_GREEN_SWITCH = 1, STATE_YELLOW_SWITCH = 2, STATE_GARDEN_CLOSED = 4, STATE_KEY2 = 8 };
int gameRoomState(void);

#define COURSE_STARS 5

extern Game game;

// _root.CheatCastleUnlock ("Unlock Everything" of the original's Cheat Menu, here in
// the debug menu): the castle's doors, Toads and passages open whatever the
// Shines, Star Coins and keys. Not saved (the original sets it false at start)
extern bool cheatCastleUnlock;
// the debug menu's cheats ("Toggle Stars"): Star[n] (1 to 64) or StarCoin[n] (1 to 64)
// got or not; the counters follow
void gameToggleShine(int n);
bool gameStarCoinGot(int n);
void gameToggleStarCoin(int n);

// _root.groundFriction(speed, subtraction, division): slows down towards 0
static inline float groundFrictionF(float a, float b, float c)
{
	float d = a > 0 ? 1 : -1;
	a = fabsf(a) - b;
	if (a < 0)
		a = 0;
	return a / c * d;
}

void gameInit(void);
// _root.Restartcoins(): every room's collected coins come back (a new course)
void gameRestartCoins(void);
// _root.Restartcoins() in full: the coins taken, the counters (coins, red coins,
// silver stars), the powers, the nozzles kept and the HP
void gameRestartAll(void);
// a new course: coins, red coins, silver stars and power-ups start over
void gameStartCourse(int starnum);
// Shines got so far (_root.CalculateStars(), Star[39] included), and Star Coins
int gameShineCount(void);
int gameStarCoinCount(void);
// the Star Coins got among StarCoin[first .. first + count - 1] (StarCoinNum)
int gameStarCoinsIn(int first, int count);
// bit n - 1: StarCoin[n] got (the Star Map)
unsigned long long gameStarCoinMask(void);
// sdmc:/3ds/sm63_3ds/fileA.bin to fileD.bin (the old save.bin becomes file A)
// gameLoad picks the file gameSave writes to; a file that isn't there starts new
bool gameSave(void);
// a new game that belongs to no file: gameSave() writes nothing until gameLoad()
void gameNoFile(void);
bool gameLoad(int file);
int gameFile(void);
// what the file select shows; false for an empty file (no Shine yet, like the original)
// a save file: its Shines, Star Coins and Bowser's keys (0 to 3)
bool gameFileInfo(int file, int *shines, int *starCoins, int *keys);
// _root.CurrentPlayer in a text: the literal with "Mario" or "Luigi" (a, b: literals)
#define PLAYER_TEXT(a, b) (game.luigi ? a "Luigi" b : a "Mario" b)
// the brother the file was last played with (port)
bool gameDeleteFile(int file);
bool gameCopyFile(int from, int to);

// _root["coindata" + room][n]: what has been collected in each room since the
// course started (gold and red coins), by the object's index in the room
#define MAX_ROOMS 160
#define MAX_ROOM_ENTITIES 512
bool gameTaken(int room, int entity);
void gameTake(int room, int entity);
// _root.StarCoin[n]: Star Coins stay collected for good
bool gameStarCoinTaken(int room, int entity);
void gameTakeStarCoin(int room, int entity);
// the part of the main loop that runs on every tick
void gameUpdate(void);

#endif
