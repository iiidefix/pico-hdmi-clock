#include <stdio.h>

#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

#include "config.h"
#include "draw.h"
#include "log.h"
#include "menu.h"
#include "net.h"
#include "timekeep.h"
#include "video.h"
#include "zones.h"

static timekeep_t clock_state;

static void on_sync(uint32_t utc_s, uint32_t utc_us, uint64_t mono_us) {
	timekeep_record_sync(&clock_state, utc_s, utc_us, mono_us);
	LOG("sync: utc %lu.%06lu\n", (unsigned long)utc_s, (unsigned long)utc_us);
}

// The settings menu reads and sets the clock through these.
static int64_t menu_get_utc(void) {
	int64_t utc_us;
	return timekeep_utc_us(&clock_state, time_us_64(), &utc_us) ? utc_us / 1000000 : -1;
}

static void menu_set_utc(int64_t utc_s) {
	timekeep_record_sync(&clock_state, (uint32_t)utc_s, 0, time_us_64());
}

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

int main(void) {
	// 126 MHz gives the 25.2 MHz pixel clock. Higher voltage keeps HSTX stable.
	vreg_set_voltage(VREG_VOLTAGE_1_20);
	sleep_ms(10);
	set_sys_clock_khz(126000, true);

	stdio_init_all();
	config_load();

	draw_clear(video_back_buffer());
	multicore_launch_core1(video_run);
	video_present();

	menu_init(menu_get_utc, menu_set_utc);
	if (!net_init(on_sync)) {
		LOG("wifi: init failed\n");
	}

	int64_t shown_second = -2;
	timekeep_status_t shown_status = -1;
	while (true) {
		net_poll();
		menu_poll();

		uint64_t now = time_us_64();
		timekeep_status_t status = timekeep_status(&clock_state, now, net_link_up(), config.resync_interval_s, config.max_sync_age_s);
		int64_t utc_us;
		int64_t second = timekeep_utc_us(&clock_state, now, &utc_us) ? utc_us / 1000000 : -1;

		if (second != shown_second || status != shown_status) {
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
			draw_label(fb, status_label(status));
			video_present();

			if (status != shown_status) {
				LOG("status: %s\n", status == STATUS_NORMAL ? "normal" : status == STATUS_STALE ? "stale" : "not synchronized");
			}
			if (second >= 0 && second != shown_second) {
				LOG("shown %02d:%02d:%02d\n", local.tm_hour, local.tm_min, local.tm_sec);
			}
			shown_second = second;
			shown_status = status;
		}
		sleep_ms(2);
	}
}
