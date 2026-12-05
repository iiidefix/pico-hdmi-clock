// Time source for boards without Wi-Fi: the Ultimate GPS FeatherWing and the
// PCF8523 RTC on the Adalogger FeatherWing. Each one works without the other.
// - At start, the RTC gives the time, if it has one.
// - Without that, the GPS module's own battery-backed clock gives the time before
//   the first fix: RMC sentences without a fix still carry it.
// - A GPS fix syncs the clock: at the first fix, after each re-sync interval, and
//   whenever the clock is more than 0.5 s off (this also takes in leap seconds).
// - Each GPS sync and each time set by hand is written to the RTC.

#include "net.h"
#include "net_gps.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "pico/stdlib.h"

#include "config.h"
#include "gps.h"
#include "log.h"
#include "rtc.h"
#include "timekeep.h"

// The time from the start of the second to the stamp of the RMC sentence: the
// GPS's own output delay (GPS_NMEA_DELAY_MS, set in CMakeLists.txt) plus one
// character at 9600 baud.
#define RMC_DELAY_US (GPS_NMEA_DELAY_MS * 1000 + 1042)
// Without an RMC sentence with a fix for this long, the fix counts as lost.
#define FIX_TIMEOUT_US 3000000
#define STEP_LIMIT_US 500000
// The RTC holds whole seconds, so write it within this time after a second starts.
#define RTC_WRITE_WINDOW_US 50000
// Without a fix, the GPS module may send a default date. Only years 2025 to 2079
// count as a time from its clock.
#define GPS_CLOCK_MIN_UTC_S 1735689600ll // 2025-01-01
#define GPS_CLOCK_MAX_UTC_S 3471292800ll // 2080-01-01

typedef enum {
	SOURCE_NONE,
	SOURCE_RTC,
	SOURCE_MANUAL,
	SOURCE_GPS_CLOCK,
	SOURCE_GPS,
} source_t;

static const char *const source_names[] = {"", "RTC", "MANUAL", "GPS CLOCK", "GPS"};

static net_sync_callback_t sync_callback;
static source_t source;
// The same sync records as the clock in main.c, to compare it with GPS time.
static timekeep_t clock_copy;
static bool rtc_ok;
static bool rtc_write_pending;
static uint64_t last_gps_sync_us;
static bool had_fix;
static bool fix_now;
static int64_t last_fix_utc_s;
static uint64_t last_fix_us;
static bool have_pos;
static double last_lat, last_lon;

static void record(source_t src, int64_t utc_s, uint32_t utc_us, uint64_t mono_us) {
	timekeep_record_sync(&clock_copy, (uint32_t)utc_s, utc_us, mono_us);
	source = src;
	// Only a GPS fix and a time set by hand are good enough for the RTC.
	rtc_write_pending = rtc_ok && (src == SOURCE_GPS || src == SOURCE_MANUAL);
}

// Records the time and passes it to the clock in main.c.
static void sync_clock(source_t src, int64_t utc_s, uint32_t utc_us, uint64_t mono_us) {
	record(src, utc_s, utc_us, mono_us);
	sync_callback((uint32_t)utc_s, utc_us, mono_us);
}

bool net_init(net_sync_callback_t on_sync) {
	sync_callback = on_sync;
	rtc_ok = rtc_init();
	int64_t utc_s;
	uint64_t mono_us;
	if (!rtc_ok) {
		LOG("rtc: not found\n");
	} else if (rtc_read(&utc_s, &mono_us)) {
		LOG("rtc: time read\n");
		sync_clock(SOURCE_RTC, utc_s, 0, mono_us);
	} else {
		LOG("rtc: no valid time\n");
	}
	gps_init();
	return true;
}

static void handle_fix(const gps_rmc_t *rmc, uint64_t now) {
	uint64_t mono_us = rmc->start_us - RMC_DELAY_US;
	int64_t gps_us = rmc->utc_s * 1000000 + rmc->utc_ms * 1000;
	int64_t clock_us;
	bool have_time = timekeep_utc_us(&clock_copy, mono_us, &clock_us);
	int64_t off_us = have_time ? clock_us - gps_us : 0;
	if (rmc->has_pos) {
		have_pos = true;
		last_lat = rmc->lat;
		last_lon = rmc->lon;
	}
	if (!fix_now) {
		LOG("gps: fix\n");
	}
	if (source != SOURCE_GPS || now - last_gps_sync_us >= (uint64_t)config.resync_interval_s * 1000000 || llabs(off_us) > STEP_LIMIT_US) {
		if (have_time) {
			LOG("gps: sync, the clock was %+lld ms off\n", (long long)(off_us / 1000));
		}
		sync_clock(SOURCE_GPS, rmc->utc_s, rmc->utc_ms * 1000, mono_us);
		last_gps_sync_us = now;
	}
	had_fix = true;
	fix_now = true;
	last_fix_utc_s = rmc->utc_s;
	last_fix_us = now;
}

void net_poll(void) {
	uint64_t now = time_us_64();
	gps_rmc_t rmc;
	if (gps_poll(&rmc)) {
		if (rmc.valid) {
			handle_fix(&rmc, now);
		} else if (source == SOURCE_NONE && rmc.utc_s >= GPS_CLOCK_MIN_UTC_S && rmc.utc_s < GPS_CLOCK_MAX_UTC_S) {
			// No other time yet: take the GPS module's clock until the first fix.
			uint64_t mono_us = rmc.start_us - RMC_DELAY_US;
			LOG("gps: time from the module clock, no fix yet\n");
			sync_clock(SOURCE_GPS_CLOCK, rmc.utc_s, rmc.utc_ms * 1000, mono_us);
		}
	}
	if (fix_now && now - last_fix_us > FIX_TIMEOUT_US) {
		fix_now = false;
		LOG("gps: fix lost\n");
	}
	int64_t utc_us;
	if (rtc_write_pending && timekeep_utc_us(&clock_copy, now, &utc_us) && utc_us % 1000000 < RTC_WRITE_WINDOW_US) {
		rtc_write_pending = false;
		// Outside LOG: LOG skips its arguments while the menu is open.
		bool written = rtc_write(utc_us / 1000000);
		LOG(written ? "rtc: time written\n" : "rtc: write failed\n");
	}
}

bool net_link_up(void) {
	return fix_now;
}

void net_gps_manual_set(int64_t utc_s, uint32_t utc_us, uint64_t mono_us) {
	record(SOURCE_MANUAL, utc_s, utc_us, mono_us);
}

// Local time of `utc_s`: only the time on the same day as `today_utc_s`, else
// the date and the time to the minute.
static void format_when(char *text, size_t size, int64_t utc_s, int64_t today_utc_s, const char *tz_rule) {
	struct tm t, today;
	timekeep_local(utc_s, tz_rule, &t);
	timekeep_local(today_utc_s, tz_rule, &today);
	if (t.tm_year == today.tm_year && t.tm_yday == today.tm_yday) {
		snprintf(text, size, "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
	} else {
		snprintf(text, size, "%04d-%02d-%02d %02d:%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min);
	}
}

void net_gps_label(char *text, size_t size, int64_t utc_s, const char *tz_rule) {
	uint64_t last_sentence = gps_last_sentence_us();
	bool gps_heard = last_sentence && time_us_64() - last_sentence < FIX_TIMEOUT_US;
	if (utc_s < 0 || source == SOURCE_NONE) {
		snprintf(text, size, "%s", gps_heard ? "WAITING FOR GPS FIX" : "NOT SYNCHRONIZED");
	} else if (source == SOURCE_GPS && fix_now) {
		if (have_pos) {
			snprintf(text, size, "GPS  %.4f%c %.4f%c", fabs(last_lat), last_lat < 0 ? 'S' : 'N', fabs(last_lon), last_lon < 0 ? 'W' : 'E');
		} else {
			snprintf(text, size, "GPS");
		}
	} else if (had_fix) {
		char when[48];
		format_when(when, sizeof when, last_fix_utc_s, utc_s, tz_rule);
		if (source == SOURCE_GPS) {
			snprintf(text, size, "GPS LOST  LAST FIX %s", when);
		} else {
			snprintf(text, size, "%s  LAST GPS FIX %s", source_names[source], when);
		}
	} else {
		snprintf(text, size, "%s  %s", source_names[source], gps_heard ? "NO GPS FIX" : "NO GPS");
	}
}
