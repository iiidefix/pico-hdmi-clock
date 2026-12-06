#include <stdio.h>
#include <string.h>

#include "pico/multicore.h"
#include "pico/stdlib.h"
#ifdef CYW43_WL_GPIO_LED_PIN
#include "pico/cyw43_arch.h"
#endif

#include "clocks.h"
#include "config.h"
#include "draw.h"
#include "log.h"
#include "menu.h"
#include "net.h"
#if TIME_FROM_GPS
#include "net_gps.h"
#else
#include "remote.h"
#endif
#include "timekeep.h"
#include "video.h"
#include "zones.h"

static timekeep_t clock_state;

// The board LED flashes this long at the start of each second, if switched on.
#define LED_ON_US 100000

// The display's hot plug detect (HPD, HDMI pin 19) on GPIO11, through a 100k/100k
// divider. The Feather's FPC adapter has it built in; on the Pico it is soldered
// to the DVI Sock (see README). With "Display detect" on, the video output goes
// off without a display. On the Feather the video jams the GPS.
#define HPD_PIN 11
#define HPD_DEBOUNCE_US 200000

// The screen flash intervals in minutes, in the order of the menu choices.
static const uint8_t screen_flash_minutes[SCREEN_FLASH_COUNT] = {0, 1, 5, 10, 15, 30, 60};
// The colours as RGB bit masks for video_set_colours(), in the order of the
// menu choices.
static const uint8_t fg_colour_rgb[FG_COLOUR_COUNT] = {7, 4, 2, 1, 6, 3, 5, 0};
static const uint8_t bg_colour_rgb[BG_COLOUR_COUNT] = {0, 7, 4, 2, 1, 6, 3, 5};
// How long the screen flash lasts.
#define SCREEN_FLASH_US 200000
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
	clocks_init();

	stdio_init_all();
	config_load();
	draw_init(config.clock_layout < LAYOUT_COUNT ? config.clock_layout : LAYOUT_DIGITAL, config.rotation % 4, config.title[0] != 0, config.digit_style < DIGIT_STYLE_COUNT ? config.digit_style : DIGITS_SQUARE, config.text_font < TEXT_FONT_COUNT ? config.text_font : TEXT_PIXEL, config.face_style < FACE_STYLE_COUNT ? config.face_style : FACE_CLASSIC);

	menu_init(menu_get_utc, menu_set_utc);
	video_claim_dma();
	bool net_ok = net_init(on_sync);
	if (!net_ok) {
		LOG("wifi: init failed\n");
	}
#if !TIME_FROM_GPS
	// Scan before the video starts: the video can jam the channel.
	clocks_for_channel(net_ok ? net_find_channel() : 0);
	if (net_ok) {
		remote_init();
	}
#endif

	draw_clear(video_back_buffer());
	video_set_colours(fg_colour_rgb[config.fg_colour < FG_COLOUR_COUNT ? config.fg_colour : 0], bg_colour_rgb[config.bg_colour < BG_COLOUR_COUNT ? config.bg_colour : 0]);
	multicore_launch_core1(video_run);
	video_present();
	led_init(net_ok);
	bool led_shown = false;
	// Without the HPD wiring the pin floats, so it counts only with the setting on.
	bool display_on = true;
	if (config.hpd) {
		gpio_init(HPD_PIN);
		gpio_disable_pulls(HPD_PIN);
	}
	uint64_t hpd_stable_us = 0;

	int64_t shown_second = -2;
	// The second that last flashed, and when its flash ends. 0: no flash on screen.
	int64_t flashed_second = -1;
	uint64_t flash_end_us = 0;
	// Easter egg: true during 12:34:56, while the hands spin once around.
	bool spinning = false;
	timekeep_status_t shown_status = -1;
#if TIME_FROM_GPS
	char shown_label[80] = "";
#endif
	while (true) {
		net_poll();
		menu_poll();
#if !TIME_FROM_GPS
		// The access point may have moved to a channel that the video jams.
		if (net_rescan_due()) {
			video_set_output(false);
			clocks_for_channel(net_find_channel());
			video_set_output(display_on);
		}
#endif

		uint64_t now = time_us_64();
		timekeep_status_t status = timekeep_status(&clock_state, now, net_link_up(), config.resync_interval_s, config.max_sync_age_s);
		int64_t utc_us;
		int64_t second = timekeep_utc_us(&clock_state, now, &utc_us) ? utc_us / 1000000 : -1;

		if (config.hpd) {
			bool hpd = gpio_get(HPD_PIN);
			if (hpd == display_on) {
				hpd_stable_us = now;
			} else if (now - hpd_stable_us > HPD_DEBOUNCE_US) {
				display_on = hpd;
				video_set_output(display_on);
				LOG(display_on ? "display: connected\n" : "display: none, video off\n");
			}
		}

		const char *tz_rule = zone_rule(config.tz_rule);
		uint32_t frac_us = second >= 0 ? (uint32_t)(utc_us % 1000000) : 0;
#if TIME_FROM_GPS
		// Two flashes a second with a GPS fix, one without. Always on without a
		// display, so the GPS state shows outdoors.
		bool led_on = (config.blink_led || !display_on) && second >= 0 &&
			(frac_us < LED_ON_US || (net_link_up() && frac_us >= 2 * LED_ON_US && frac_us < 3 * LED_ON_US));
#else
		bool led_on = config.blink_led && second >= 0 && frac_us < LED_ON_US;
#endif
		if (led_ok && led_on != led_shown) {
			led_set(led_on);
			led_shown = led_on;
		}

#if TIME_FROM_GPS
		// The label can change without a new second, for example when the first
		// GPS sentence arrives before the clock has a time.
		char label[80];
		net_gps_label(label, sizeof label, second, tz_rule);
		bool label_changed = strcmp(label, shown_label) != 0;
#else
		bool label_changed = false;
#endif
		bool flash_over = flash_end_us && now >= flash_end_us;
		if (second != shown_second || status != shown_status || label_changed || flash_over || spinning) {
			flash_end_us = 0;
			uint32_t *fb = video_back_buffer();
			draw_clear(fb);
			draw_shift(config.pixel_shift ? (uint32_t)(now / 60000000) : 0);
			struct tm local = {.tm_hour = -1};
			if (second >= 0) {
				timekeep_local(second, tz_rule, &local);
			}
			draw_title(fb, config.title);
			// Easter eggs: the hands spin once around during 12:34:56, redrawn each
			// frame, and the label shows LEET during 13:37.
			spinning = second >= 0 && local.tm_hour == 12 && local.tm_min == 34 && local.tm_sec == 56;
			draw_spin(spinning ? frac_us / 1000000.0f : 0);
			bool leet = second >= 0 && local.tm_hour == 13 && local.tm_min == 37;
			draw_time(fb, local.tm_hour, local.tm_min, local.tm_sec);
			if (second >= 0) {
				draw_date(fb, local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
				bool named = tz_rule != config.tz_rule;
				draw_zone(fb, named ? config.tz_rule : NULL, timekeep_utc_offset_min(second, tz_rule));
			}
#if TIME_FROM_GPS
			// Boards without Wi-Fi show the time source and the last GPS fix.
			draw_label(fb, leet ? "LEET" : label);
#else
			draw_label(fb, leet ? "LEET" : status_label(status));
#endif
			draw_finish(fb);
			// The screen flash: the whole picture inverted at the start of each
			// interval, counted from the full hour. A redraw after SCREEN_FLASH_US
			// ends it, and the same second does not flash again.
			int flash_min = config.screen_flash < SCREEN_FLASH_COUNT ? screen_flash_minutes[config.screen_flash] : 0;
			if (flash_min && second >= 0 && second != flashed_second && local.tm_sec == 0 && local.tm_min % flash_min == 0) {
				draw_invert(fb);
				flashed_second = second;
				flash_end_us = now + SCREEN_FLASH_US;
			}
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
