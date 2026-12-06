#ifndef CONFIG_H
#define CONFIG_H

#include <stdbool.h>
#include <stdint.h>

// Settings that the user can change over the USB serial menu. They live in the
// second to last flash sector and survive power cycles and firmware updates. Without
// saved settings, the build-time values are the defaults.
typedef struct {
	uint32_t magic;
	char ssid[33];
	char password[64];
	char ntp_server[64];
	char tz_rule[48]; // a zone name from zones.c, or a custom POSIX rule
	// Here, not at the end: these bytes were padding, so older saved settings
	// stay valid and read 0.
	uint8_t bg_colour; // an index into the background colours; 0: black
	uint8_t face_style; // a draw_face_style_t value; 0: classic
	uint32_t resync_interval_s;
	uint32_t max_sync_age_s;
	bool blink_led; // flash the board LED at the start of each second
	uint8_t clock_layout; // a draw_layout_t value: digital, face, face-digits, face-mirrored or face-digits-mirrored
	uint8_t rotation; // quarter turns clockwise, 0 to 3
	char config_secret[25]; // empty: the UDP configuration port stays closed
	char title[33]; // shown above the time; empty: no title
	bool pixel_shift; // move the picture a few pixels each minute, against burn-in
	char hostname[33]; // empty: the default name
	bool dhcp; // false: the fixed addresses below
	char ip[19]; // IPv4 address and prefix length (CIDR), for example 192.168.1.20/24
	char gateway[16];
	char dns[16]; // empty: no DNS server
	bool hpd; // switch the video off while HPD says no display is connected
	uint8_t screen_flash; // an index into the screen flash intervals; 0: off
	uint8_t digit_style; // a draw_digit_style_t value; 0: square segments
	uint8_t text_font; // a draw_text_font_t value; 0: the 5x7 pixel font
	uint8_t fg_colour; // an index into the foreground colours; 0: grey
	uint32_t crc;
} config_t;

// The screen flash intervals: off, then 1, 5, 10, 15, 30 and 60 minutes.
#define SCREEN_FLASH_COUNT 7

// The foreground colours: grey, red, green, blue, yellow, cyan, magenta and
// black. The background colours: black, then the same without black.
#define FG_COLOUR_COUNT 8
#define BG_COLOUR_COUNT 8

// The settings in use. config_load() fills them.
extern config_t config;

// Loads the saved settings, or the build-time defaults if none are valid.
void config_load(void);

// Returns an error text if the settings can't work together, or NULL.
const char *config_check(const config_t *c);

// Writes the settings to flash. Returns false if the write fails.
bool config_save(const config_t *c);

#endif
