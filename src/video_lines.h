#ifndef VIDEO_LINES_H
#define VIDEO_LINES_H

#include <stdint.h>

#include "video.h"

// Internal to the video code. video.c sends the lines to the HSTX port.
// video_dvi.c (640x480, 800x480) or video_720p.c (1280x720) builds them.

#if VIDEO_720P
// Timing for 720p50 (CEA-861): 750 lines, active-high syncs. The pixel clock is
// 74.1 MHz (370.5 MHz / 5, set in clocks.c), 0.2% below the standard 74.25 MHz,
// which no integer PLL setting reaches. The frame rate is 49.9 Hz.
#define H_FRONT_PORCH 440
#define H_SYNC_WIDTH 40
#define H_BACK_PORCH 220
#define V_FRONT_PORCH 5
#define V_SYNC_WIDTH 5
#define V_BACK_PORCH 20
#elif VIDEO_800X480
// CVT timing for 800x480 at 60 Hz, as hdmi_group=2, hdmi_mode=87 and
// hdmi_cvt=800 480 60 6 0 0 0 on a Raspberry Pi: a 29.5 MHz pixel clock
// (clk_sys / 5), 992 x 500 in total. Aspect 6 is 15:9, so the vsync is 7 lines
// long. Hsync is active low, vsync active high.
#define H_FRONT_PORCH 24
#define H_SYNC_WIDTH 72
#define H_BACK_PORCH 96
#define V_FRONT_PORCH 3
#define V_SYNC_WIDTH 7
#define V_BACK_PORCH 10
#define VSYNC_ACTIVE_HIGH 1
#else
// Timing for 640x480 at 60 Hz. The pixel clock is 25.2 MHz (clk_sys / 5). Both
// sync signals are active low.
#define H_FRONT_PORCH 16
#define H_SYNC_WIDTH 96
#define H_BACK_PORCH 48
#define V_FRONT_PORCH 10
#define V_SYNC_WIDTH 2
#define V_BACK_PORCH 33
#define VSYNC_ACTIVE_HIGH 0
#endif
#define V_TOTAL_LINES (V_FRONT_PORCH + V_SYNC_WIDTH + V_BACK_PORCH + VIDEO_HEIGHT)

// HSTX command words.
#define CMD_RAW (0x0u << 12)
#define CMD_RAW_REPEAT (0x1u << 12)
#define CMD_TMDS (0x2u << 12)
#define CMD_NOP (0xfu << 12)

// TMDS control symbols for the sync bits: CTRL_<vsync level><hsync level>.
#define TMDS_CTRL_00 0x354u
#define TMDS_CTRL_01 0x0abu
#define TMDS_CTRL_10 0x154u
#define TMDS_CTRL_11 0x2abu

// The HSTX command list of one line, and its length in words.
typedef struct {
	const uint32_t *words;
	uint32_t len;
} video_line_t;

// A blank line with vsync off, a blank line with vsync on, and an active line.
// The active line ends with the pixel command; the pixel data follows it.
typedef struct {
	video_line_t vsync_off;
	video_line_t vsync_on;
	video_line_t active;
} video_lines_t;

// Fills in the lines. video_run() calls it before the video starts.
void video_build_lines(video_lines_t *lines);

#endif
