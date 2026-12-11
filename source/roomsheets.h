#ifndef ROOMSHEETS_H
#define ROOMSHEETS_H

// the atlases a room's objects load when it starts, read ahead (readahead.h);
// the ones the game already has are left alone
void roomSheetsWant(const char *room, int prio);

#endif
