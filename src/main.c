#include <stdio.h>
#include <string.h>

#include "hardware/clocks.h"
#include "hardware/pll.h"
#include "hardware/vreg.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#ifdef CYW43_WL_GPIO_LED_PIN
#include "pico/cyw43_arch.h"
#endif

#include "config.h"
#include "draw.h"
#include "log.h"
#include "menu.h"
#include "net.h"
#if TIME_FROM_GPS
#include "net_gps.h"
#endif
#include "timekeep.h"
#include "video.h"
#include "zones.h"

static timekeep_t clock_state;

// The board LED flashes this long at the start of each second, if switched on.
#define LED_ON_US 100000
static bool led_ok;

// On the Pico 2 W the LED hangs off the Wi-Fi chip, so it works only after
// net_init() started the chip.
static void led_init(bool net_ok) {
#ifdef CYW43_WL_GPIO_LED_PIN
	led_ok = net_ok;
#else
	gpio_init(PICO_DEFAULT_LED_PIN);
	gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
	(void)net_ok;
	led_ok = true;
#endif
}

static void led_set(bool on) {
#ifdef CYW43_WL_GPIO_LED_PIN
	cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, on);
#else
	gpio_put(PICO_DEFAULT_LED_PIN, on);
#endif
}

static void on_sync(uint32_t utc_s, uint32_t utc_us, uint64_t mono_us) {
	timekeep_record_sync(&clock_state, utc_s, utc_us, mono_us);
	LOG("sync: utc %lu.%06lu\n", (unsigned long)utc_s, (unsigned long)utc_us);
}

// The settings menu reads and sets the clock through these.
static int64_t menu_get_utc(void) {
	int64_t utc_us;
	return timekeep_utc_us(&clock_state, time_us_64(), &utc_us) ? utc_us / 1000000 : -1;
}

static void menu_set_utc(int64_t utc_s, uint32_t utc_us, uint64_t mono_us) {
	timekeep_record_sync(&clock_state, (uint32_t)utc_s, utc_us, mono_us);
#if TIME_FROM_GPS
	net_gps_manual_set(utc_s, utc_us, mono_us);
#endif
}

#if !TIME_FROM_GPS
static const char *status_label(timekeep_status_t status) {
	switch (status) {
	case STATUS_STALE:
		return "STALE";
	case STATUS_NOT_SYNCED:
		return "NOT SYNCHRONIZED";
	default:
		return "";
	}
}
#endif

int main(void) {
#if VIDEO_720P
	// HSTX runs straight from the PLL at 370.5 MHz (12 MHz / 2 * 247 / 4) for the
	// 74.1 MHz pixel clock, and needs 1.30 V. 74.1 MHz keeps the 33rd harmonic at
	// 2445 MHz, out of Wi-Fi channels 1 and 11; 74.4 MHz jammed channel 11. The CPU
	// and flash run at half the PLL clock. With everything at 372 MHz the Feather
	// does not start and the Pico 2 W froze after about 80 s.
	vreg_set_voltage(VREG_VOLTAGE_1_30);
	sleep_ms(10);
	clock_configure_undivided(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX, CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, USB_CLK_HZ);
	pll_init(pll_sys, 2, 1482000000, 4, 1);
	clock_configure_int_divider(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX, CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, 370500000, 2);
	clock_configure_undivided(clk_hstx, 0, CLOCKS_CLK_HSTX_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, 370500000);
	// clk_peri clocks the UART. It followed clk_sys, but the SDK still assumed the
	// old speed, so the GPS UART ran 23 % fast. Take it from the 48 MHz USB PLL.
	clock_configure_undivided(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, USB_CLK_HZ);
#else
	// 126 MHz gives the 25.2 MHz pixel clock. Higher voltage keeps HSTX stable.
	vreg_set_voltage(VREG_VOLTAGE_1_20);
	sleep_ms(10);
	set_sys_clock_khz(126000, true);
#endif

	stdio_init_all();
	config_load();
	draw_set_analogue(config.analogue_clock);

	draw_clear(video_back_buffer());
	multicore_launch_core1(video_run);
	video_present();

	menu_init(menu_get_utc, menu_set_utc);
	bool net_ok = net_init(on_sync);
	if (!net_ok) {
		LOG("wifi: init failed\n");
	}
	led_init(net_ok);
	bool led_shown = false;

	int64_t shown_second = -2;
	timekeep_status_t shown_status = -1;
#if TIME_FROM_GPS
	char shown_label[80] = "";
#endif
	while (true) {
		net_poll();
		menu_poll();

		uint64_t now = time_us_64();
		timekeep_status_t status = timekeep_status(&clock_state, now, net_link_up(), config.resync_interval_s, config.max_sync_age_s);
		int64_t utc_us;
		int64_t second = timekeep_utc_us(&clock_state, now, &utc_us) ? utc_us / 1000000 : -1;

		bool led_on = config.blink_led && second >= 0 && utc_us % 1000000 < LED_ON_US;
		if (led_ok && led_on != led_shown) {
			led_set(led_on);
			led_shown = led_on;
		}

#if TIME_FROM_GPS
		// The label can change without a new second, for example when the first
		// GPS sentence arrives before the clock has a time.
		char label[80];
		net_gps_label(label, sizeof label, second, zone_rule(config.tz_rule));
		bool label_changed = strcmp(label, shown_label) != 0;
#else
		bool label_changed = false;
#endif
		if (second != shown_second || status != shown_status || label_changed) {
			uint32_t *fb = video_back_buffer();
			draw_clear(fb);
			struct tm local = {.tm_hour = -1};
			if (second >= 0) {
				timekeep_local(second, zone_rule(config.tz_rule), &local);
			}
			draw_time(fb, local.tm_hour, local.tm_min, local.tm_sec);
			if (second >= 0) {
				draw_date(fb, local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
				bool named = zone_rule(config.tz_rule) != config.tz_rule;
				draw_zone(fb, named ? config.tz_rule : NULL, timekeep_utc_offset_min(second, zone_rule(config.tz_rule)));
			}
#if TIME_FROM_GPS
			// Boards without Wi-Fi show the time source and the last GPS fix.
			draw_label(fb, label);
#else
			draw_label(fb, status_label(status));
#endif
			video_present();

			if (status != shown_status) {
				LOG("status: %s\n", status == STATUS_NORMAL ? "normal" : status == STATUS_STALE ? "stale" : "not synchronized");
			}
			if (second >= 0 && second != shown_second) {
				LOG("shown %02d:%02d:%02d\n", local.tm_hour, local.tm_min, local.tm_sec);
			}
			shown_second = second;
			shown_status = status;
#if TIME_FROM_GPS
			strcpy(shown_label, label);
#endif
		}
		sleep_ms(2);
	}
}
