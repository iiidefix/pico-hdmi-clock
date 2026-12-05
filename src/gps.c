#include "gps.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hardware/irq.h"
#include "hardware/uart.h"
#include "pico/stdlib.h"

#include "timekeep.h"

#define GPS_UART uart0
#define GPS_TX_PIN 0
#define GPS_RX_PIN 1
#define LINE_MAX 96
#define RESEND_US 5000000

// The interrupt handler fills `line` and hands a complete sentence to the main
// loop through `done`. One sentence a second leaves plenty of time.
static char line[LINE_MAX];
static size_t line_len;
static uint64_t line_start_us;
static char done[LINE_MAX];
static volatile uint64_t done_start_us;
static volatile bool done_ready;
static volatile uint64_t last_sentence_us;
static uint64_t last_config_us;

static void on_uart_rx(void) {
	while (uart_is_readable(GPS_UART)) {
		char c = uart_getc(GPS_UART);
		if (c == '$') {
			// The FIFO is off, so this runs one character time after the "$" arrived.
			line_start_us = time_us_64();
			line_len = 0;
		}
		if (line_len < LINE_MAX - 1) {
			line[line_len++] = c;
		}
		if (c == '\n' && line_len > 1 && line[0] == '$') {
			last_sentence_us = time_us_64();
			if (!done_ready) {
				memcpy(done, line, line_len);
				done[line_len] = 0;
				done_start_us = line_start_us;
				// The copy must be complete before the flag says so.
				__compiler_memory_barrier();
				done_ready = true;
			}
			line_len = 0;
		}
	}
}

// Sends a command with its checksum: "$" body "*" checksum CR LF.
static void send_command(const char *body) {
	uint8_t sum = 0;
	for (const char *p = body; *p; p++) {
		sum ^= (uint8_t)*p;
	}
	char text[LINE_MAX];
	snprintf(text, sizeof text, "$%s*%02X\r\n", body, sum);
	uart_puts(GPS_UART, text);
	last_config_us = time_us_64();
}

static void request_rmc_only(void) {
	// Output only RMC, once per fix. The RMC sentence is then the first of the
	// second, so its start has a steady delay after the second begins.
	send_command("PMTK314,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0");
}

void gps_init(void) {
	uart_init(GPS_UART, 9600);
	gpio_set_function(GPS_TX_PIN, GPIO_FUNC_UART);
	gpio_set_function(GPS_RX_PIN, GPIO_FUNC_UART);
	uart_set_fifo_enabled(GPS_UART, false);
	irq_set_exclusive_handler(UART0_IRQ, on_uart_rx);
	irq_set_enabled(UART0_IRQ, true);
	uart_set_irq_enables(GPS_UART, true, false);
	request_rmc_only();
}

static bool checksum_ok(const char *s) {
	const char *star = strchr(s, '*');
	if (!star || star - s < 2) {
		return false;
	}
	uint8_t sum = 0;
	for (const char *p = s + 1; p < star; p++) {
		sum ^= (uint8_t)*p;
	}
	return (uint8_t)strtoul(star + 1, NULL, 16) == sum;
}

// Splits the sentence at commas, in place. Empty fields stay as empty strings.
static int split(char *s, char **fields, int max) {
	int n = 0;
	fields[n++] = s;
	for (char *p = s; *p && n < max; p++) {
		if (*p == ',' || *p == '*') {
			*p = 0;
			fields[n++] = p + 1;
		}
	}
	return n;
}

// Converts an NMEA angle (dddmm.mmmm) and its hemisphere letter to degrees.
static double nmea_degrees(const char *value, char hemisphere) {
	double v = atof(value);
	int deg = (int)(v / 100);
	double d = deg + (v - deg * 100) / 60;
	return hemisphere == 'S' || hemisphere == 'W' ? -d : d;
}

// $--RMC,hhmmss.sss,A,lat,N,lon,E,speed,course,ddmmyy,...
static bool parse_rmc(char *s, gps_rmc_t *rmc) {
	char *f[14];
	int n = split(s, f, 14);
	if (n < 10 || strlen(f[1]) < 6 || strlen(f[9]) != 6) {
		return false;
	}
	const char *t = f[1], *d = f[9];
	char text[24];
	snprintf(text, sizeof text, "20%.2s-%.2s-%.2s %.2s:%.2s:%.2s", d + 4, d + 2, d, t, t + 2, t + 4);
	// A leap second shows as second 60. Skip it; the next sentence brings the
	// clock in line.
	if (!timekeep_parse_utc(text, &rmc->utc_s)) {
		return false;
	}
	rmc->utc_ms = t[6] == '.' ? (uint32_t)(atof(t + 6) * 1000 + 0.5) : 0;
	rmc->valid = f[2][0] == 'A';
	rmc->has_pos = f[3][0] && f[4][0] && f[5][0] && f[6][0];
	if (rmc->has_pos) {
		rmc->lat = nmea_degrees(f[3], f[4][0]);
		rmc->lon = nmea_degrees(f[5], f[6][0]);
	}
	return true;
}

bool gps_poll(gps_rmc_t *rmc) {
	if (!done_ready) {
		return false;
	}
	// Read the sentence only after the flag, and free it only after the copy.
	__compiler_memory_barrier();
	char s[LINE_MAX];
	strcpy(s, done);
	rmc->start_us = done_start_us;
	__compiler_memory_barrier();
	done_ready = false;

	if (!checksum_ok(s)) {
		return false;
	}
	if (strncmp(s + 3, "RMC,", 4) != 0) {
		// Another sentence: the GPS lost the setting, for example after a power
		// cycle without its coin cell. Ask again, at most every few seconds.
		if (time_us_64() - last_config_us > RESEND_US) {
			request_rmc_only();
		}
		return false;
	}
	return parse_rmc(s, rmc);
}

uint64_t gps_last_sentence_us(void) {
	return last_sentence_us;
}
