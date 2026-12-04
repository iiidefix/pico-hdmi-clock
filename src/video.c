// 640x480 or 800x480 at 60 Hz, 1 bit per pixel, on the HSTX port (GP12 to GP19).
// Based on the pico-examples hstx/dvi_out_hstx_encoder program.

#include "video.h"

#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/structs/hstx_ctrl.h"
#include "hardware/structs/hstx_fifo.h"
#include "hardware/sync.h"
#include "hardware/vreg.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

#if VIDEO_800X480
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

#define CMD_RAW (0x0u << 12)
#define CMD_RAW_REPEAT (0x1u << 12)
#define CMD_TMDS (0x2u << 12)
#define CMD_NOP (0xfu << 12)

// TMDS control symbols for the sync bits: CTRL_<vsync level><hsync level>.
#define TMDS_CTRL_00 0x354u
#define TMDS_CTRL_01 0x0abu
#define TMDS_CTRL_10 0x154u
#define TMDS_CTRL_11 0x2abu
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

#define DMA_PING 0
#define DMA_PONG 1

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

static uint32_t framebuffers[2][VIDEO_HEIGHT * VIDEO_WORDS_PER_LINE];

// The interrupt handler reads these. Core 1 owns them while video runs.
static const uint32_t *volatile front = framebuffers[0];
static uint32_t *volatile back = framebuffers[1];
static volatile bool swap_requested;

static uint32_t v_scanline;
static bool vactive_cmdlist_posted;
static bool dma_pong;

// Runs from RAM so that flash access never delays a video line.
static void __scratch_x("") dma_irq_handler(void) {
	uint ch_num = dma_pong ? DMA_PONG : DMA_PING;
	dma_channel_hw_t *ch = &dma_hw->ch[ch_num];
	dma_hw->intr = 1u << ch_num;
	dma_pong = !dma_pong;

	if (v_scanline >= V_FRONT_PORCH && v_scanline < V_FRONT_PORCH + V_SYNC_WIDTH) {
		ch->read_addr = (uintptr_t)vblank_line_vsync_on;
		ch->transfer_count = count_of(vblank_line_vsync_on);
	} else if (v_scanline < V_FRONT_PORCH + V_SYNC_WIDTH + V_BACK_PORCH) {
		ch->read_addr = (uintptr_t)vblank_line_vsync_off;
		ch->transfer_count = count_of(vblank_line_vsync_off);
	} else if (!vactive_cmdlist_posted) {
		ch->read_addr = (uintptr_t)vactive_line;
		ch->transfer_count = count_of(vactive_line);
		vactive_cmdlist_posted = true;
	} else {
		uint line = v_scanline - (V_TOTAL_LINES - VIDEO_HEIGHT);
		ch->read_addr = (uintptr_t)&front[line * VIDEO_WORDS_PER_LINE];
		ch->transfer_count = VIDEO_WORDS_PER_LINE;
		vactive_cmdlist_posted = false;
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

static void hstx_init(void) {
	// Pixel data: one bit per pixel, the same on all three lanes. The rotation
	// moves bit 0 to bit 7, which the encoder reads as the colour. Each pixel
	// shifts the word right by 1 bit, 32 times per word (field value 0 is 32).
	uint32_t lane = (0u << HSTX_CTRL_EXPAND_TMDS_L0_NBITS_LSB) | (25u << HSTX_CTRL_EXPAND_TMDS_L0_ROT_LSB);
	hstx_ctrl_hw->expand_tmds =
		(lane << 0) |
		(0u << HSTX_CTRL_EXPAND_TMDS_L1_NBITS_LSB) | (25u << HSTX_CTRL_EXPAND_TMDS_L1_ROT_LSB) |
		(0u << HSTX_CTRL_EXPAND_TMDS_L2_NBITS_LSB) | (25u << HSTX_CTRL_EXPAND_TMDS_L2_ROT_LSB);
	hstx_ctrl_hw->expand_shift =
		(0u << HSTX_CTRL_EXPAND_SHIFT_ENC_N_SHIFTS_LSB) |
		(1u << HSTX_CTRL_EXPAND_SHIFT_ENC_SHIFT_LSB) |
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
	// Data pairs: lane 0 on D0 (GP12/13), lane 1 on D1 (GP18/19), lane 2 on D2 (GP16/17).
	static const int lane_to_output_bit[3] = {0, 6, 4};
	for (int i = 0; i < 3; i++) {
		int bit = lane_to_output_bit[i];
		uint32_t sel = ((i * 10) << HSTX_CTRL_BIT0_SEL_P_LSB) | ((i * 10 + 1) << HSTX_CTRL_BIT0_SEL_N_LSB);
		hstx_ctrl_hw->bit[bit] = sel;
		hstx_ctrl_hw->bit[bit + 1] = sel | HSTX_CTRL_BIT0_INV_BITS;
	}
	for (int pin = 12; pin <= 19; pin++) {
		gpio_set_function(pin, 0); // Function 0 is HSTX on GP12 to GP19.
	}
}

static void dma_init(void) {
	for (int ch = DMA_PING; ch <= DMA_PONG; ch++) {
		dma_channel_config c = dma_channel_get_default_config(ch);
		channel_config_set_chain_to(&c, ch == DMA_PING ? DMA_PONG : DMA_PING);
		channel_config_set_dreq(&c, DREQ_HSTX);
		dma_channel_configure(ch, &c, &hstx_fifo_hw->fifo, vblank_line_vsync_off, count_of(vblank_line_vsync_off), false);
	}
	dma_hw->ints0 = (1u << DMA_PING) | (1u << DMA_PONG);
	dma_hw->inte0 = (1u << DMA_PING) | (1u << DMA_PONG);
	irq_set_exclusive_handler(DMA_IRQ_0, dma_irq_handler);
	irq_set_enabled(DMA_IRQ_0, true);
	dma_channel_start(DMA_PING);
}

void video_run(void) {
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
