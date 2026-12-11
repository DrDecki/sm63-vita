#ifndef CREDITS_H
#define CREDITS_H

#include <stdbool.h>

// The credits after BC-3 (main.c): MOVIE_CREDITS ("Cinema End Stuff"), then the
// names (MOVIE_CREDITS_TEXT) over the courses of credits_table.h, shown by the
// game itself through the "CreditsStageCam", in time with the ending theme, then
// MOVIE_CREDITS_END (the castle, "The End") and the title.

// the ending theme has started (movie.c), and a tick has gone by
void creditsSongStart(void);
void creditsSongTick(void);
// ticks since the castle's time by the song (-1: no song): the castle and "Thanks
// for playing" keep up with it, to end with the song
int creditsEndTick(void);
// frame 29 of "Cinema End": the courses and the names start
void creditsStart(void);
void creditsStop(void);
bool creditsActive(void);
// one tick; true once frame 4141 ("castle") is reached: the end films
bool creditsTick(void);
// a course to show from now on (NULL: none), once
bool creditsTakeRoom(const char **room);
// where the camera is: the middle of the view, in the course's BackGFX, and the
// course's scale (1: 450 units across the screen); false when no course is shown
bool creditsView(float *x, float *y, float *scale);
// the frame of MOVIE_CREDITS_TEXT
int creditsTextFrame(void);

#endif
