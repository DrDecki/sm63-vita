#ifndef CINEMA_H
#define CINEMA_H

#include <stdbool.h>

// _root.CinemaMessage in a course (cinema.c), on CinemaMessageFrame 3
bool cinemaLoad(void);
void cinemaFree(void);
void cinemaReset(void);
void cinemaSay(const char *text); // NULL: ""
// _root.CinemaMessageFrame: 1 Toad/Eddie, 2 Kamek, 3 Bowser (the default), 4 Peach
void cinemaSetBox(int frame);
bool cinemaReady(void);           // its atlas is loaded
bool cinemaFinished(void);        // _root.CinemaMessageFinished
void cinemaUpdate(bool z);
void cinemaDraw(void);

#endif
