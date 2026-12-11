#ifndef MOVIE_H
#define MOVIE_H

#include <3ds.h>
#include <stdbool.h>

// The story's movies ("Intro Movie" before the tutorial, "Intro Movie 2" after
// it), played from the tiles of tools/export_anim.py at 32 frames a second,
// with their music, sounds and messages (Z = L goes on); and the "9-08 Cinema
// Clip" between C-11 and 9-08; "Bowser Battle 3 Cinema" between 8-15 and 8-16,
// and "Bowser Battle 3 Cinema End" ("Ending") from 8-16 to BC-1. The credits:
// MOVIE_CREDITS ("Cinema End Stuff", BC-3 to the courses), MOVIE_CREDITS_TEXT (the
// names over the courses, its frame set by credits.c, drawn over the room) and
// MOVIE_CREDITS_END (the castle, "The End"). MOVIE_DISCLAIMER: the start of the game,
// after the preloader ("Preloader (after) Disclaimers": the disclaimer, the Runouw logo).
typedef enum { MOVIE_INTRO, MOVIE_INTRO2, MOVIE_KAMEK, MOVIE_BOWSER3, MOVIE_ENDING,
               MOVIE_CREDITS, MOVIE_CREDITS_TEXT, MOVIE_CREDITS_END, MOVIE_BOWSER2,
               MOVIE_DISCLAIMER } Movie;

bool movieOpen(Movie m);
// v1.0.0: its first sheets read ahead, a little before it starts
void moviePrefetch(Movie m);
// "Bowser Battle 2 Cinema", frame 733: BowserKey2 = true and the "SaveMessage" (once);
// the film waits for movieSaveDone() (DoneWithHighScores)
bool movieTakeSave(void);
void movieSaveDone(void);
// one tick; false once the movie is over (or skipped to its end)
bool movieUpdate(u32 down);
void movieDraw(void);
void movieClose(void);
int movieFrame(void);
Movie movieCurrent(void);
// MOVIE_CREDITS_TEXT: the frame to draw
void movieSetFrame(int f);
// the film of a movie made of several (Intro Movie 2, the credits: 0-1 then 2-3)
int movieChapter(void);
// the film has a Skip button now (the intro movies, Kamek's, Bowser 2's first film);
// the Bowser 3 films and the credits have none
bool movieCanSkip(void);

#endif
