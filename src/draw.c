#include "draw.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stroke_font.h"
#include "video.h"

#if VIDEO_720P
#define DIGIT_W 120
#define DIGIT_H 240
#define THICK 22
#define COLON_W 44
#define GAP 20
#elif VIDEO_800X480
#define DIGIT_W 80
#define DIGIT_H 160
#define THICK 15
#define COLON_W 30
#define GAP 15
#else
#define DIGIT_W 64
#define DIGIT_H 128
#define THICK 12
#define COLON_W 24
#define GAP 12
#endif

// The face layouts put the clock face first. The date, zone and label stack
// in a column after it: beside it in landscape, stacked with it in portrait.
// The blocks are centered with BLOCK_GAP between them. In the face-digits
// layouts, small digits are the first block of the column. The mirrored
// layouts put the column first and the face after it. In portrait the digital layout
// uses the column too, over the full width. COL_DATE_SCALE and COL_SCALE are
// the largest text scales in the column.
#if VIDEO_720P
#define FACE_R 320
#define FACE_NUM_SCALE 5 // the text scale of the numbers on the face
#define FACE_MARGIN 40
#define RING 6
#define COLUMN_X 700
#define COLUMN_W 540
#define COL_DATE_SCALE 7
#define COL_SCALE 4
#define BLOCK_GAP 44
#elif VIDEO_800X480
#define FACE_R 200
#define FACE_NUM_SCALE 3
#define FACE_MARGIN 30
#define RING 4
#define COLUMN_X 450
#define COLUMN_W 340
#define COL_DATE_SCALE 5
#define COL_SCALE 3
#define BLOCK_GAP 28
#else
#define FACE_R 190
#define FACE_NUM_SCALE 3
#define FACE_MARGIN 20
#define RING 4
#define COLUMN_X 404
#define COLUMN_W 232
#define COL_DATE_SCALE 3
#define COL_SCALE 2
#define BLOCK_GAP 24
#endif
#define MARGIN 20

// The blocks of the column, collected until draw_finish() places them.
// Scale 0 is the time in small digits.
#define COLUMN_BLOCKS 5
static struct {
	char text[80];
	int scale;
} column[COLUMN_BLOCKS];
static int column_count;
static int column_digits[6];

static void column_add(const char *text, int scale) {
	if (column_count < COLUMN_BLOCKS && (text[0] || scale == 0)) {
		snprintf(column[column_count].text, sizeof column[0].text, "%s", text);
		column[column_count].scale = scale;
		column_count++;
	}
}

typedef struct {
	int w, h, thick, colon_w, gap;
} digit_size_t;

static const digit_size_t big_digits = {DIGIT_W, DIGIT_H, THICK, COLON_W, GAP};
#if VIDEO_720P
static const digit_size_t small_digits = {66, 132, 14, 24, 12};
static const digit_size_t portrait_digits = {84, 168, 16, 30, 14};
#elif VIDEO_800X480
static const digit_size_t small_digits = {40, 80, 8, 14, 7};
static const digit_size_t portrait_digits = {56, 112, 10, 20, 9};
#else
static const digit_size_t small_digits = {28, 56, 6, 10, 5};
static const digit_size_t portrait_digits = {56, 112, 10, 20, 9};
#endif

// Where things go. draw_init() fills it from the layout and the rotation.
static struct {
	draw_layout_t layout; // LAYOUT_DIGITAL, LAYOUT_FACE or LAYOUT_FACE_DIGITS
	bool mirrored; // the column first, the face after it
	int rotation; // quarter turns clockwise
	int w, h; // the screen as drawn, before the rotation
	bool stacked; // all blocks go into the column: every layout but landscape digital
	int face_cx, face_cy;
	int col_x, col_w, col_cy; // the column: left edge, width, vertical center
	const digit_size_t *col_digits;
	int date_scale, text_scale;
	int title_y, time_y, date_y, zone_y, label_y; // the rows of landscape digital
	int shift_step; // the thickest stroke of the digits and letters on screen
	int shift_x, shift_y; // the pixel shift, on the screen after the rotation
	float spin; // extra turns for all clock hands, see draw_spin()
	draw_digit_style_t digit_style;
	draw_text_font_t text_font;
	draw_face_style_t face_style;
} g;

// The pixel shift positions, in steps of g.shift_step. Each is one step from the
// one before it. A full step moves a stroke off all the pixels it covered.
static const int8_t shifts[9][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};

void draw_spin(float turns) {
	g.spin = turns;
}

void draw_shift(uint32_t minute) {
	g.shift_x = shifts[minute % 9][0] * g.shift_step;
	g.shift_y = shifts[minute % 9][1] * g.shift_step;
}

// Segments of a digit: a top, b upper right, c lower right, d bottom,
// e lower left, f upper left, g middle.
#define SEG_A 0x01
#define SEG_B 0x02
#define SEG_C 0x04
#define SEG_D 0x08
#define SEG_E 0x10
#define SEG_F 0x20
#define SEG_G 0x40

static const uint8_t digit_segments[10] = {
	SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F,
	SEG_B | SEG_C,
	SEG_A | SEG_B | SEG_D | SEG_E | SEG_G,
	SEG_A | SEG_B | SEG_C | SEG_D | SEG_G,
	SEG_B | SEG_C | SEG_F | SEG_G,
	SEG_A | SEG_C | SEG_D | SEG_F | SEG_G,
	SEG_A | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,
	SEG_A | SEG_B | SEG_C,
	SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,
	SEG_A | SEG_B | SEG_C | SEG_D | SEG_F | SEG_G,
};

void draw_clear(uint32_t *fb) {
	memset(fb, 0, VIDEO_HEIGHT * VIDEO_WORDS_PER_LINE * sizeof(uint32_t));
}

// Sets a pixel to white. It turns the drawing by the rotation and skips pixels
// off the screen.
static void set_pixel(uint32_t *fb, int x, int y) {
	if (x < 0 || y < 0 || x >= g.w || y >= g.h) {
		return;
	}
	int px = x;
	int py = y;
	if (g.rotation == 1) {
		px = VIDEO_WIDTH - 1 - y;
		py = x;
	} else if (g.rotation == 2) {
		px = VIDEO_WIDTH - 1 - x;
		py = VIDEO_HEIGHT - 1 - y;
	} else if (g.rotation == 3) {
		px = y;
		py = VIDEO_HEIGHT - 1 - x;
	}
	px += g.shift_x;
	py += g.shift_y;
	if (px < 0 || py < 0 || px >= VIDEO_WIDTH || py >= VIDEO_HEIGHT) {
		return;
	}
	fb[py * VIDEO_WORDS_PER_LINE + px / 32] |= 1u << (px % 32);
}

// Sets the pixels of a rectangle to white.
static void fill_rect(uint32_t *fb, int x, int y, int w, int h) {
	for (int row = y; row < y + h; row++) {
		for (int col = x; col < x + w; col++) {
			set_pixel(fb, col, row);
		}
	}
}

// Draws a line with round ends: a disc of the given radius at each step.
static void draw_line(uint32_t *fb, float x0, float y0, float x1, float y1, int radius) {
	int steps = (int)fmaxf(fabsf(x1 - x0), fabsf(y1 - y0)) + 1;
	for (int i = 0; i <= steps; i++) {
		int x = (int)lroundf(x0 + (x1 - x0) * i / steps);
		int y = (int)lroundf(y0 + (y1 - y0) * i / steps);
		for (int dy = -radius; dy <= radius; dy++) {
			for (int dx = -radius; dx <= radius; dx++) {
				if (dx * dx + dy * dy <= radius * radius) {
					set_pixel(fb, x + dx, y + dy);
				}
			}
		}
	}
}

// Draws a line from the face center outward. `turns` is the angle in full turns,
// clockwise from 12 o'clock. `from` and `to` are fractions of the face radius.
static void draw_ray(uint32_t *fb, float turns, float from, float to, int radius) {
	float sx = sinf(turns * 2 * (float)M_PI) * FACE_R;
	float sy = -cosf(turns * 2 * (float)M_PI) * FACE_R;
	draw_line(fb, g.face_cx + sx * from, g.face_cy + sy * from, g.face_cx + sx * to, g.face_cy + sy * to, radius);
}

static void draw_text_at(uint32_t *fb, int cx, int y, int scale, const char *text, int len);
static void draw_strokes(uint32_t *fb, char ch, float x, float y, float unit_x, float unit_y, float slant, int radius);

// Draws a bar with flat ends from the face center outward, like draw_ray().
// `half_width` is in pixels.
static void draw_bar(uint32_t *fb, float turns, float from, float to, float half_width) {
	float dx = sinf(turns * 2 * (float)M_PI);
	float dy = -cosf(turns * 2 * (float)M_PI);
	// Half-pixel steps along and across the bar leave no gaps at any angle.
	for (float a = from * FACE_R; a <= to * FACE_R; a += 0.5f) {
		for (float b = -half_width; b <= half_width; b += 0.5f) {
			set_pixel(fb, (int)lroundf(g.face_cx + dx * a - dy * b), (int)lroundf(g.face_cy + dy * a + dx * b));
		}
	}
}

// The hands of the station style: broad flat bars, and a thin second hand
// with a disc near its tip.
static void draw_station_hands(uint32_t *fb, float hour, float minute, float second) {
	draw_bar(fb, g.spin + hour, -0.20f, 0.62f, FACE_R * 0.045f);
	draw_bar(fb, g.spin + minute, -0.20f, 0.88f, FACE_R * 0.035f);
	draw_bar(fb, g.spin + second, -0.30f, 0.62f, FACE_R * 0.01f + 1);
	float t = (g.spin + second) * 2 * (float)M_PI;
	draw_line(fb, g.face_cx + sinf(t) * FACE_R * 0.62f, g.face_cy - cosf(t) * FACE_R * 0.62f, g.face_cx + sinf(t) * FACE_R * 0.62f, g.face_cy - cosf(t) * FACE_R * 0.62f, FACE_R / 12);
}

// Draws the 1 to 12 around the dial, centered on a circle inside the minute
// marks.
static void draw_face_numbers(uint32_t *fb) {
	int scale = FACE_NUM_SCALE;
	for (int hour = 1; hour <= 12; hour++) {
		char text[3];
		int len = snprintf(text, sizeof text, "%d", hour);
		float t = hour / 12.0f * 2 * (float)M_PI;
		int cx = g.face_cx + (int)lroundf(sinf(t) * FACE_R * 0.74f);
		int cy = g.face_cy - (int)lroundf(cosf(t) * FACE_R * 0.74f);
		draw_text_at(fb, cx, cy - 7 * scale / 2, scale, text, len); // 7: the glyph height
	}
}

// Draws the ring around the face.
static void draw_ring(uint32_t *fb) {
	for (int dy = -FACE_R; dy <= FACE_R; dy++) {
		for (int dx = -FACE_R; dx <= FACE_R; dx++) {
			int d2 = dx * dx + dy * dy;
			if (d2 <= FACE_R * FACE_R && d2 >= (FACE_R - RING) * (FACE_R - RING)) {
				set_pixel(fb, g.face_cx + dx, g.face_cy + dy);
			}
		}
	}
}

// Draws the analogue clock face in the face style. Draws the hands only if
// `hours` is not negative.
static void draw_face(uint32_t *fb, int hours, int minutes, int seconds) {
	if (g.face_style == FACE_MINIMAL) {
		// Only a dot for each hour.
		for (int i = 0; i < 12; i++) {
			draw_ray(fb, i / 12.0f, 0.90f, 0.90f, RING + 1);
		}
	} else {
		draw_ring(fb);
	}
	for (int i = 0; i < 60 && g.face_style != FACE_MINIMAL; i++) {
		if (g.face_style == FACE_STATION) {
			// Flat bars: long and broad for the hours, short and thin for the minutes.
			if (i % 5 == 0) {
				draw_bar(fb, i / 60.0f, 0.72f, 0.93f, FACE_R * 0.03f);
			} else {
				draw_bar(fb, i / 60.0f, 0.88f, 0.93f, FACE_R * 0.008f + 0.5f);
			}
		} else if (g.face_style == FACE_NUMBERS || i % 5 != 0) {
			draw_ray(fb, i / 60.0f, 0.90f, 0.93f, RING / 4);
		} else if (i % 15 == 0) {
			// 12, 3, 6 and 9 o'clock: long marks.
			draw_ray(fb, i / 60.0f, 0.80f, 0.93f, RING / 2 + 1);
		} else {
			// The other hours: shorter marks.
			draw_ray(fb, i / 60.0f, 0.86f, 0.93f, RING / 2 + 1);
		}
	}
	if (g.face_style == FACE_NUMBERS) {
		draw_face_numbers(fb);
	}
	if (hours < 0) {
		return;
	}
	float hour = ((hours % 12) + minutes / 60.0f + seconds / 3600.0f) / 12;
	float minute = (minutes + seconds / 60.0f) / 60;
	float second = seconds / 60.0f;
	if (g.face_style == FACE_STATION) {
		draw_station_hands(fb, hour, minute, second);
		return;
	}
	draw_ray(fb, g.spin + hour, 0, 0.50f, RING + 1);
	draw_ray(fb, g.spin + minute, 0, 0.78f, RING / 2 + 1);
	draw_ray(fb, g.spin + second, -0.12f, 0.86f, RING / 4);
	draw_line(fb, g.face_cx, g.face_cy, g.face_cx, g.face_cy, RING + 3);
}

// Draws a segment with pointed 45 degree ends, like on an LED display. It runs
// from (x0, y0) to (x1, y1), horizontal or vertical, with the tips on those
// points. The center line of the segment goes through them.
static void draw_segment(uint32_t *fb, int x0, int y0, int x1, int y1, int thick) {
	int half = thick / 2;
	for (int d = -half; d < thick - half; d++) {
		int inset = abs(d);
		if (y0 == y1) {
			for (int x = x0 + inset; x <= x1 - inset; x++) {
				set_pixel(fb, x, y0 + d);
			}
		} else {
			for (int y = y0 + inset; y <= y1 - inset; y++) {
				set_pixel(fb, x0 + d, y);
			}
		}
	}
}

static void draw_digit(uint32_t *fb, const digit_size_t *d, int x, int y, int digit) {
	// A negative digit is a dash.
	if (g.digit_style == DIGITS_ROUNDED) {
		// The glyph of the stroke font, stretched to fill the digit, with a pen
		// as wide as the segments.
		int t = d->thick;
		draw_strokes(fb, digit < 0 ? '-' : (char)('0' + digit), x + t / 2.0f, y + t / 2.0f, (d->w - t) / 400.0f, (d->h - t) / 600.0f, 0, t / 2);
		return;
	}
	uint8_t s = digit < 0 ? SEG_G : digit_segments[digit];
	if (g.digit_style == DIGITS_SQUARE) {
		int half = (d->h - d->thick) / 2;
		if (s & SEG_A) fill_rect(fb, x, y, d->w, d->thick);
		if (s & SEG_G) fill_rect(fb, x, y + half, d->w, d->thick);
		if (s & SEG_D) fill_rect(fb, x, y + d->h - d->thick, d->w, d->thick);
		if (s & SEG_F) fill_rect(fb, x, y, d->thick, half + d->thick);
		if (s & SEG_E) fill_rect(fb, x, y + half, d->thick, d->h - half);
		if (s & SEG_B) fill_rect(fb, x + d->w - d->thick, y, d->thick, half + d->thick);
		if (s & SEG_C) fill_rect(fb, x + d->w - d->thick, y + half, d->thick, d->h - half);
		return;
	}
	int t = d->thick;
	// The center lines of the segments.
	int left = x + t / 2;
	int right = x + d->w - t + t / 2;
	int top = y + t / 2;
	int middle = y + (d->h - t) / 2 + t / 2;
	int bottom = y + d->h - t + t / 2;
	if (g.digit_style == DIGITS_SOFT) {
		// The square bars, drawn with a round pen: round ends and corners.
		if (s & SEG_A) draw_line(fb, left, top, right, top, t / 2);
		if (s & SEG_G) draw_line(fb, left, middle, right, middle, t / 2);
		if (s & SEG_D) draw_line(fb, left, bottom, right, bottom, t / 2);
		if (s & SEG_F) draw_line(fb, left, top, left, middle, t / 2);
		if (s & SEG_E) draw_line(fb, left, middle, left, bottom, t / 2);
		if (s & SEG_B) draw_line(fb, right, top, right, middle, t / 2);
		if (s & SEG_C) draw_line(fb, right, middle, right, bottom, t / 2);
		return;
	}
	// Each pointed segment ends a small gap before the point where it meets the
	// next one.
	int gap = t / 6 + 1;
	if (s & SEG_A) draw_segment(fb, left + gap, top, right - gap, top, t);
	if (s & SEG_G) draw_segment(fb, left + gap, middle, right - gap, middle, t);
	if (s & SEG_D) draw_segment(fb, left + gap, bottom, right - gap, bottom, t);
	if (s & SEG_F) draw_segment(fb, left, top + gap, left, middle - gap, t);
	if (s & SEG_E) draw_segment(fb, left, middle + gap, left, bottom - gap, t);
	if (s & SEG_B) draw_segment(fb, right, top + gap, right, middle - gap, t);
	if (s & SEG_C) draw_segment(fb, right, middle + gap, right, bottom - gap, t);
}

static void draw_colon(uint32_t *fb, const digit_size_t *d, int x, int y) {
	int dot = d->colon_w / 2;
	if (g.digit_style == DIGITS_ROUNDED || g.digit_style == DIGITS_SOFT) {
		// Round dots.
		draw_line(fb, x + d->colon_w / 2, y + d->h / 4, x + d->colon_w / 2, y + d->h / 4, dot / 2);
		draw_line(fb, x + d->colon_w / 2, y + d->h * 3 / 4, x + d->colon_w / 2, y + d->h * 3 / 4, dot / 2);
		return;
	}
	int cx = x + (d->colon_w - dot) / 2;
	fill_rect(fb, cx, y + d->h / 4 - dot / 2, dot, dot);
	fill_rect(fb, cx, y + d->h * 3 / 4 - dot / 2, dot, dot);
}

static int digits_width(const digit_size_t *d) {
	return 6 * d->w + 2 * d->colon_w + 7 * d->gap;
}

// Draws HH:MM:SS. A negative digit is a dash.
static void draw_digits(uint32_t *fb, const digit_size_t *d, int x, int y, const int digits[6]) {
	for (int i = 0; i < 6; i++) {
		draw_digit(fb, d, x, y, digits[i]);
		x += d->w + d->gap;
		if (i == 1 || i == 3) {
			draw_colon(fb, d, x, y);
			x += d->colon_w + d->gap;
		}
	}
}

void draw_time(uint32_t *fb, int hours, int minutes, int seconds) {
	int digits[6] = {hours / 10, hours % 10, minutes / 10, minutes % 10, seconds / 10, seconds % 10};
	if (hours < 0) {
		// Dashes: --:--:--
		for (int i = 0; i < 6; i++) {
			digits[i] = -1;
		}
	}
	if (!g.stacked) {
		draw_digits(fb, &big_digits, (g.w - digits_width(&big_digits)) / 2, g.time_y, digits);
		return;
	}
	if (g.layout != LAYOUT_DIGITAL) {
		draw_face(fb, hours, minutes, seconds);
	}
	if (g.layout != LAYOUT_FACE) {
		memcpy(column_digits, digits, sizeof column_digits);
		column_add("", 0);
	}
}

// 5x7 letters and digits for the date and the status label. Each row is 5 bits,
// leftmost pixel first.
#define GLYPH_W 5
#define GLYPH_H 7
// Rows with the descenders of g, j, p, q and y. They reach below the cell into
// the gap under the line, so the layouts count only GLYPH_H.
#define GLYPH_ROWS 9
#if VIDEO_720P
#define DATE_SCALE 10
#define ZONE_SCALE 5
#define ZONE_SMALL_SCALE 3
#define LABEL_SCALE 6
#define TITLE_SCALE 5
#elif VIDEO_800X480
#define DATE_SCALE 8
#define ZONE_SCALE 4
#define ZONE_SMALL_SCALE 3
#define LABEL_SCALE 5
#define TITLE_SCALE 4
#else
#define DATE_SCALE 6
#define ZONE_SCALE 3
#define ZONE_SMALL_SCALE 2
#define LABEL_SCALE 4
#define TITLE_SCALE 5
#endif

// The date separator: one pixel in the middle of the glyph. It is
// the Latin-1 middle dot, a byte outside ASCII, which the menu does not accept.
#define MIDDLE_DOT '\xb7'

static const struct {
	char ch;
	uint8_t rows[GLYPH_ROWS];
} glyphs[] = {
	{'-', {0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00}},
	{'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0c, 0x0c}},
	{MIDDLE_DOT, {0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00}},
	{'0', {0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e}},
	{'1', {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e}},
	{'2', {0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f}},
	{'3', {0x1f, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0e}},
	{'4', {0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02}},
	{'5', {0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e}},
	{'6', {0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e}},
	{'7', {0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
	{'8', {0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e}},
	{'9', {0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c}},
	{'B', {0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e}},
	{'F', {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x10}},
	{'G', {0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0f}},
	{'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0c}},
	{'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
	{'M', {0x11, 0x1b, 0x15, 0x15, 0x11, 0x11, 0x11}},
	{'P', {0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10}},
	{'Q', {0x0e, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0d}},
	{'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}},
	{'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0a, 0x04}},
	{'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x1b, 0x11}},
	{'X', {0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11}},
	{'/', {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}},
	{'_', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1f}},
	{'+', {0x00, 0x04, 0x04, 0x1f, 0x04, 0x04, 0x00}},
	{':', {0x00, 0x0c, 0x0c, 0x00, 0x0c, 0x0c, 0x00}},
	{'A', {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}},
	{'C', {0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e}},
	{'D', {0x1e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e}},
	{'E', {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f}},
	{'H', {0x11, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}},
	{'I', {0x0e, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e}},
	{'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f}},
	{'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
	{'O', {0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}},
	{'R', {0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11}},
	{'S', {0x0f, 0x10, 0x10, 0x0e, 0x01, 0x01, 0x1e}},
	{'T', {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
	{'Y', {0x11, 0x11, 0x0a, 0x04, 0x04, 0x04, 0x04}},
	{'Z', {0x1f, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1f}},
	// Lowercase letters. The descenders of g, j, p, q and y use rows 7 and 8.
	{'a', {0x00, 0x00, 0x0e, 0x01, 0x0f, 0x11, 0x0f}},
	{'b', {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x1e}},
	{'c', {0x00, 0x00, 0x0e, 0x10, 0x10, 0x11, 0x0e}},
	{'d', {0x01, 0x01, 0x0d, 0x13, 0x11, 0x11, 0x0f}},
	{'e', {0x00, 0x00, 0x0e, 0x11, 0x1f, 0x10, 0x0e}},
	{'f', {0x06, 0x09, 0x08, 0x1c, 0x08, 0x08, 0x08}},
	{'g', {0x00, 0x00, 0x0f, 0x11, 0x11, 0x11, 0x0f, 0x01, 0x0e}},
	{'h', {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x11}},
	{'i', {0x04, 0x00, 0x0c, 0x04, 0x04, 0x04, 0x0e}},
	{'j', {0x02, 0x00, 0x06, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0c}},
	{'k', {0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12}},
	{'l', {0x0c, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e}},
	{'m', {0x00, 0x00, 0x1a, 0x15, 0x15, 0x11, 0x11}},
	{'n', {0x00, 0x00, 0x16, 0x19, 0x11, 0x11, 0x11}},
	{'o', {0x00, 0x00, 0x0e, 0x11, 0x11, 0x11, 0x0e}},
	{'p', {0x00, 0x00, 0x1e, 0x11, 0x11, 0x11, 0x1e, 0x10, 0x10}},
	{'q', {0x00, 0x00, 0x0f, 0x11, 0x11, 0x11, 0x0f, 0x01, 0x01}},
	{'r', {0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10}},
	{'s', {0x00, 0x00, 0x0e, 0x10, 0x0e, 0x01, 0x1e}},
	{'t', {0x08, 0x08, 0x1c, 0x08, 0x08, 0x09, 0x06}},
	{'u', {0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0d}},
	{'v', {0x00, 0x00, 0x11, 0x11, 0x11, 0x0a, 0x04}},
	{'w', {0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0a}},
	{'x', {0x00, 0x00, 0x11, 0x0a, 0x04, 0x0a, 0x11}},
	{'y', {0x00, 0x00, 0x11, 0x11, 0x11, 0x11, 0x0f, 0x01, 0x0e}},
	{'z', {0x00, 0x00, 0x1f, 0x02, 0x04, 0x08, 0x1f}},
};

// The width of `len` characters at a scale, without the gap after the last one.
static int text_width(int len, int scale) {
	return len * (GLYPH_W + 1) * scale - scale;
}

// Draws a glyph of the stroke font (stroke_font.h) with a round pen of the
// given radius. (x, y) is where the point (0, 0) goes, and a hundredth of a unit
// is `unit_x` pixels to the right and `unit_y` pixels down. `slant` moves each
// point to the right by that part of its height above the middle of the cell.
static void draw_strokes(uint32_t *fb, char ch, float x, float y, float unit_x, float unit_y, float slant, int radius) {
	for (size_t i = 0; i < sizeof stroke_glyphs / sizeof stroke_glyphs[0]; i++) {
		if (stroke_glyphs[i].ch != ch) {
			continue;
		}
		const int16_t *p = &stroke_points[2 * stroke_glyphs[i].start];
		const int16_t *end = p + 2 * stroke_glyphs[i].count;
		bool in_stroke = false;
		float last_x = 0, last_y = 0;
		for (; p < end; p += 2) {
			if (p[0] == STROKE_BREAK) {
				in_stroke = false;
				continue;
			}
			float px = x + p[0] * unit_x + (300 - p[1]) * unit_y * slant;
			float py = y + p[1] * unit_y;
			// The first point of a stroke draws a dot, the others a line from the
			// point before.
			draw_line(fb, in_stroke ? last_x : px, in_stroke ? last_y : py, px, py, radius);
			last_x = px;
			last_y = py;
			in_stroke = true;
		}
		return;
	}
}

// Draws a glyph of the stroke font with a round pen as wide as one pixel of the
// 5x7 font, so it fills the same cell. The points are in hundredths of a unit, and
// a unit is `scale` pixels. The pen center sits half a unit inside the cell.
static void draw_stroke_glyph(uint32_t *fb, int x, int y, int scale, float slant, char ch) {
	draw_strokes(fb, ch, x + scale / 2.0f, y + scale / 2.0f, scale / 100.0f, scale / 100.0f, slant, scale / 2);
}

static void draw_glyph(uint32_t *fb, int x, int y, int scale, char ch) {
	if (g.text_font == TEXT_SMOOTH || g.text_font == TEXT_ITALIC) {
		draw_stroke_glyph(fb, x, y, scale, g.text_font == TEXT_ITALIC ? 0.2f : 0, ch);
		return;
	}
	for (size_t i = 0; i < sizeof glyphs / sizeof glyphs[0]; i++) {
		if (glyphs[i].ch != ch) {
			continue;
		}
		for (int row = 0; row < GLYPH_ROWS; row++) {
			for (int col = 0; col < GLYPH_W; col++) {
				if (!(glyphs[i].rows[row] & (0x10 >> col))) {
					continue;
				}
				if (g.text_font == TEXT_DOTS) {
					// A dot 4/5 as wide as the pixel, with a gap around it.
					float cx = x + col * scale + (scale - 1) / 2.0f;
					float cy = y + row * scale + (scale - 1) / 2.0f;
					draw_line(fb, cx, cy, cx, cy, scale * 2 / 5);
				} else {
					fill_rect(fb, x + col * scale, y + row * scale, scale, scale);
				}
			}
		}
		return;
	}
}

// Draws the first `len` characters of a text, centered on x = cx.
static void draw_text_at(uint32_t *fb, int cx, int y, int scale, const char *text, int len) {
	int x = cx - text_width(len, scale) / 2;
	for (int i = 0; i < len; i++) {
		draw_glyph(fb, x, y, scale, text[i]);
		x += (GLYPH_W + 1) * scale;
	}
}

// Draws a text centered on the screen.
static void draw_text(uint32_t *fb, int y, int scale, const char *text) {
	draw_text_at(fb, g.w / 2, y, scale, text, (int)strlen(text));
}

// Draws a text in the column. Each part between two
// spaces in a row ("  ") gets its own line. A line too wide for the column gets
// a smaller scale.
static void draw_column(uint32_t *fb, int y, int max_scale, const char *text) {
	while (*text) {
		const char *end = strstr(text, "  ");
		int len = end ? (int)(end - text) : (int)strlen(text);
		int scale = max_scale;
		while (scale > 1 && text_width(len, scale) > g.col_w) {
			scale--;
		}
		draw_text_at(fb, g.col_x + g.col_w / 2, y, scale, text, len);
		y += (GLYPH_H + 4) * max_scale;
		text += end ? len + 2 : len;
	}
}

void draw_title(uint32_t *fb, const char *text) {
	if (g.stacked) {
		column_add(text, g.text_scale);
		return;
	}
	// A long title gets a smaller size, so it fits on the screen.
	int n = (int)strlen(text);
	int scale = TITLE_SCALE;
	while (scale > 1 && text_width(n, scale) > g.w - 2 * MARGIN) {
		scale--;
	}
	draw_text(fb, g.title_y, scale, text);
}

void draw_date(uint32_t *fb, int year, int month, int day) {
	char text[16];
	snprintf(text, sizeof text, "%04d%c%02d%c%02d", year, MIDDLE_DOT, month, MIDDLE_DOT, day);
	if (g.stacked) {
		column_add(text, g.date_scale);
		return;
	}
	draw_text(fb, g.date_y, DATE_SCALE, text);
}

void draw_zone(uint32_t *fb, const char *name, int offset_min) {
	char text[80];
	char sign = offset_min < 0 ? '-' : '+';
	int n = 0;
	if (name && strcmp(name, "UTC") == 0) {
		n = snprintf(text, sizeof text, "UTC");
	} else {
		if (name) {
			n = snprintf(text, sizeof text, "%s  ", name);
		}
		n += snprintf(text + n, sizeof text - n, "UTC%c%02d:%02d", sign, abs(offset_min) / 60, abs(offset_min) % 60);
	}
	if (g.stacked) {
		column_add(text, g.text_scale);
		return;
	}
	// A long zone name gets the smaller size, so it fits on the screen.
	int scale = text_width(n, ZONE_SCALE) <= g.w ? ZONE_SCALE : ZONE_SMALL_SCALE;
	draw_text(fb, g.zone_y, scale, text);
}

void draw_label(uint32_t *fb, const char *text) {
	if (g.stacked) {
		column_add(text, g.text_scale);
		return;
	}
	// A long label gets a smaller size, so it fits on the screen.
	int n = (int)strlen(text);
	int scale = text_width(n, LABEL_SCALE) <= g.w ? LABEL_SCALE : LABEL_SCALE * 2 / 3;
	draw_text(fb, g.label_y, scale, text);
}

// The height of a column block. Text has one line per part between two spaces.
static int block_height(int i) {
	if (column[i].scale == 0) {
		return g.col_digits->h;
	}
	int lines = 1;
	for (const char *p = column[i].text; (p = strstr(p, "  ")); p += 2) {
		lines++;
	}
	return (lines - 1) * (GLYPH_H + 4) * column[i].scale + GLYPH_H * column[i].scale;
}

void draw_finish(uint32_t *fb) {
	int total = 0;
	for (int i = 0; i < column_count; i++) {
		total += block_height(i) + (i ? BLOCK_GAP : 0);
	}
	int y = g.col_cy - total / 2;
	for (int i = 0; i < column_count; i++) {
		if (column[i].scale == 0) {
			draw_digits(fb, g.col_digits, g.col_x + (g.col_w - digits_width(g.col_digits)) / 2, y, column_digits);
		} else {
			draw_column(fb, y, column[i].scale, column[i].text);
		}
		y += block_height(i) + BLOCK_GAP;
	}
	column_count = 0;
}

void draw_invert(uint32_t *fb) {
	for (int i = 0; i < VIDEO_HEIGHT * VIDEO_WORDS_PER_LINE; i++) {
		fb[i] = ~fb[i];
	}
}

void draw_init(draw_layout_t layout, int rotation, bool has_title, draw_digit_style_t digit_style, draw_text_font_t text_font, draw_face_style_t face_style) {
	g.face_style = face_style;
	g.digit_style = digit_style;
	g.text_font = text_font;
	g.mirrored = layout == LAYOUT_FACE_MIRRORED || layout == LAYOUT_FACE_DIGITS_MIRRORED;
	if (layout == LAYOUT_FACE_MIRRORED) {
		layout = LAYOUT_FACE;
	} else if (layout == LAYOUT_FACE_DIGITS_MIRRORED) {
		layout = LAYOUT_FACE_DIGITS;
	}
	g.layout = layout;
	g.rotation = rotation;
	bool portrait = rotation % 2;
	g.w = portrait ? VIDEO_HEIGHT : VIDEO_WIDTH;
	g.h = portrait ? VIDEO_WIDTH : VIDEO_HEIGHT;
	g.stacked = portrait || layout != LAYOUT_DIGITAL;
	g.col_digits = &small_digits;
	g.date_scale = COL_DATE_SCALE;
	g.text_scale = COL_SCALE;
	if (!portrait && layout == LAYOUT_DIGITAL) {
		// The rows stack with BLOCK_GAP between them, centered as one block. Each
		// row keeps its space while empty, so the time does not move.
		int title_h = has_title ? GLYPH_H * TITLE_SCALE + BLOCK_GAP : 0;
		int total = title_h + DIGIT_H + GLYPH_H * (DATE_SCALE + ZONE_SCALE + LABEL_SCALE) + 3 * BLOCK_GAP;
		g.title_y = (g.h - total) / 2;
		g.time_y = g.title_y + title_h;
		g.date_y = g.time_y + DIGIT_H + BLOCK_GAP;
		g.zone_y = g.date_y + GLYPH_H * DATE_SCALE + BLOCK_GAP;
		g.label_y = g.zone_y + GLYPH_H * ZONE_SCALE + BLOCK_GAP;
	} else if (!portrait) {
		// The face on the left, the column on the right.
		g.face_cx = FACE_MARGIN + FACE_R;
		g.face_cy = g.h / 2;
		g.col_x = COLUMN_X;
		g.col_w = COLUMN_W;
		g.col_cy = g.h / 2;
		if (g.mirrored) {
			// The face on the right, the column on the left.
			g.face_cx = g.w - g.face_cx;
			g.col_x = g.w - COLUMN_X - COLUMN_W;
		}
	} else if (layout == LAYOUT_DIGITAL) {
		// Only the column, over the full width.
		g.col_x = MARGIN;
		g.col_w = g.w - 2 * MARGIN;
		g.col_cy = g.h / 2;
		g.col_digits = &portrait_digits;
		g.date_scale = DATE_SCALE;
		g.text_scale = ZONE_SCALE;
	} else {
		// The face at the top, the column below it.
		g.face_cx = g.w / 2;
		g.face_cy = FACE_MARGIN + FACE_R;
		g.col_x = MARGIN;
		g.col_w = g.w - 2 * MARGIN;
		g.col_cy = (g.face_cy + FACE_R + MARGIN + g.h) / 2;
		if (g.mirrored) {
			// The face at the bottom, the column above it.
			g.face_cy = g.h - g.face_cy;
			g.col_cy = g.h - g.col_cy;
		}
	}
	// The hands move anyway, so only the digits and letters count.
	if (!g.stacked) {
		g.shift_step = THICK > DATE_SCALE ? THICK : DATE_SCALE;
	} else if (layout == LAYOUT_FACE) {
		g.shift_step = g.date_scale;
	} else {
		g.shift_step = g.col_digits->thick > g.date_scale ? g.col_digits->thick : g.date_scale;
	}
}
