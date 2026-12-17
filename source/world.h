#ifndef WORLD_H
#define WORLD_H

#include <citro2d.h>
#include <stdbool.h>
#include "rooms.h"
#include "mario.h"

// The room Mario is in: its scenery, collision and objects, and the way to the
// next one. Only one room is in memory at a time, like _root.Course in Flash.

// Frees the room that was loaded, then loads this one and puts its objects
// back to their start. Mario comes in at (x, y), in the original code's coordinates.
bool worldLoad(const Room *room, float x, float y);
void worldFree(void);
// worldFree(), and what is kept from room to room too (the trap's, Bowser's and
// cinema.c's atlases, Mario's nozzles, the files read ahead): the debug teleport
// and Save & Exit, so that a long play leaves fewer holes in the linear heap
void worldFreeAll(void);
const Room *worldRoom(void);
// a room of the castle or its grounds ("Castle", "C-..."), not of a course
bool worldIsCastle(const char *id);
int worldRoomStarnum(const char *id);
// the level whose nozzles Mario finds and keeps (the bits of game.fluddLevels,
// rocketLevels, turboLevels): 0 in the castle, whose bit is never kept
int worldNozzleLevel(void);
// Loads the tiles around the view (top-left camX, camY) and frees the far
// ones; with all, every tile near the view is loaded now.
void worldStreamTiles(float camX, float camY, int screenW, int screenH, bool all);
// what a room needs when it starts with Mario at (x, y) and the view on (cx, cy),
// read ahead (readahead.h)
void worldPrefetchRoom(const Room *room, float x, float y, float cx, float cy);
void worldStreamTight(bool on); // the credits: small margins around the view
int worldTilesLoaded(void);
// tiles that failed to load (out of memory, missing file)
int worldMissingTiles(void);

// Every object back to how the room starts (Mario fainted: the room starts over).
// Collected coins stay collected.
void worldRestart(void);
// takes away the wall of 8-E1-1 (the controls sign's completefunction)
void worldOpenGate(void);
// 8-E1-1's wall is still up (its Platforms on frame 1)
bool worldGateUp(void);
// where Mario came into the room (_root.Course.BackGFX.StartClip), where he comes back
void worldEntry(float *x, float *y);
// _root.Course.BackGFX.StartClip moved: where Mario starts again after a fall
void worldSetEntry(float x, float y);

// Once per tick, after Mario and the objects: goes through a warp zone Mario
// touches. camX/camY (top-left of the screen, room pixels) are set when the
// next room starts.
void worldUpdate(Mario *m, float *camX, float *camY);
// between touching a zone and the next room showing up: Mario is held still
bool worldWarping(void);
// Up on the Circle Pad: doors; Down (without left or right): warp pipes
void worldInput(bool up, bool down, bool side);
// _root.CheatCastleRestore: the castle's colors at 100% (a new file's tutorial)
void worldSetCastleRestore(bool on);
bool worldCastleRestore(void);
// the castle's grounds, darker with fewer Shines: the black (0 to 1) laid over
// the backgrounds, BackGFX and its objects (0 elsewhere)
float worldCastleShade(void);
// true once, after the tutorial's way out was taken before the first Shine:
// "Intro Movie 2" plays there in the original
bool worldTakeIntro2(void);
// 8-15 to 8-16: "Bowser Battle 3 Cinema" plays first (once)
bool worldTakeBowser3Film(void);
// -BackGFX._x, -BackGFX._y of the room: the camera point its StartChar or
// changecourse() gave (0, 0 for most)
void worldCourseOffset(float *x, float *y);
// BC-3's way up has been taken: the credits (once)
bool worldTakeCredits(void);
// true once, after C-11's way up to 9-08: the "9-08 Cinema Clip" film plays there,
// then the room's transition in ("lefttransition2")
bool worldTakeKamekFilm(void);

// the parallax backgrounds, behind everything
void worldDrawBackgrounds(int camX, int camY, int viewW, int viewH, float zoom);
void worldDrawLayer(int layer, int camX, int camY, int screenW, int screenH);
// the transition between rooms, over everything
// how much of the screen the "StarIn" iris still covers, 0 to 1 (the bottom screen)
void worldDrawTransition(void);
// the star of a door, a pipe or a warp shown now: a number that changes with
// its frame, -1 for none; drawn moved by dx on a screen w wide (bottom.c)
int worldIrisKey(void);
void worldDrawIris(float dx, float w);
// a frame of one of the transitions (a film's "transition from up")
void worldDrawTransitionFrame(const char *id, int frame);
// an iris ("StarIn") on its frame, over the whole screen
void worldDrawIrisFrame(const char *id, int frame);
// "StarIn": the screen uncovered by a star (a door, back at the castle)
void worldStartIris(void);
// Mario's frame of "Mario (none) door" while he goes through a door, else -1
int worldDoorFrame(void);
int worldDoorAnim(void); // a MarioAnim: the door or the pipe
void worldPipeCheck(Mario *m);
// a room change asked for by an object: _root.changecourse(in, room, x, y, x, y, resetmusic),
// done on the next worldUpdate
void worldWarpTo(const char *room, float x, float y, const char *in, bool music);
// the course state changed (a switch): the room takes the look it has for it now
// (roomFind), its tiles and collision; its objects stay
void worldSwapVariant(void);

// how long the last room took to load, in ms: tiles, backgrounds, collision masks, objects
const int *worldLoadTimes(void);

#endif
