#ifndef DRAW_H
#define DRAW_H

#include <stdbool.h>
#include <stdint.h>

// The screen layouts. The face layout shows a clock face, followed by a column
// with the date, zone and label. Face-digits adds small digits as the first
// block of that column. The mirrored layouts swap the face and the column.
typedef enum {
	LAYOUT_DIGITAL,
	LAYOUT_FACE,
	LAYOUT_FACE_DIGITS,
	LAYOUT_FACE_MIRRORED,
	LAYOUT_FACE_DIGITS_MIRRORED,
	LAYOUT_COUNT,
} draw_layout_t;

// The looks of the clock face.
typedef enum {
	FACE_CLASSIC, // a ring, hour and minute marks, round hands
	FACE_NUMBERS, // a ring, the numbers 1 to 12 and minute marks
	FACE_STATION, // a ring, flat bars and hands, a disc on the second hand
	FACE_MINIMAL, // only a dot for each hour, round hands
	FACE_STYLE_COUNT,
} draw_face_style_t;

// The looks of the digits.
typedef enum {
	DIGITS_SQUARE, // seven segments as plain bars
	DIGITS_SOFT, // the square bars with round ends and corners
	DIGITS_POINTED, // seven segments with pointed ends and small gaps, like an LED display
	DIGITS_ROUNDED, // curved numerals drawn with a round pen, like the smooth text font
	DIGIT_STYLE_COUNT,
} draw_digit_style_t;

// The fonts of the text. All have the same size.
typedef enum {
	TEXT_PIXEL, // the 5x7 pixel font
	TEXT_DOTS, // the 5x7 pixel font with a round dot for each pixel, like an LED matrix
	TEXT_SMOOTH, // the stroke font, with round curves
	TEXT_ITALIC, // the stroke font, slanted to the right
	TEXT_FONT_COUNT,
} draw_text_font_t;

// Sets the layout and the rotation in quarter turns clockwise (0 to 3). At 1
// and 3 the screen is in portrait: every layout stacks its parts instead of
// placing them side by side. `has_title` makes room for the
// title in the landscape digital layout. `digit_style` picks the look of the
// digits. `text_font` picks the font of the text. `face_style` picks the look
// of the clock face.
void draw_init(draw_layout_t layout, int rotation, bool has_title, draw_digit_style_t digit_style, draw_text_font_t text_font, draw_face_style_t face_style);

// Moves everything drawn after this call. Each minute picks the next of 9
// positions on a 3x3 grid. The step is the thickest stroke of the digits and
// letters in the layout, so no pixel stays lit for long. Minute 0 is the
// unshifted position.
void draw_shift(uint32_t minute);

// Turns all clock hands by an extra fraction of a full turn, for the easter
// egg at 12:34:56. 0 draws the hands normally.
void draw_spin(float turns);

// Clears the framebuffer to black.
void draw_clear(uint32_t *fb);

// Draws a title at the top of the screen, or as the first block of the column.
// Call it before draw_time(). Characters without a glyph show as a gap. An
// empty title draws nothing.
void draw_title(uint32_t *fb, const char *text);

// Draws HH:MM:SS in large seven-segment digits, centered on the screen.
// Pass a negative `hours` to draw --:--:-- instead. In the other layouts it
// also or only draws the clock face; a negative `hours` draws it without hands.
void draw_time(uint32_t *fb, int hours, int minutes, int seconds);

// Draws the date below the time in ISO 8601 order, with a dot at mid height
// between the parts: YYYY·MM·DD.
void draw_date(uint32_t *fb, int year, int month, int day);

// Draws the time zone below the date: the zone name and the offset from UTC in
// ISO 8601 form, for example "Europe/Berlin  UTC+01:00". Pass NULL as the name
// for a custom rule. Then only the offset shows.
void draw_zone(uint32_t *fb, const char *name, int offset_min);

// Draws a status label below the zone, smaller if it is too wide. It knows the
// letters of the status texts.
void draw_label(uint32_t *fb, const char *text);

// Turns every pixel to its opposite, so the picture shows black on white. Call
// it after draw_finish().
void draw_invert(uint32_t *fb);

// Places the column of the face layouts. The draw_ functions above
// only collect its blocks. Call it after them, before video_present().
void draw_finish(uint32_t *fb);

#endif
