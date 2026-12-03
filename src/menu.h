#ifndef MENU_H
#define MENU_H

#include <stdbool.h>
#include <stdint.h>

// A text menu on the USB serial port. Press any key in a terminal program to
// open it. It uses ANSI escape codes, so any terminal program works.
//
// While the menu is closed, the line "T<unix time>" sets the clock, for example
// "T1764783000.25" and Enter. The time is UTC, in seconds with an optional
// fraction. The answer is "time set" or an error line.

// The menu sets the time through these two functions. `get` returns the UTC time in
// seconds, or -1 while the clock is not set. `set` takes the UTC time and the
// monotonic time it belongs to.
typedef int64_t (*menu_get_time_t)(void);
typedef void (*menu_set_time_t)(int64_t utc_s, uint32_t utc_us, uint64_t mono_us);
void menu_init(menu_get_time_t get, menu_set_time_t set);

// Handles pending key presses. Call it often from the main loop.
void menu_poll(void);

// True while the menu is on screen. The log must stay quiet then.
bool menu_is_open(void);

#endif
