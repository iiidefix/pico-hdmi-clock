#ifndef TIMEKEEP_H
#define TIMEKEEP_H

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

// This module makes no SDK calls, so the host tests can run it.

typedef enum {
	STATUS_NOT_SYNCED,
	STATUS_NORMAL,
	STATUS_STALE,
} timekeep_status_t;

// The last NTP sync. Time between syncs counts from the monotonic timer.
typedef struct {
	bool synced;
	int64_t utc_us_at_sync;
	uint64_t mono_us_at_sync;
} timekeep_t;

// Stores a sync result. `mono_us` is the monotonic timer at that moment.
void timekeep_record_sync(timekeep_t *tk, uint32_t utc_s, uint32_t utc_us, uint64_t mono_us);

// Gives the UTC time in microseconds. Returns false before the first sync.
bool timekeep_utc_us(const timekeep_t *tk, uint64_t mono_now_us, int64_t *utc_us);

// Not synchronized: no sync yet, or the last sync is older than `max_age_s`.
// Stale: the link is down, or the last sync is older than `resync_s` + 60 s.
// Normal: otherwise.
timekeep_status_t timekeep_status(const timekeep_t *tk, uint64_t mono_now_us, bool link_up, uint32_t resync_s, uint32_t max_age_s);

// Converts UTC seconds to local time with a POSIX time zone rule.
void timekeep_local(int64_t utc_s, const char *tz_rule, struct tm *local);

// Gives the local offset from UTC in minutes at that moment, with daylight-saving
// time included. For example 60 for CET and 120 for CEST.
int timekeep_utc_offset_min(int64_t utc_s, const char *tz_rule);

// Reads a local date and time as "YYYY-MM-DD HH:MM:SS" (ISO 8601, a "T" may replace
// the space) in the time zone of the rule, and gives the UTC seconds. Returns false
// if the text has another format or the date does not exist.
bool timekeep_parse_local(const char *text, const char *tz_rule, int64_t *utc_s);

// Reads a UTC date and time in the same format as timekeep_parse_local(). It
// leaves TZ alone.
bool timekeep_parse_utc(const char *text, int64_t *utc_s);

#endif
