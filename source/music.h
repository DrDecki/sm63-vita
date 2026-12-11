#ifndef MUSIC_H
#define MUSIC_H

#include <stdbool.h>

// _root["<room>MusicIntro"], _root["<room>Music"]: Ogg files on the romfs
typedef struct {
	const char *room;
	const char *intro; // NULL when there is none
	const char *repeat;
} RoomMusic;

extern const RoomMusic room_music[];
extern const int room_music_count;

// Without the DSP firmware (sdmc:/3ds/dspfirm.cdc) the game stays silent.
bool musicInit(void);
void musicExit(void);

// StartChar(..., resetmusic): the intro once, then the loop.
// A room without music stops it, as attachSound(undefined) did.
void musicPlayRoom(const char *room);
void musicStop(void);
// sets _root.SongIntro / SongRepeat to that room's song without playing it
void musicKeepRoom(const char *room);
// _root.SongIntro / SongRepeat set by a film (the Bowser 3 films), without playing them
void musicSetSong(const char *intro, const char *repeat);
// ReviveMario(): PlayMusicAndIntro(), _root.SongIntro then SongRepeat (the room's
// song when there is none yet)
void musicReplay(const char *room);
// an intro played once, then a loop; either can be NULL (no loop: played once)
void musicPlay(const char *intro, const char *repeat);
// the same, starting a number of seconds in (bgsong.start(seconds))
void musicPlayAt(const char *intro, const char *repeat, float seconds);
// the song goes on in another loop, from where it is (bgsong.position): Hazy
// Maze Cave's HazymazeCaveSongChange()
void musicSwitchLoop(const char *repeat);
// bgsong.setVolume(), 0 to 1; every new song starts at the volume set last
void musicVolume(float v);
float musicGetVolume(void);
// still something to hear
bool musicPlaying(void);
// "Mute Music" in the options
void musicMute(bool on);
bool musicMuted(void);

// tracks that aren't a room's, see tools/export_music.py
#define MUSIC_STAR_SWISH "romfs:/music/star_swish.ogg"
#define MUSIC_GET_STAR "romfs:/music/getstar.ogg"
#define MUSIC_GET_KEY "romfs:/music/mario_gotkey.ogg" // GetKeyMusic()
#define MUSIC_BOSS_INTRO "romfs:/music/boss_music_64_intro.ogg"
#define MUSIC_BOSS "romfs:/music/boss_music_64_repeat.ogg"
#define MUSIC_KING_BOO "romfs:/music/boss_music.ogg" // StartBossMusic(), "Boss Music"
#define MUSIC_WINGCAP_INTRO "romfs:/music/wingcap_intro.ogg"
#define MUSIC_WINGCAP "romfs:/music/wingcap_repeat.ogg"
#define MUSIC_METALCAP_INTRO "romfs:/music/metalcap_intro.ogg"
#define MUSIC_METALCAP "romfs:/music/metalcap_repeat.ogg"
#define MUSIC_TITLE "romfs:/music/titlescreentheme.ogg"
#define MUSIC_FILE_SELECT_INTRO "romfs:/music/fileselectsong_intro.ogg"
#define MUSIC_FILE_SELECT "romfs:/music/fileselectsong_repeat.ogg"
#define MUSIC_DANGER_AHEAD "romfs:/music/danger_ahead.ogg"
#define MUSIC_AIRSHIP_INTRO "romfs:/music/airship_theme_intro.ogg"
#define MUSIC_AIRSHIP "romfs:/music/airship_theme_repeat.ogg"
#define MUSIC_CASTLE_INTRO "romfs:/music/princesspeachescastle_intro.ogg"
#define MUSIC_CASTLE "romfs:/music/princesspeachescastle_repeat.ogg"

#endif
