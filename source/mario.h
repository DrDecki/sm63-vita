#ifndef MARIO_H
#define MARIO_H

#include <citro2d.h>
#include <stdbool.h>

typedef struct {
	bool left, right, jump, down, spin, pound, fludd, switchFludd;
	bool switchBack; // port: D-Pad Down goes through the nozzles the other way
	bool up; // doors and paintings
} MarioInput;

// _root.Fluddpow: the nozzle on FLUDD ("" none, "H" hover, "R" rocket, "T" turbo)
typedef enum { FLUDD_NONE, FLUDD_HOVER, FLUDD_ROCKET, FLUDD_TURBO } Fludd;

#define TOTAL_WATER 10000
#define TOTAL_POWER 100

// "attackFrame" in the original code; each one plays its own animation clip
typedef enum {
	ACT_NONE,
	ACT_LAND,
	ACT_FRONTFLIP,
	ACT_DIVE,
	ACT_DIVEFLIP,
	ACT_BACKFLIP,
	ACT_SPIN,
	ACT_RUN,
	ACT_GROUND,
	ACT_HURT2,           // bumped into a wall
	ACT_HURT1,           // hit by an enemy
	ACT_HURT3,           // knocked down the other way than ACT_HURT2
	ACT_EJUMP,           // bouncing off an enemy
	ACT_SIGN,            // reading a sign, held still by it
	ACT_WARP,            // "none": gone through a warp zone, hidden and held still
	ACT_STAR,            // got a Shine Sprite: no control, drawn by stars.c
	ACT_SLEEP,           // "Sleep": asleep after the idle animation, until a key is pressed
	ACT_SQUISH,          // "Squish": flattened (by a bowling ball), 14 frames without control
	ACT_FLY,             // "Flying": a dive with the wing cap on
	ACT_SLING,           // "SlingStar": held by a Sling Star, then thrown (sling.c)
	ACT_TALK,            // "Talk": a Toad talks to him, held still (toads.c)
	ACT_DROWN,           // "Drown": out of air under water (game.waterHP), then the life is lost
	ACT_PIPE,            // "WarpPipe": going down a warp pipe, held still (world.c)
	ACT_LAVA,            // "Lava": burnt, thrown up and bouncing out of the room's lava
	ACT_DIVESPIN,        // "DiveSpin": swinging Bowser by the tail, held still, drawn by bowser.c
	ACT_CINEMA,          // "bosscinema": Bowser talks, held still, drawn by bowser.c
	ACT_JUMPSPIN,        // "JumpSpin": Bowser's last fight, he jumps up with Bowser by the tail (bowser.c)
	ACT_FAINT,           // "Faint": no HP left outside a hurt clip (squished): "MarioDeathGFX", then the life is lost
} MarioAction;

typedef enum { TAP_NONE, TAP_R, TAP_L, TAP_RIGHT, TAP_LEFT } RunTap;

typedef struct {
	float x, y;          // feet position, room coordinates
	float xspeed, yspeed;
	float rotation;      // degrees, clockwise
	int facing;          // 1 = left (how the sprites are drawn), -1 = right

	bool air, lockon;
	MarioAction action;  // ACT_NONE when "attack" is false
	int frame;           // 1 idle, 2 walk, 3 going up, 4 falling, 5 "swim1", 6 "swim2" (swimming up)

	int doublejump, doublejumpCount;
	int fallCount;
	float landTime;
	int jumpPress;
	bool lastJump;
	float diveWait;
	int runCount;
	RunTap runTap;
	int spinAttackCount, spinAttackCounter;
	int spinDir;         // last direction for the left/right wiggle spin: 0, 1 right, -1 left
	int tall, wide;      // size of the collision box, set every tick like CharCode does
	// under water: Char's Water, swimup, swimupcount, underwatercount, abovewatercount
	bool inWater, swimUp;
	int swimUpCount, underWaterCount, aboveWaterCount;

	Fludd fludd;
	bool hasHover;       // _root.SaveFluddH: the hover nozzle has been found
	bool hasRocket, hasTurbo; // _root.SaveFluddR and SaveFluddT
	int rocketFrame;     // "Rocket WaterBlast" (_parent.chargeframe), 1 to 24: charging, then the blast
	bool canChangeFludd;
	float water, power;  // _root.WaterAmount and _root.Power
	float fluddRot;      // _root.DiveRot: the angle the nozzle pushes along in a dive or frontflip
	int jetFrame;        // frame of the water jet clips, 1 (no jet) to 5
	int fluddAniOut;     // _root.Fluddaniout, 0 while undefined
	bool jetFlip;        // the jets flip upside down every tick
	int jetKey;          // which clip the jets belong to, to know when they're recreated

	// state of the animation clip being shown
	MarioAction shownAction;
	int shownFrame;
	Fludd shownFludd;
	int clipFrame;       // timeline frame of the clip, from 0
	bool clipPlaying;
	float walkFrame;
	// the walk clip's "count" of ticks standing still (NaN until Mario first moves,
	// as in the original), and the idle clip it shows from 92 on
	int stillCount;
	bool stillNaN;
	bool squish;         // Squish: his head and feet both in the ground (a block came down on him)
	int squishCount;     // "Mario Squish Animation": count, holds frame 2 while still squished
	float yscale;        // Char._yscale, in percent: he shrinks under a block that comes down
	int idleClip;        // -1: none, 0: "Mario Idle Animation", 1: "Mario Tired Animation"
	int idleFrame;
	int sleepCount;
	int landCount;
	float spinSpeed;
	int spinFrame;
	float runFrame, runCount2;
	int diveAir;         // -1 until the dive clip has checked for ground
	bool diveRotSet;
	float diveRot, diveRotation, diveRotSpeed, groundRot;
	int diveCount;
	bool diveFlying;   // the dive's "flying": fast and rising on its 3rd tick, with the wing cap
	bool hitWall;
	bool puddle;          // Char.Puddle: on the room's wet ground (slippery, fills the tank)
	bool ice, iceDive;    // Char.Ice: standing on the room's ice; icedive: a steep icy slope last frame
	// "Mario Flying": its own speed and angle, and the shown frame (1 level,
	// 2 nose up, 3 nose down, 4 turning around: "Mario Flying Turn")
	float flyX, flyY, flySpeed, flyRot;
	int flyFrame, flyTurn;
	int wingFrame;       // "Wing Clip": folded on 0-2, open on 3-5
	// "Mario SlingStar": go, count (-1 while undefined) and the onEnterFrame its
	// frame scripts set; spinSpeed is charClip.speed
	bool slingGo;
	bool followPath;     // charClip.frame.followpath: a "Sling Star Path Code" carries him (sling.c)
	int slingCount;
	int slingHandler;

	// _root.MarioHit
	int blink;           // ticks of blinking left, no damage meanwhile
	int lavaCount, lavaGround; // "Mario Lava Animation": its count and groundcount
	float lavaSlow;            // "Luigi Lava Animation": slowdowncount (lavaGround: the clip plays)
	int stunTime;        // ticks without control left
	float setXspeed, setYspeed; // the knockback, given on frame 4 of the hurt clip
	bool dead;           // the hurt clip got to _root.LifeLost()
	// "MarioDeathGFX" (Faint): where it was left, and its thrown Mario
	float faintX, faintY, faintDy, faintSpeed, faintRot;

	float prevX, prevY, prevRotation;
} Mario;

// _root.gravity (1; zones.c changes it while Mario is in some updrafts)
extern float marioGravity;

void marioInit(Mario *m, float x, float y);
// frees the idle animations' sprites (loaded on first use)
// the player's atlases (Luigi's, the idle ones), while a room starts
void marioLoadPlayer(void);
void marioExit(void);
void marioUpdate(Mario *m, const MarioInput *in);
// _root.MarioHit(hp lost, blink time, y knockback, x knockback, stun time,
// noise, knocked to the ground). Returns false if Mario couldn't be hit.
// The noise is a sound (Sfx), HIT_VOICE ("": "Mario - Doh" or "Mario - Uh")
// or HIT_QUIET ("none").
#define HIT_VOICE (-1)
#define HIT_QUIET (-2)
bool marioHit(Mario *m, int damage, int blink, float vy, float vx, int stun, int noise, bool knockDown);
// _root.HitWall: squashed against a wall (or a box broken by running into it)
void marioHitWall(Mario *m);
// thrown by King Bob-omb: attackFrame = "Dive", with a speed
void marioThrown(Mario *m, float xspeed, float yspeed, int facing);
// got a Shine Sprite: attackFrame = "Star", put where the Shine was
void marioStartStar(Mario *m, float x, float y);
void marioStartSquish(Mario *m);
// Bowser's tail grabbed by a dive (attackFrame = "DiveSpin", charClip.speed = 10)
void marioStartDiveSpin(Mario *m);
// the same in Bowser's last fight (difficulty 3): "JumpSpin", bowser.c moves him
void marioStartJumpSpin(Mario *m);
// a Sling Star catches Mario: attack = true, attackFrame = "SlingStar"
// (its clip starts over if he was in one already), charClip.speed = 0
void marioStartSling(Mario *m);
// the Sling Star moves Mario's clip on: charClip.frame.gotoAndPlay(frame)
void marioSlingGoto(Mario *m, int frame);
// a Toad starts talking: attack = true, attackFrame = "Talk", no speed
void marioStartTalk(Mario *m);
// charClip.frame.gotoAndPlay() on "Mario Talk": 0 (standing) or 37 ("yes")
void marioTalkGoto(Mario *m, int frame);
// a warp zone touched: attack = true, attackFrame = "none", no speed
void marioStartWarp(Mario *m);
// back from marioStartWarp: shown, attack = false
void marioStopWarp(Mario *m);
// _root.StartChar() in the next room: everything about Mario starts over but
// FLUDD (nozzle, water, power) and which way he faces
// the nozzles found in this level (_root.FluddArray[Playinglevel][1..3])
void marioFindNozzles(Mario *m);
// reads ahead the atlases of a nozzle that may soon be worn (a Fludd)
void marioWantNozzle(int f);
// the last load of a nozzle's atlases: ms, and how many of its count were read ahead
void marioNozzleLoadStats(int *ms, int *ready, int *count);
void marioEnterRoom(Mario *m, float x, float y);
// how dark the screen gets as Mario faints (_root.Blackout()), 0 to 1
float marioBlackout(const Mario *m);
// "Luigi (none) Star" frame f (0-2) at his feet's place on the screen (stars.c)
void marioDrawLuigiStar(int f, float x, float y, float flip); // 3-4: "Luigi Got Key"

// bounding boxes of the invisible "body" and "feet" clips, what objects
// hitTest() against. Return false on frames without one.
bool marioBodyBox(const Mario *m, float *x0, float *y0, float *x1, float *y1);
bool marioFeetBox(const Mario *m, float *x0, float *y0, float *x1, float *y1);
bool marioHeadBox(const Mario *m, float *x0, float *y0, float *x1, float *y1);
// "feet2", a narrow one that signs check
bool marioFeet2Box(const Mario *m, float *x0, float *y0, float *x1, float *y1);
// "water" in the spin clip, which knocks enemies away
bool marioSpinBox(const Mario *m, float *x0, float *y0, float *x1, float *y1);
// Everything "water" an enemy tests: charClip.frame.water (the spin) and
// charClip.water (FLUDD's jets), as boxes in the room
#define MAX_WATER_BOXES 3
int marioWaterBoxes(const Mario *m, float box[][4]);
bool marioWaterHits(const Mario *m, const float box[4]);
// what the water does to an enemy at ex: the spin throws it away from Mario,
// the jets push it (xspeed, divided by the enemy's scale)
void marioWaterPush(const Mario *m, float ex, float scale, float *xspeed);
void marioDraw(const Mario *m, C2D_SpriteSheet sheet, float alpha, float camX, float camY);
// Mario on his own (the star select): standing, or the first image of a jump, feet at (x, y)
void marioDrawPose(C2D_SpriteSheet sheet, bool air, float x, float y, int facing, float scale, float alpha);
// Mario's opacity on top of the rest (the respawn's fade in), 1 by default
void marioSetFade(float fade);
// Mario charging with the Turbo nozzle: |xspeed| over minSpeed, KeySPACE (R),
// Power >= 100, WaterAmount > 0 and Fluddpow == "T" (the enemies' codes)
bool marioTurboDash(const Mario *m, float minSpeed);

#endif
