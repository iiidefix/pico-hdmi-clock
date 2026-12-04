#ifndef DRAW_H
#define DRAW_H

#include <stdbool.h>
#include <stdint.h>

// Switches between the digital layout (off) and the analogue clock face (on).
// In the analogue layout the face sits on the left. The date, zone and label
// stack on the right.
void draw_set_analogue(bool on);

// Clears the framebuffer to black.
void draw_clear(uint32_t *fb);

// Draws HH:MM:SS in large seven-segment digits, centered on the screen.
// Pass a negative `hours` to draw --:--:-- instead. In the analogue layout it
// draws the clock face; a negative `hours` draws it without hands.
void draw_time(uint32_t *fb, int hours, int minutes, int seconds);

// Draws the date below the time in ISO 8601 format: YYYY-MM-DD.
void draw_date(uint32_t *fb, int year, int month, int day);

// Draws the time zone below the date: the zone name and the offset from UTC in
// ISO 8601 form, for example "EUROPE/BERLIN  UTC+01:00". Pass NULL as the name
// for a custom rule. Then only the offset shows.
void draw_zone(uint32_t *fb, const char *name, int offset_min);

// Draws a status label below the zone, smaller if it is too wide. It knows the
// letters of the status texts.
void draw_label(uint32_t *fb, const char *text);

#endif
