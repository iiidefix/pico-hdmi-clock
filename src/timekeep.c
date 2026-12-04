#include "timekeep.h"

#include <stdlib.h>
#include <string.h>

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

// Reads `count` digits at `p` into `*value`. Returns false if one is not a digit.
static bool read_digits(const char *p, int count, int *value) {
	*value = 0;
	for (int i = 0; i < count; i++) {
		if (p[i] < '0' || p[i] > '9') {
			return false;
		}
		*value = *value * 10 + (p[i] - '0');
	}
	return true;
}

// Sets TZ to the rule, only if it changes. newlib's setenv() never frees the old
// value, so switching back and forth would leak memory each time.
static void use_rule(const char *tz_rule) {
	const char *now = getenv("TZ");
	if (!now || strcmp(now, tz_rule) != 0) {
		setenv("TZ", tz_rule, 1);
		tzset();
	}
}

// Reads "YYYY-MM-DD HH:MM:SS" (a "T" may replace the space) into t, with ranges
// checked. It does not check that the day exists in the month.
static bool parse_fields(const char *text, struct tm *t) {
	int year, month, day, hour, minute, second;
	if (strlen(text) != 19 || text[4] != '-' || text[7] != '-' || (text[10] != ' ' && text[10] != 'T') || text[13] != ':' || text[16] != ':') {
		return false;
	}
	if (!read_digits(text, 4, &year) || !read_digits(text + 5, 2, &month) || !read_digits(text + 8, 2, &day) ||
		!read_digits(text + 11, 2, &hour) || !read_digits(text + 14, 2, &minute) || !read_digits(text + 17, 2, &second)) {
		return false;
	}
	// A 32-bit time_t ends in 2038.
	int last_year = sizeof(time_t) > 4 ? 2099 : 2037;
	if (year < 2000 || year > last_year || month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || minute > 59 || second > 59) {
		return false;
	}
	*t = (struct tm){
		.tm_year = year - 1900, .tm_mon = month - 1, .tm_mday = day,
		.tm_hour = hour, .tm_min = minute, .tm_sec = second, .tm_isdst = -1,
	};
	return true;
}

bool timekeep_parse_local(const char *text, const char *tz_rule, int64_t *utc_s) {
	struct tm t;
	if (!parse_fields(text, &t)) {
		return false;
	}
	int month = t.tm_mon;
	int day = t.tm_mday;
	use_rule(tz_rule);
	time_t result = mktime(&t);
	// mktime moves a day that does not exist (30 February) to the next month.
	if (result == (time_t)-1 || t.tm_mon != month || t.tm_mday != day) {
		return false;
	}
	*utc_s = (int64_t)result;
	return true;
}

bool timekeep_parse_utc(const char *text, int64_t *utc_s) {
	struct tm t;
	if (!parse_fields(text, &t)) {
		return false;
	}
	int64_t year = t.tm_year + 1900;
	int month = t.tm_mon + 1;
	int64_t days = days_from_civil(year, month, t.tm_mday);
	// A day past the end of the month (30 February) does not exist.
	if (days >= days_from_civil(month == 12 ? year + 1 : year, month == 12 ? 1 : month + 1, 1)) {
		return false;
	}
	*utc_s = days * 86400 + t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
	return true;
}

void timekeep_local(int64_t utc_s, const char *tz_rule, struct tm *local) {
	use_rule(tz_rule);
	time_t t = (time_t)utc_s;
	localtime_r(&t, local);
}
