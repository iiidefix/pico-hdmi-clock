// The video output on the HSTX port (GP12 to GP19), 1 bit per pixel: the DVI
// Sock on the Pico 2 W or the 22-pin FPC adapter on the Feather RP2350.
// video_dvi.c or video_720p.c builds the lines of the video mode.
// Based on the pico-examples hstx/dvi_out_hstx_encoder program.

#include "video.h"
#include "video_lines.h"

#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/structs/hstx_ctrl.h"
#include "hardware/structs/hstx_fifo.h"
#include "hardware/sync.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

#define DMA_PING 0
#define DMA_PONG 1

static video_lines_t lines;

static uint32_t framebuffers[2][VIDEO_HEIGHT * VIDEO_WORDS_PER_LINE];

// The HSTX port gets 4 bits per pixel: bit 0 is the pixel, bit 1 its opposite,
// bit 2 always 0 and bit 3 always 1. Each colour channel reads one of them, so
// it is on for the lit pixels, the dark pixels, all pixels or none. The
// interrupt handler widens each line of the 1-bit framebuffer into one of these
// two line buffers just before it goes out.
#define LINE_WORDS (VIDEO_WIDTH / 8)
static uint32_t line_buffers[2][LINE_WORDS];
// The 4-bit pixels for each byte of 8 framebuffer pixels. Not const: the
// interrupt handler must read it from RAM, never from flash.
static uint32_t widen[256];
// The colours as RGB bit masks: 4 red, 2 green, 1 blue.
static uint8_t fg_rgb = 7, bg_rgb = 0;

// The interrupt handler reads these. Core 1 owns them while video runs.
static const uint32_t *volatile front = framebuffers[0];
static uint32_t *volatile back = framebuffers[1];
static volatile bool swap_requested;

static uint32_t v_scanline;
static bool vactive_cmdlist_posted;
static bool dma_pong;

// Widens a framebuffer line into a line buffer.
static void __scratch_x("") widen_line(uint line, uint32_t *out) {
	const uint32_t *in = &front[line * VIDEO_WORDS_PER_LINE];
	for (uint i = 0; i < VIDEO_WORDS_PER_LINE; i++) {
		uint32_t w = in[i];
		out[0] = widen[w & 0xff];
		out[1] = widen[(w >> 8) & 0xff];
		out[2] = widen[(w >> 16) & 0xff];
		out[3] = widen[w >> 24];
		out += 4;
	}
}

// Runs from RAM so that flash access never delays a video line.
static void __scratch_x("") dma_irq_handler(void) {
	uint ch_num = dma_pong ? DMA_PONG : DMA_PING;
	dma_channel_hw_t *ch = &dma_hw->ch[ch_num];
	dma_hw->intr = 1u << ch_num;
	dma_pong = !dma_pong;

	if (v_scanline >= V_FRONT_PORCH && v_scanline < V_FRONT_PORCH + V_SYNC_WIDTH) {
		ch->read_addr = (uintptr_t)lines.vsync_on.words;
		ch->transfer_count = lines.vsync_on.len;
	} else if (v_scanline < V_FRONT_PORCH + V_SYNC_WIDTH + V_BACK_PORCH) {
		ch->read_addr = (uintptr_t)lines.vsync_off.words;
		ch->transfer_count = lines.vsync_off.len;
		if (v_scanline == V_FRONT_PORCH + V_SYNC_WIDTH + V_BACK_PORCH - 1) {
			// The last blank line: prepare the first picture line.
			widen_line(0, line_buffers[0]);
		}
	} else if (!vactive_cmdlist_posted) {
		ch->read_addr = (uintptr_t)lines.active.words;
		ch->transfer_count = lines.active.len;
		vactive_cmdlist_posted = true;
	} else {
		uint line = v_scanline - (V_TOTAL_LINES - VIDEO_HEIGHT);
		ch->read_addr = (uintptr_t)line_buffers[line & 1];
		ch->transfer_count = LINE_WORDS;
		vactive_cmdlist_posted = false;
		// Prepare the next line after the DMA channel is set up, so the setup
		// is never late. The other buffer is free: its line has gone out.
		if (line + 1 < VIDEO_HEIGHT) {
			widen_line(line + 1, line_buffers[(line + 1) & 1]);
		}
	}

	if (!vactive_cmdlist_posted) {
		v_scanline = (v_scanline + 1) % V_TOTAL_LINES;
		// Swap at the start of vertical blank, so a redraw never tears.
		if (v_scanline == 0 && swap_requested) {
			const uint32_t *shown = front;
			front = back;
			back = (uint32_t *)shown;
			swap_requested = false;
		}
	}
}

// The rotation for the lane of one colour channel: it moves the 4-bit pixel's
// bit for that channel to bit 7, which the encoder reads as the colour (half
// brightness). Bit 0 (rotation 25) is the pixel, bit 1 (26) its opposite, bit 2
// (27) always 0 and bit 3 (28) always 1.
static uint32_t lane_rotation(uint8_t channel) {
	bool fg = fg_rgb & channel;
	bool bg = bg_rgb & channel;
	return fg && bg ? 28 : fg ? 25 : bg ? 26 : 27;
}

static void hstx_init(void) {
	// Lane 0 is blue, lane 1 green and lane 2 red. Each lane takes 1 bit.
	hstx_ctrl_hw->expand_tmds =
		(0u << HSTX_CTRL_EXPAND_TMDS_L0_NBITS_LSB) | (lane_rotation(1) << HSTX_CTRL_EXPAND_TMDS_L0_ROT_LSB) |
		(0u << HSTX_CTRL_EXPAND_TMDS_L1_NBITS_LSB) | (lane_rotation(2) << HSTX_CTRL_EXPAND_TMDS_L1_ROT_LSB) |
		(0u << HSTX_CTRL_EXPAND_TMDS_L2_NBITS_LSB) | (lane_rotation(4) << HSTX_CTRL_EXPAND_TMDS_L2_ROT_LSB);
	// Each pixel shifts the word right by 4 bits, 8 times per word.
	hstx_ctrl_hw->expand_shift =
		(8u << HSTX_CTRL_EXPAND_SHIFT_ENC_N_SHIFTS_LSB) |
		(4u << HSTX_CTRL_EXPAND_SHIFT_ENC_SHIFT_LSB) |
		(1u << HSTX_CTRL_EXPAND_SHIFT_RAW_N_SHIFTS_LSB) |
		(0u << HSTX_CTRL_EXPAND_SHIFT_RAW_SHIFT_LSB);

	hstx_ctrl_hw->csr = 0;
	hstx_ctrl_hw->csr =
		HSTX_CTRL_CSR_EXPAND_EN_BITS |
		(5u << HSTX_CTRL_CSR_CLKDIV_LSB) |
		(5u << HSTX_CTRL_CSR_N_SHIFTS_LSB) |
		(2u << HSTX_CTRL_CSR_SHIFT_LSB) |
		HSTX_CTRL_CSR_EN_BITS;

	// Clock pair on GP14/GP15 (HSTX bits 2 and 3).
	hstx_ctrl_hw->bit[2] = HSTX_CTRL_BIT0_CLK_BITS;
	hstx_ctrl_hw->bit[3] = HSTX_CTRL_BIT0_CLK_BITS | HSTX_CTRL_BIT0_INV_BITS;
#ifdef ADAFRUIT_FEATHER_RP2350
	// FPC adapter: lane 0 on D0 (GP18/19), lane 1 on D1 (GP16/17), lane 2 on D2 (GP12/13).
	static const int lane_to_output_bit[3] = {6, 4, 0};
#else
	// DVI Sock: lane 0 on D0 (GP12/13), lane 1 on D1 (GP18/19), lane 2 on D2 (GP16/17).
	static const int lane_to_output_bit[3] = {0, 6, 4};
#endif
	for (int i = 0; i < 3; i++) {
		int bit = lane_to_output_bit[i];
		uint32_t sel = ((i * 10) << HSTX_CTRL_BIT0_SEL_P_LSB) | ((i * 10 + 1) << HSTX_CTRL_BIT0_SEL_N_LSB);
		hstx_ctrl_hw->bit[bit] = sel;
		hstx_ctrl_hw->bit[bit + 1] = sel | HSTX_CTRL_BIT0_INV_BITS;
	}
	for (int pin = 12; pin <= 19; pin++) {
		gpio_set_function(pin, 0); // Function 0 is HSTX on GP12 to GP19.
#if VIDEO_720P
		// 744 Mbit/s per lane needs fast edges.
		gpio_set_slew_rate(pin, GPIO_SLEW_RATE_FAST);
		gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_12MA);
#endif
	}
}

static void dma_init(void) {
	for (int ch = DMA_PING; ch <= DMA_PONG; ch++) {
		dma_channel_config c = dma_channel_get_default_config(ch);
		channel_config_set_chain_to(&c, ch == DMA_PING ? DMA_PONG : DMA_PING);
		channel_config_set_dreq(&c, DREQ_HSTX);
		dma_channel_configure(ch, &c, &hstx_fifo_hw->fifo, lines.vsync_off.words, lines.vsync_off.len, false);
	}
	dma_hw->ints0 = (1u << DMA_PING) | (1u << DMA_PONG);
	dma_hw->inte0 = (1u << DMA_PING) | (1u << DMA_PONG);
	irq_set_exclusive_handler(DMA_IRQ_0, dma_irq_handler);
	irq_set_enabled(DMA_IRQ_0, true);
	dma_channel_start(DMA_PING);
}

void video_set_colours(uint8_t fg, uint8_t bg) {
	fg_rgb = fg;
	bg_rgb = bg;
}

void video_run(void) {
	video_build_lines(&lines);
	// Lit pixels become 1001, dark pixels 1010: see line_buffers.
	for (uint b = 0; b < 256; b++) {
		uint32_t w = 0;
		for (uint i = 0; i < 8; i++) {
			w |= (b & (1u << i) ? 0x9u : 0xau) << (4 * i);
		}
		widen[b] = w;
	}
	// Lets core 0 stop this core while it writes the flash.
	multicore_lockout_victim_init();
	hstx_init();
	dma_init();
	while (true) {
		__wfi();
	}
}

uint32_t *video_back_buffer(void) {
	return back;
}

void video_set_output(bool on) {
	for (int pin = 12; pin <= 19; pin++) {
		gpio_set_function(pin, on ? 0 : GPIO_FUNC_NULL); // Function 0 is HSTX.
	}
}

void video_claim_dma(void) {
	dma_channel_claim(DMA_PING);
	dma_channel_claim(DMA_PONG);
}

void video_present(void) {
	swap_requested = true;
	while (swap_requested) {
		tight_loop_contents();
	}
}
