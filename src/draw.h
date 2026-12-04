#ifndef DRAW_H
#define DRAW_H

#include <stdbool.h>
#include <stdint.h>

// The screen layouts. In the analogue layout the clock face sits on the left
// and the date, zone and label stack on the right. The layout with both clocks
// adds small digits at the top of that column.
typedef enum {
	LAYOUT_DIGITAL,
	LAYOUT_ANALOGUE,
	LAYOUT_BOTH,
	LAYOUT_COUNT,
} draw_layout_t;

// Sets the layout and the rotation in quarter turns clockwise (0 to 3). At 1
// and 3 the screen is in portrait: the analogue layouts put the face at the
// top, and every layout stacks the text below. `has_title` makes room for the
// title in the landscape digital layout.
void draw_init(draw_layout_t layout, int rotation, bool has_title);

// Moves everything drawn after this call. Each minute picks the next of 9
// positions on a 3x3 grid. The step is the thickest stroke of the digits and
// letters in the layout, so no pixel stays lit for long. Minute 0 is the
// unshifted position.
void draw_shift(uint32_t minute);

// Clears the framebuffer to black.
void draw_clear(uint32_t *fb);

// Draws a title at the top of the screen, or as the first block of the column.
// Call it before draw_time(). Lowercase letters show as capitals. Characters
// without a glyph show as a gap. An empty title draws nothing.
void draw_title(uint32_t *fb, const char *text);

// Draws HH:MM:SS in large seven-segment digits, centered on the screen.
// Pass a negative `hours` to draw --:--:-- instead. In the other layouts it
// also or only draws the clock face; a negative `hours` draws it without hands.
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

// Places the right column of the analogue layouts. The draw_ functions above
// only collect its blocks. Call it after them, before video_present().
void draw_finish(uint32_t *fb);

#endif
