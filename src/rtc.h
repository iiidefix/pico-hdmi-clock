#ifndef RTC_H
#define RTC_H

#include <stdbool.h>
#include <stdint.h>

// PCF8523 real-time clock on the Adalogger FeatherWing, on I2C1 (GPIO2 SDA,
// GPIO3 SCL). The bus is shared with the HDMI DDC lines of the FPC adapter.

// Sets up the I2C bus. Returns false if no RTC answers.
bool rtc_init(void);

// Waits for the next RTC second to start (at most 1.1 s) and gives that second as
// UTC seconds, plus the monotonic timer at that moment. Returns false if the RTC
// is missing or has lost its time (no battery).
bool rtc_read(int64_t *utc_s, uint64_t *mono_us);

// Sets the RTC to these UTC seconds and turns on the battery switch-over.
bool rtc_write(int64_t utc_s);

#endif
