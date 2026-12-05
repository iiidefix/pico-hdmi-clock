#include "rtc.h"

#include <stdio.h>
#include <time.h>

#include "hardware/i2c.h"
#include "pico/stdlib.h"

#include "timekeep.h"

#define RTC_I2C i2c1
#define RTC_SDA_PIN 2
#define RTC_SCL_PIN 3
#define RTC_ADDR 0x68
#define TIMEOUT_US 10000

#define REG_CONTROL_3 0x02
#define REG_SECONDS 0x03
#define SECONDS_OS 0x80 // Oscillator stopped: the time is not valid.

static bool present;

static int from_bcd(uint8_t v) {
	return (v >> 4) * 10 + (v & 0x0f);
}

static uint8_t to_bcd(int v) {
	return (uint8_t)((v / 10) << 4 | (v % 10));
}

// Reads the seconds to years registers (7 bytes).
static bool read_time_regs(uint8_t *r) {
	uint8_t reg = REG_SECONDS;
	if (i2c_write_timeout_us(RTC_I2C, RTC_ADDR, &reg, 1, true, TIMEOUT_US) != 1) {
		return false;
	}
	return i2c_read_timeout_us(RTC_I2C, RTC_ADDR, r, 7, false, TIMEOUT_US) == 7;
}

bool rtc_init(void) {
	i2c_init(RTC_I2C, 100000);
	gpio_set_function(RTC_SDA_PIN, GPIO_FUNC_I2C);
	gpio_set_function(RTC_SCL_PIN, GPIO_FUNC_I2C);
	gpio_pull_up(RTC_SDA_PIN);
	gpio_pull_up(RTC_SCL_PIN);
	uint8_t r[7];
	present = read_time_regs(r);
	return present;
}

bool rtc_read(int64_t *utc_s, uint64_t *mono_us) {
	uint8_t first[7], r[7];
	if (!present || !read_time_regs(first) || (first[0] & SECONDS_OS)) {
		return false;
	}
	// The registers hold whole seconds only. Wait for the next second to start, so
	// the time is exact to a few milliseconds.
	uint64_t deadline = time_us_64() + 1100000;
	do {
		sleep_ms(2);
		if (!read_time_regs(r)) {
			return false;
		}
	} while (r[0] == first[0] && time_us_64() < deadline);
	*mono_us = time_us_64();
	char text[24];
	snprintf(text, sizeof text, "20%02d-%02d-%02d %02d:%02d:%02d", from_bcd(r[6]), from_bcd(r[5] & 0x1f), from_bcd(r[3] & 0x3f),
		from_bcd(r[2] & 0x3f), from_bcd(r[1] & 0x7f), from_bcd(r[0] & 0x7f));
	return timekeep_parse_utc(text, utc_s);
}

bool rtc_write(int64_t utc_s) {
	if (!present) {
		return false;
	}
	time_t t = (time_t)utc_s;
	struct tm tm;
	gmtime_r(&t, &tm);
	uint8_t time_regs[8] = {
		REG_SECONDS, to_bcd(tm.tm_sec), to_bcd(tm.tm_min), to_bcd(tm.tm_hour),
		to_bcd(tm.tm_mday), (uint8_t)tm.tm_wday, to_bcd(tm.tm_mon + 1), to_bcd(tm.tm_year % 100),
	};
	// 0x00 in Control_3: switch to the battery when the supply drops. The power-on
	// default has the switch-over turned off.
	uint8_t control[2] = {REG_CONTROL_3, 0x00};
	return i2c_write_timeout_us(RTC_I2C, RTC_ADDR, time_regs, sizeof time_regs, false, TIMEOUT_US) == sizeof time_regs &&
		i2c_write_timeout_us(RTC_I2C, RTC_ADDR, control, sizeof control, false, TIMEOUT_US) == sizeof control;
}
