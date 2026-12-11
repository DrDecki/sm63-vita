#ifndef SFX_H
#define SFX_H

#include <stdbool.h>
#include "sfx_table.h"

// Sound effects, on the DSP channels the music doesn't use. musicInit()
// has to have started the DSP first.
bool sfxInit(void);
void sfxExit(void);
void sfxPlay(Sfx s);
// the same at a volume (0 to 1, Flash's setVolume / 100) and a pan (-1 left to 1
// right, setPan / 100: the other side fades)
void sfxPlayAt(Sfx s, float volume, float pan);
// _root.CreditsQuiet: sfxPlay() plays nothing (the courses of the credits)
void sfxQuiet(bool on);
// FLUDD's spray, looped while it's on
void sfxLoop(Sfx s, bool on);
// the loop's volume, 0 to 1 (back to 1 when a loop starts or stops)
void sfxLoopVolume(float v);
// s is still being played
bool sfxPlaying(Sfx s);
// an ambient loop a (0 or 1) on a channel of its own: sound s at a volume (0 to 1;
// 0 or s < 0 stops it) and a pan (-1 left to 1 right)
void sfxAmbient(int a, int s, float volume, float pan);
// a sound loaded only when played (the volcano, the wind, the waterfall, the
// last film's) is read ahead: it's soon to be played (prio: readahead.h)
void sfxPrefetch(int s, int prio);
// Luigi's voice, loaded while the room starts (game.luigi)
void sfxLoadLuigi(void);

#endif
