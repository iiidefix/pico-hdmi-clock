// The lines of 1280x720 at 50 Hz (720p50) with HDMI framing. The ATEM Mini Pro
// accepts only 720p and 1080p, not 640x480.

#include "video_lines.h"

#include <stdbool.h>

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

void video_build_lines(video_lines_t *lines) {
	lines->vsync_off = (video_line_t){vblank_line_vsync_off, build_line(vblank_line_vsync_off, 0, false)};
	lines->vsync_on = (video_line_t){vblank_line_vsync_on, build_line(vblank_line_vsync_on, 1, false)};
	lines->active = (video_line_t){vactive_line, build_line(vactive_line, 0, true)};
}
