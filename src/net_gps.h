#ifndef NET_GPS_H
#define NET_GPS_H

#include <stddef.h>
#include <stdint.h>

// Extra functions of the GPS and RTC time source (net_gps.c). It also provides
// the functions in net.h.

// Records a time set by hand (menu or time command) and writes it to the RTC.
void net_gps_manual_set(int64_t utc_s, uint32_t utc_us, uint64_t mono_us);

// Writes the status label: the time source and the last GPS fix, in local time.
// `utc_s` is the clock now, or negative before any time is known.
void net_gps_label(char *text, size_t size, int64_t utc_s, const char *tz_rule);

#endif
