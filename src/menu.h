#ifndef MENU_H
#define MENU_H

#include <stdbool.h>
#include <stdint.h>

// A text menu on the USB serial port. Press any key in a terminal program to
// open it. It uses ANSI escape codes, so any terminal program works.

// The menu sets the time through these two functions. `get` returns the UTC time in
// seconds, or -1 while the clock is not set. `set` takes the UTC time in seconds.
typedef int64_t (*menu_get_time_t)(void);
typedef void (*menu_set_time_t)(int64_t utc_s);
void menu_init(menu_get_time_t get, menu_set_time_t set);

// Handles pending key presses. Call it often from the main loop.
void menu_poll(void);

// True while the menu is on screen. The log must stay quiet then.
bool menu_is_open(void);

#endif
