#ifndef DRAW_H
#define DRAW_H

#include <stdint.h>

// Clears the framebuffer to black.
void draw_clear(uint32_t *fb);

// Draws HH:MM:SS in large seven-segment digits, centered on the screen.
// Pass a negative `hours` to draw --:--:-- instead.
void draw_time(uint32_t *fb, int hours, int minutes, int seconds);

// Draws the date below the time in ISO 8601 format: YYYY-MM-DD.
void draw_date(uint32_t *fb, int year, int month, int day);

// Draws a status label below the date. It knows the letters of the status texts.
void draw_label(uint32_t *fb, const char *text);

#endif
