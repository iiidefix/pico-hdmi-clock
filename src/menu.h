#ifndef MENU_H
#define MENU_H

#include <stdbool.h>

// A text menu on the USB serial port. Press any key in a terminal program to
// open it. It uses ANSI escape codes, so any terminal program works.

// Handles pending key presses. Call it often from the main loop.
void menu_poll(void);

// True while the menu is on screen. The log must stay quiet then.
bool menu_is_open(void);

#endif
