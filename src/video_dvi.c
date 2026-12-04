// The lines of plain DVI at 640x480 or 800x480 at 60 Hz.
// Based on the pico-examples hstx/dvi_out_hstx_encoder program.

#include "video_lines.h"

#include "pico/stdlib.h"

#define SYNC(c) ((c) | ((c) << 10) | ((c) << 20))
#define SYNC_V0_H0 SYNC(TMDS_CTRL_00)
#define SYNC_V0_H1 SYNC(TMDS_CTRL_01)
#define SYNC_V1_H0 SYNC(TMDS_CTRL_10)
#define SYNC_V1_H1 SYNC(TMDS_CTRL_11)
// The symbols with vsync off and on. Hsync is active low in both modes.
#if VSYNC_ACTIVE_HIGH
#define SYNC_VOFF_H1 SYNC_V0_H1
#define SYNC_VOFF_H0 SYNC_V0_H0
#define SYNC_VON_H1 SYNC_V1_H1
#define SYNC_VON_H0 SYNC_V1_H0
#else
#define SYNC_VOFF_H1 SYNC_V1_H1
#define SYNC_VOFF_H0 SYNC_V1_H0
#define SYNC_VON_H1 SYNC_V0_H1
#define SYNC_VON_H0 SYNC_V0_H0
#endif

// Not const: the DMA must read them from RAM, never from flash.
static uint32_t vblank_line_vsync_off[] = {
	CMD_RAW_REPEAT | H_FRONT_PORCH, SYNC_VOFF_H1,
	CMD_RAW_REPEAT | H_SYNC_WIDTH, SYNC_VOFF_H0,
	CMD_RAW_REPEAT | (H_BACK_PORCH + VIDEO_WIDTH), SYNC_VOFF_H1,
};

static uint32_t vblank_line_vsync_on[] = {
	CMD_RAW_REPEAT | H_FRONT_PORCH, SYNC_VON_H1,
	CMD_RAW_REPEAT | H_SYNC_WIDTH, SYNC_VON_H0,
	CMD_RAW_REPEAT | (H_BACK_PORCH + VIDEO_WIDTH), SYNC_VON_H1,
};

static uint32_t vactive_line[] = {
	CMD_RAW_REPEAT | H_FRONT_PORCH, SYNC_VOFF_H1,
	CMD_NOP,
	CMD_RAW_REPEAT | H_SYNC_WIDTH, SYNC_VOFF_H0,
	CMD_NOP,
	CMD_RAW_REPEAT | H_BACK_PORCH, SYNC_VOFF_H1,
	CMD_TMDS | VIDEO_WIDTH,
};

void video_build_lines(video_lines_t *lines) {
	*lines = (video_lines_t){
		.vsync_off = {vblank_line_vsync_off, count_of(vblank_line_vsync_off)},
		.vsync_on = {vblank_line_vsync_on, count_of(vblank_line_vsync_on)},
		.active = {vactive_line, count_of(vactive_line)},
	};
}
