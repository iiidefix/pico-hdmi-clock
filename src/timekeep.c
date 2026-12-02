#include "timekeep.h"

#include <stdlib.h>

void timekeep_record_sync(timekeep_t *tk, uint32_t utc_s, uint32_t utc_us, uint64_t mono_us) {
	tk->synced = true;
	tk->utc_us_at_sync = (int64_t)utc_s * 1000000 + utc_us;
	tk->mono_us_at_sync = mono_us;
}

bool timekeep_utc_us(const timekeep_t *tk, uint64_t mono_now_us, int64_t *utc_us) {
	if (!tk->synced) {
		return false;
	}
	*utc_us = tk->utc_us_at_sync + (int64_t)(mono_now_us - tk->mono_us_at_sync);
	return true;
}

timekeep_status_t timekeep_status(const timekeep_t *tk, uint64_t mono_now_us, bool link_up, uint32_t resync_s, uint32_t max_age_s) {
	if (!tk->synced) {
		return STATUS_NOT_SYNCED;
	}
	uint64_t age_s = (mono_now_us - tk->mono_us_at_sync) / 1000000;
	if (age_s > max_age_s) {
		return STATUS_NOT_SYNCED;
	}
	if (!link_up || age_s > (uint64_t)resync_s + 60) {
		return STATUS_STALE;
	}
	return STATUS_NORMAL;
}

// Days from 1970-01-01 to a date in the proleptic Gregorian calendar.
static int64_t days_from_civil(int64_t y, int m, int d) {
	y -= m <= 2;
	int64_t era = (y >= 0 ? y : y - 399) / 400;
	int64_t yoe = y - era * 400;
	int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

int timekeep_utc_offset_min(int64_t utc_s, const char *tz_rule) {
	struct tm t;
	timekeep_local(utc_s, tz_rule, &t);
	// Read the local clock reading as if it were UTC, and compare.
	int64_t local_s = days_from_civil(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday) * 86400 + t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
	return (int)((local_s - utc_s) / 60);
}

void timekeep_local(int64_t utc_s, const char *tz_rule, struct tm *local) {
	setenv("TZ", tz_rule, 1);
	tzset();
	time_t t = (time_t)utc_s;
	localtime_r(&t, local);
}
