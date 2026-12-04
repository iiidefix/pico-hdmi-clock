#include "clocks.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hardware/clocks.h"
#include "hardware/pll.h"
#include "hardware/vreg.h"
#include "pico/stdlib.h"

#include "log.h"

// One setting of the system PLL: 12 MHz / refdiv * fbdiv = vco_hz, then
// out = vco_hz / (postdiv1 * postdiv2). HSTX sends one pixel per 5 cycles of `out`.
typedef struct {
	uint8_t refdiv;
	uint32_t vco_hz;
	uint8_t postdiv1;
	uint8_t postdiv2;
} pll_setting_t;

// Each list starts with the setting for an unknown channel. Tests on 2026-12-04
// with the access point on channel 1: 74.1 MHz (720p) and 25.2 MHz (480p) jammed
// it, 74.7 MHz and 25.0 MHz did not. The jamming lines are the harmonics of the
// pixel clock, clk_sys and clk_hstx (see harmonic_in_channel()).
static const pll_setting_t settings[] = {
#if VIDEO_720P
	// HSTX runs straight from the PLL, the CPU and flash at half of it. With
	// everything at 372 MHz the Feather does not start and the Pico 2 W froze
	// after about 80 s. 74.1, 74.4 and 74.7 MHz work on the ATEM.
	{2, 1482000000, 4, 1}, // 74.1 MHz: channels 3-5, 10-13
	{2, 1494000000, 4, 1}, // 74.7 MHz: channels 1, 7-9
	{1, 1116000000, 3, 1}, // 74.4 MHz: channels 5-7, 12, 13
	{2, 1110000000, 3, 1}, // 74.0 MHz: channels 2-4, 10-13
#elif VIDEO_800X480
	// clk_sys and HSTX run at the PLL clock. CVT asks for 29.5 MHz.
	{1, 1476000000, 5, 2}, // 29.52 MHz: channels 5, 6, 11, 12
	{2, 1482000000, 5, 2}, // 29.64 MHz: channels 1, 2, 7, 8, 13
	{1, 1176000000, 4, 2}, // 29.40 MHz: channels 3, 4, 9, 10
#else
	// clk_sys and HSTX run at the PLL clock.
	{1, 1512000000, 6, 2}, // 25.2 MHz: channels 5, 10
	{1, 1500000000, 6, 2}, // 25.0 MHz: channels 1, 6, 11
	{1, 1488000000, 6, 2}, // 24.8 MHz: channels 2, 7, 12
	{1, 1524000000, 6, 2}, // 25.4 MHz: channels 4, 9
	{1, 888000000, 7, 1}, // 25.37 MHz: channels 3, 8, 13
#endif
};

#define SETTING_COUNT (sizeof settings / sizeof settings[0])

static const pll_setting_t *current;

static uint32_t pll_out_khz(const pll_setting_t *s) {
	return s->vco_hz / 1000 / (s->postdiv1 * s->postdiv2);
}

static void apply(const pll_setting_t *s) {
	uint32_t out_hz = s->vco_hz / (s->postdiv1 * s->postdiv2);
	// Run clk_sys from the USB PLL while the system PLL changes.
	clock_configure_undivided(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX, CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, USB_CLK_HZ);
	pll_init(pll_sys, s->refdiv, s->vco_hz, s->postdiv1, s->postdiv2);
#if VIDEO_720P
	clock_configure_int_divider(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX, CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, out_hz, 2);
	clock_configure_undivided(clk_hstx, 0, CLOCKS_CLK_HSTX_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, out_hz);
#else
	clock_configure_undivided(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX, CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, out_hz);
	clock_configure_undivided(clk_hstx, 0, CLOCKS_CLK_HSTX_CTRL_AUXSRC_VALUE_CLK_SYS, out_hz);
#endif
	current = s;
}

void clocks_init(void) {
#if VIDEO_720P
	vreg_set_voltage(VREG_VOLTAGE_1_30);
#else
	// Higher voltage keeps HSTX stable.
	vreg_set_voltage(VREG_VOLTAGE_1_20);
#endif
	sleep_ms(10);
	apply(&settings[0]);
	// clk_peri clocks the UART. If it followed clk_sys, the UART would run at the
	// wrong speed after a clock change. Take it from the 48 MHz USB PLL.
	clock_configure_undivided(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, USB_CLK_HZ);
}

// True if a multiple of f_khz lands in the channel: its center +-11 MHz.
static bool harmonic_in_channel(uint32_t f_khz, int channel) {
	uint32_t lo = (2396 + 5 * (uint32_t)channel) * 1000;
	uint32_t hi = lo + 22000;
	uint32_t first = (lo + f_khz - 1) / f_khz * f_khz;
	return first <= hi;
}

static bool jams(const pll_setting_t *s, int channel) {
	uint32_t out = pll_out_khz(s);
#if VIDEO_720P
	uint32_t sys = out / 2;
#else
	uint32_t sys = out;
#endif
	return harmonic_in_channel(out / 5, channel) || harmonic_in_channel(sys, channel) || harmonic_in_channel(out, channel);
}

void clocks_for_channel(int channel) {
	const pll_setting_t *pick = &settings[0];
	if (channel >= 1 && channel <= 13) {
		for (size_t i = 0; i < SETTING_COUNT; i++) {
			if (!jams(&settings[i], channel)) {
				pick = &settings[i];
				break;
			}
		}
	}
	LOG("video: pixel clock %lu kHz for Wi-Fi channel %d\n", (unsigned long)(pll_out_khz(pick) / 5), channel);
	if (pick != current) {
		apply(pick);
	}
}
