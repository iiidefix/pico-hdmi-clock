// 1280x720 at 50 Hz (720p50) with HDMI framing, 1 bit per pixel, on the HSTX
// port (GP12 to GP19): the DVI Sock on the Pico 2 W or the 22-pin FPC adapter on
// the Feather RP2350. The ATEM Mini Pro accepts only 720p and 1080p, not 640x480.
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

// Timing for 720p50 (CEA-861): 750 lines, active-high syncs. The pixel clock is
// 74.1 MHz (370.5 MHz / 5, set in main.c), 0.2% below the standard 74.25 MHz,
// which no integer PLL setting reaches. The frame rate is 49.9 Hz.
#define H_FRONT_PORCH 440
#define H_SYNC_WIDTH 40
#define H_BACK_PORCH 220
#define V_FRONT_PORCH 5
#define V_SYNC_WIDTH 5
#define V_BACK_PORCH 20
#define V_TOTAL_LINES (V_FRONT_PORCH + V_SYNC_WIDTH + V_BACK_PORCH + VIDEO_HEIGHT)

#define CMD_RAW (0x0u << 12)
#define CMD_RAW_REPEAT (0x1u << 12)
#define CMD_TMDS (0x2u << 12)
#define CMD_NOP (0xfu << 12)

// TMDS control symbols for the sync bits. The first digit is VSYNC, the second HSYNC.
#define TMDS_CTRL_00 0x354u
#define TMDS_CTRL_01 0x0abu
#define TMDS_CTRL_10 0x154u
#define TMDS_CTRL_11 0x2abu

#define DMA_PING 0
#define DMA_PONG 1

// HDMI framing (HDMI 1.4, the same structure as the open-source hdl-util/hdmi
// transmitter, MIT or Apache 2.0). Each line carries one data island with an AVI
// InfoFrame, and each line with picture data ends with a video preamble and a
// video guard band. A plain DVI signal has none of these, and the ATEM rejects it.
#define VIDEO_ID_CODE 19 // CEA-861 VIC 19 is 1280x720 at 50 Hz
// 1: bit 3 of channel 0 is low in the first clock of each data island packet.
// 0: it stays high, as in the hdl-util reference code. Both gave the same result
// on the ATEM (black), so the right value is not known.
#define PACKET_START_BIT_LOW 0

#define LINE_MAX 128

static uint32_t vblank_line_vsync_off[LINE_MAX];
static uint32_t vblank_line_vsync_on[LINE_MAX];
static uint32_t vactive_line[LINE_MAX];
static uint32_t vblank_off_len, vblank_on_len, vactive_len;

// 4-bit to 10-bit TERC4 symbols for the data island.
static const uint16_t terc4[16] = {
	0b1010011100, 0b1001100011, 0b1011100100, 0b1011100010,
	0b0101110001, 0b0100011110, 0b0110001110, 0b0100111100,
	0b1011001100, 0b0100111001, 0b0110011100, 0b1011000110,
	0b1010001110, 0b1001110001, 0b0101100011, 0b1011000011,
};
static const uint16_t ctrl_symbol[4] = {TMDS_CTRL_00, TMDS_CTRL_01, TMDS_CTRL_10, TMDS_CTRL_11};

// The two sync bits (vsync << 1 | hsync) go on lane 0. The other two lanes carry
// control bits: lane 1 is 1 in preambles, lane 2 is 1 in the data island preamble.
static uint32_t ctrl_word(int sync, int lane1, int lane2) {
	return ctrl_symbol[sync] | (ctrl_symbol[lane1] << 10) | ((uint32_t)ctrl_symbol[lane2] << 20);
}

static uint32_t data_island_guard(int sync) {
	return terc4[12 + sync] | (0b0100110011u << 10) | (0b0100110011u << 20);
}

static uint32_t video_guard(void) {
	return 0b1011001100u | (0b0100110011u << 10) | (0b1011001100u << 20);
}

// The ECC of the packet: a bit-serial polynomial division, least significant bit first.
static uint8_t packet_ecc(const uint8_t *bytes, int n) {
	uint8_t ecc = 0;
	for (int i = 0; i < n * 8; i++) {
		int bit = (bytes[i / 8] >> (i % 8)) & 1;
		ecc = (uint8_t)((ecc >> 1) ^ (((ecc & 1) ^ bit) ? 0x83 : 0));
	}
	return ecc;
}

// Builds the 32 words of the AVI InfoFrame packet for one value of vsync.
static void build_avi_packet(uint32_t *words, int vsync) {
	uint8_t header[3] = {0x82, 0x02, 13};
	uint8_t pb[28] = {0};
	pb[1] = 0x00; // RGB, no bar or scan information
	pb[2] = 0x20; // 16:9 picture
	pb[3] = 0x08; // RGB with full range quantization
	pb[4] = VIDEO_ID_CODE;
	uint8_t sum = header[0] + header[1] + header[2];
	for (int i = 1; i <= 13; i++) {
		sum += pb[i];
	}
	pb[0] = (uint8_t)(0x100 - sum);

	uint8_t header_ecc = packet_ecc(header, 3);
	uint8_t sub_ecc[4];
	for (int k = 0; k < 4; k++) {
		sub_ecc[k] = packet_ecc(&pb[7 * k], 7);
	}
	for (int c = 0; c < 32; c++) {
		int header_bit = c < 24 ? (header[c / 8] >> (c % 8)) & 1 : (header_ecc >> (c - 24)) & 1;
		int even = 0, odd = 0;
		for (int k = 0; k < 4; k++) {
			for (int half = 0; half < 2; half++) {
				int j = 2 * c + half;
				int bit = j < 56 ? (pb[7 * k + j / 8] >> (j % 8)) & 1 : (sub_ecc[k] >> (j - 56)) & 1;
				if (half == 0) {
					even |= bit << k;
				} else {
					odd |= bit << k;
				}
			}
		}
		int bit3 = PACKET_START_BIT_LOW ? (c != 0) : 1;
		int lane0 = (bit3 << 3) | (header_bit << 2) | (vsync << 1);
		words[c] = terc4[lane0] | (terc4[even] << 10) | ((uint32_t)terc4[odd] << 20);
	}
}

// One line without picture data, or with it when `active` is set. The line starts
// at the front porch. The data island sits at the start of the front porch.
static uint32_t build_line(uint32_t *l, int vsync, bool active) {
	int sync = vsync << 1;
	uint32_t n = 0;
	l[n++] = CMD_RAW_REPEAT | 4;
	l[n++] = ctrl_word(sync, 0, 0);
	l[n++] = CMD_RAW_REPEAT | 8; // data island preamble
	l[n++] = ctrl_word(sync, 1, 1);
	l[n++] = CMD_RAW_REPEAT | 2; // leading guard band
	l[n++] = data_island_guard(sync);
	l[n++] = CMD_RAW | 32;
	build_avi_packet(&l[n], vsync);
	n += 32;
	l[n++] = CMD_RAW_REPEAT | 2; // trailing guard band
	l[n++] = data_island_guard(sync);
	l[n++] = CMD_RAW_REPEAT | (H_FRONT_PORCH - 48);
	l[n++] = ctrl_word(sync, 0, 0);
	l[n++] = CMD_NOP;
	l[n++] = CMD_RAW_REPEAT | H_SYNC_WIDTH;
	l[n++] = ctrl_word(sync | 1, 0, 0);
	l[n++] = CMD_NOP;
	if (active) {
		l[n++] = CMD_RAW_REPEAT | (H_BACK_PORCH - 10);
		l[n++] = ctrl_word(sync, 0, 0);
		l[n++] = CMD_RAW_REPEAT | 8; // video preamble
		l[n++] = ctrl_word(sync, 1, 0);
		l[n++] = CMD_RAW_REPEAT | 2; // video guard band
		l[n++] = video_guard();
		l[n++] = CMD_TMDS | VIDEO_WIDTH;
	} else {
		l[n++] = CMD_RAW_REPEAT | (H_BACK_PORCH + VIDEO_WIDTH);
		l[n++] = ctrl_word(sync, 0, 0);
	}
	return n;
}

static void build_lines(void) {
	vblank_off_len = build_line(vblank_line_vsync_off, 0, false);
	vblank_on_len = build_line(vblank_line_vsync_on, 1, false);
	vactive_len = build_line(vactive_line, 0, true);
}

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
		ch->transfer_count = vblank_on_len;
	} else if (v_scanline < V_FRONT_PORCH + V_SYNC_WIDTH + V_BACK_PORCH) {
		ch->read_addr = (uintptr_t)vblank_line_vsync_off;
		ch->transfer_count = vblank_off_len;
	} else if (!vactive_cmdlist_posted) {
		ch->read_addr = (uintptr_t)vactive_line;
		ch->transfer_count = vactive_len;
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
		// 744 Mbit/s per lane needs fast edges.
		gpio_set_slew_rate(pin, GPIO_SLEW_RATE_FAST);
		gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_12MA);
	}
}

static void dma_init(void) {
	for (int ch = DMA_PING; ch <= DMA_PONG; ch++) {
		dma_channel_config c = dma_channel_get_default_config(ch);
		channel_config_set_chain_to(&c, ch == DMA_PING ? DMA_PONG : DMA_PING);
		channel_config_set_dreq(&c, DREQ_HSTX);
		dma_channel_configure(ch, &c, &hstx_fifo_hw->fifo, vblank_line_vsync_off, vblank_off_len, false);
	}
	dma_hw->ints0 = (1u << DMA_PING) | (1u << DMA_PONG);
	dma_hw->inte0 = (1u << DMA_PING) | (1u << DMA_PONG);
	irq_set_exclusive_handler(DMA_IRQ_0, dma_irq_handler);
	irq_set_enabled(DMA_IRQ_0, true);
	dma_channel_start(DMA_PING);
}

void video_run(void) {
	build_lines();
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
