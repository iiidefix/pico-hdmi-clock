#include "draw.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "video.h"

#if VIDEO_720P
#define DIGIT_W 120
#define DIGIT_H 240
#define THICK 22
#define COLON_W 44
#define GAP 20
#define TIME_Y 90
#else
#define DIGIT_W 64
#define DIGIT_H 128
#define THICK 12
#define COLON_W 24
#define GAP 12
#define TIME_Y 132
#endif
#define TIME_W (6 * DIGIT_W + 2 * COLON_W + 7 * GAP)
#define TIME_X ((VIDEO_WIDTH - TIME_W) / 2)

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

// Sets the pixels of a rectangle to white.
static void fill_rect(uint32_t *fb, int x, int y, int w, int h) {
	for (int row = y; row < y + h; row++) {
		for (int col = x; col < x + w; col++) {
			fb[row * VIDEO_WORDS_PER_LINE + col / 32] |= 1u << (col % 32);
		}
	}
}

static void draw_digit(uint32_t *fb, int x, int y, int digit) {
	int half = (DIGIT_H - THICK) / 2;
	// A negative digit is a dash.
	uint8_t s = digit < 0 ? SEG_G : digit_segments[digit];
	if (s & SEG_A) fill_rect(fb, x, y, DIGIT_W, THICK);
	if (s & SEG_G) fill_rect(fb, x, y + half, DIGIT_W, THICK);
	if (s & SEG_D) fill_rect(fb, x, y + DIGIT_H - THICK, DIGIT_W, THICK);
	if (s & SEG_F) fill_rect(fb, x, y, THICK, half + THICK);
	if (s & SEG_E) fill_rect(fb, x, y + half, THICK, DIGIT_H - half);
	if (s & SEG_B) fill_rect(fb, x + DIGIT_W - THICK, y, THICK, half + THICK);
	if (s & SEG_C) fill_rect(fb, x + DIGIT_W - THICK, y + half, THICK, DIGIT_H - half);
}

static void draw_colon(uint32_t *fb, int x, int y) {
	int dot = COLON_W / 2;
	int cx = x + (COLON_W - dot) / 2;
	fill_rect(fb, cx, y + DIGIT_H / 4 - dot / 2, dot, dot);
	fill_rect(fb, cx, y + DIGIT_H * 3 / 4 - dot / 2, dot, dot);
}

void draw_time(uint32_t *fb, int hours, int minutes, int seconds) {
	// A negative hours value draws dashes: --:--:--
	int digits[6] = {hours < 0 ? -1 : hours / 10, hours < 0 ? -1 : hours % 10, hours < 0 ? -1 : minutes / 10, hours < 0 ? -1 : minutes % 10, hours < 0 ? -1 : seconds / 10, hours < 0 ? -1 : seconds % 10};
	int x = TIME_X;
	for (int i = 0; i < 6; i++) {
		draw_digit(fb, x, TIME_Y, digits[i]);
		x += DIGIT_W + GAP;
		if (i == 1 || i == 3) {
			draw_colon(fb, x, TIME_Y);
			x += COLON_W + GAP;
		}
	}
}

// 5x7 letters and digits for the date and the status label. Each row is 5 bits,
// leftmost pixel first.
#define GLYPH_W 5
#define GLYPH_H 7
#define DATE_Y (TIME_Y + DIGIT_H + 36)
#if VIDEO_720P
#define DATE_SCALE 10
#define ZONE_SCALE 5
#define ZONE_SMALL_SCALE 3
#define ZONE_Y (DATE_Y + 100)
#define LABEL_SCALE 6
#define LABEL_Y 560
#else
#define DATE_SCALE 6
#define ZONE_SCALE 3
#define ZONE_SMALL_SCALE 2
#define ZONE_Y (DATE_Y + 58)
#define LABEL_SCALE 4
#define LABEL_Y 410
#endif

static const struct {
	char ch;
	uint8_t rows[GLYPH_H];
} glyphs[] = {
	{'-', {0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00}},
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
};

static void draw_glyph(uint32_t *fb, int x, int y, int scale, char ch) {
	for (size_t i = 0; i < sizeof glyphs / sizeof glyphs[0]; i++) {
		if (glyphs[i].ch != ch) {
			continue;
		}
		for (int row = 0; row < GLYPH_H; row++) {
			for (int col = 0; col < GLYPH_W; col++) {
				if (glyphs[i].rows[row] & (0x10 >> col)) {
					fill_rect(fb, x + col * scale, y + row * scale, scale, scale);
				}
			}
		}
		return;
	}
}

// Draws a text centered on the screen.
static void draw_text(uint32_t *fb, int y, int scale, const char *text) {
	int advance = (GLYPH_W + 1) * scale;
	int width = (int)strlen(text) * advance - scale;
	int x = (VIDEO_WIDTH - width) / 2;
	for (; *text; text++) {
		draw_glyph(fb, x, y, scale, *text);
		x += advance;
	}
}

void draw_date(uint32_t *fb, int year, int month, int day) {
	char text[16];
	snprintf(text, sizeof text, "%04d-%02d-%02d", year, month, day);
	draw_text(fb, DATE_Y, DATE_SCALE, text);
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
	for (char *p = text; *p; p++) {
		*p = (char)toupper((unsigned char)*p);
	}
	// A long zone name gets the smaller size, so it fits on the screen.
	int scale = n * (GLYPH_W + 1) * ZONE_SCALE - ZONE_SCALE <= VIDEO_WIDTH ? ZONE_SCALE : ZONE_SMALL_SCALE;
	draw_text(fb, ZONE_Y, scale, text);
}

void draw_label(uint32_t *fb, const char *text) {
	// A long label gets a smaller size, so it fits on the screen.
	int n = (int)strlen(text);
	int scale = n * (GLYPH_W + 1) * LABEL_SCALE - LABEL_SCALE <= VIDEO_WIDTH ? LABEL_SCALE : LABEL_SCALE * 2 / 3;
	draw_text(fb, LABEL_Y, scale, text);
}
