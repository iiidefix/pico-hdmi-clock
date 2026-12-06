// Renders one 720p frame with the firmware's drawing code on a computer and
// writes it to stdout as a PBM image (1 bit per pixel, set bits are lit).
// tools/make_docs.py builds and runs it for the README images.
//
// Usage: render_frame LAYOUT DIGIT_STYLE TEXT_FONT FACE_STYLE TITLE TIME DATE ZONE LABEL
//	LAYOUT       0 to 4, a draw_layout_t value
//	DIGIT_STYLE  0: square, 1: soft, 2: pointed, 3: rounded
//	TEXT_FONT    0: pixel, 1: dots, 2: smooth, 3: italic
//	FACE_STYLE   0 to 3, a draw_face_style_t value
//	TITLE        the title; empty: none
//	TIME         HH:MM:SS
//	DATE         YYYY-MM-DD, or - to leave out the date and the zone
//	ZONE         a zone name and its offset in minutes, for example
//	             Europe/Berlin=60
//	LABEL        the status label; empty: none
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "draw.h"
#include "video.h"

static uint32_t fb[VIDEO_HEIGHT * VIDEO_WORDS_PER_LINE];

int main(int argc, char **argv) {
	if (argc != 10) {
		fprintf(stderr, "usage: %s LAYOUT DIGIT_STYLE TEXT_FONT FACE_STYLE TITLE TIME DATE ZONE LABEL\n", argv[0]);
		return 2;
	}
	// Skip the program name, so the arguments count from 0 as in the usage.
	argv++;
	const char *title = argv[4];
	int hours, minutes, seconds;
	sscanf(argv[5], "%d:%d:%d", &hours, &minutes, &seconds);
	draw_init(atoi(argv[0]), 0, title[0] != 0, atoi(argv[1]), atoi(argv[2]), atoi(argv[3]));
	draw_clear(fb);
	draw_shift(0);
	draw_title(fb, title);
	draw_time(fb, hours, minutes, seconds);
	if (strcmp(argv[6], "-") != 0) {
		int year, month, day;
		sscanf(argv[6], "%d-%d-%d", &year, &month, &day);
		draw_date(fb, year, month, day);
		char name[64];
		snprintf(name, sizeof name, "%s", argv[7]);
		char *eq = strchr(name, '=');
		int offset_min = eq ? atoi(eq + 1) : 0;
		if (eq) {
			*eq = 0;
		}
		draw_zone(fb, name, offset_min);
		draw_label(fb, argv[8]);
	}
	draw_finish(fb);

	printf("P4\n%d %d\n", VIDEO_WIDTH, VIDEO_HEIGHT);
	for (int y = 0; y < VIDEO_HEIGHT; y++) {
		// A framebuffer word holds 32 pixels, the leftmost in bit 0. PBM wants
		// the leftmost pixel in the top bit of each byte.
		for (int x = 0; x < VIDEO_WIDTH; x += 8) {
			uint32_t word = fb[y * VIDEO_WORDS_PER_LINE + x / 32];
			uint8_t in = (uint8_t)(word >> (x % 32));
			uint8_t out = 0;
			for (int i = 0; i < 8; i++) {
				if (in & (1u << i)) {
					out |= 0x80 >> i;
				}
			}
			putchar(out);
		}
	}
	return 0;
}
