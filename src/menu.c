#include "menu.h"

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "draw.h"
#include "hardware/watchdog.h"
#include "net.h"
#include "pico/bootrom.h"
#include "pico/stdlib.h"
#include "timekeep.h"
#include "zones.h"

typedef struct {
	const char *label;
	bool is_number;
	size_t offset; // of the value inside config_t
	size_t size; // text: buffer size with the end mark
	uint32_t min; // text: shortest length, number: smallest value
	uint32_t max; // number: largest value
	bool optional; // text: may be empty
	bool secret; // text: shown as stars in the list
	bool no_space; // text: must not contain spaces
	const char *unit;
	bool is_switch; // on or off; Enter toggles it
	const char *const *choices; // one of these, stored as a uint8_t index; Enter picks the next
	uint8_t choice_count;
	const char *key; // the name in remote configuration
	const char *(*check)(const char *text); // text: returns an error text or NULL; not called for empty text
	uint8_t address; // 1 + a net_address_t: DHCP sets it, and it is read only while DHCP is on; 0: none
} field_t;

static const char *const layout_names[LAYOUT_COUNT] = {"digital", "face", "face-digits", "face-mirrored", "face-digits-mirrored"};
static const char *const screen_flash_names[SCREEN_FLASH_COUNT] = {"off", "1 minute", "5 minutes", "10 minutes", "15 minutes", "30 minutes", "60 minutes"};
static const char *const digit_style_names[DIGIT_STYLE_COUNT] = {"square", "soft", "pointed", "rounded"};
static const char *const text_font_names[TEXT_FONT_COUNT] = {"pixel", "dots", "smooth", "italic"};
static const char *const fg_colour_names[FG_COLOUR_COUNT] = {"grey", "red", "green", "blue", "yellow", "cyan", "magenta", "black"};
static const char *const bg_colour_names[BG_COLOUR_COUNT] = {"black", "grey", "red", "green", "blue", "yellow", "cyan", "magenta"};
static const char *const face_style_names[FACE_STYLE_COUNT] = {"classic", "numbers", "station", "minimal"};
static const char *const rotation_names[] = {"0 degrees", "90 degrees clockwise", "180 degrees", "270 degrees clockwise"};

#if !TIME_FROM_GPS
// Checks a dotted IPv4 address, for example 192.168.1.20.
static const char *check_ip(const char *text) {
	for (int part = 0; part < 4; part++) {
		int digits = 0;
		int value = 0;
		while (isdigit((unsigned char)*text) && digits < 3) {
			value = value * 10 + (*text++ - '0');
			digits++;
		}
		if (digits == 0 || value > 255 || *text != (part < 3 ? '.' : 0)) {
			return "Use an address like 192.168.1.20.";
		}
		text++;
	}
	return NULL;
}

// Checks an IPv4 address with a prefix length (CIDR), for example 192.168.1.20/24.
static const char *check_cidr(const char *text) {
	const char *err = "Use an address and a prefix length, like 192.168.1.20/24.";
	const char *slash = strchr(text, '/');
	if (!slash || (size_t)(slash - text) >= 16 || !isdigit((unsigned char)slash[1])) {
		return err;
	}
	char *end;
	unsigned long prefix = strtoul(slash + 1, &end, 10);
	if (*end || prefix < 1 || prefix > 32) {
		return err;
	}
	char addr[16];
	memcpy(addr, text, (size_t)(slash - text));
	addr[slash - text] = 0;
	return check_ip(addr) ? err : NULL;
}

// Checks a host name: letters, digits and hyphens, not at the start or end.
static const char *check_hostname(const char *text) {
	size_t len = strlen(text);
	for (size_t i = 0; i < len; i++) {
		if (!isalnum((unsigned char)text[i]) && text[i] != '-') {
			return "Use letters, digits and hyphens only.";
		}
	}
	if (text[0] == '-' || text[len - 1] == '-') {
		return "The name must not start or end with a hyphen.";
	}
	return NULL;
}

#define IP_FIELD(label, member, key_name, which, checker) \
	{label, .offset = offsetof(config_t, member), .size = sizeof((config_t *)0)->member, .optional = true, .no_space = true, .unit = "", .check = checker, .key = key_name, .address = 1 + (which)}
#endif

static const field_t fields[] = {
#if !TIME_FROM_GPS
	// Only boards with Wi-Fi.
	{"Wi-Fi SSID", .offset = offsetof(config_t, ssid), .size = sizeof((config_t *)0)->ssid, .min = 1, .optional = true, .unit = "", .key = "ssid"},
	{"Wi-Fi password", .offset = offsetof(config_t, password), .size = sizeof((config_t *)0)->password, .min = 8, .optional = true, .secret = true, .unit = "", .key = "password"},
	{"Hostname", .offset = offsetof(config_t, hostname), .size = sizeof((config_t *)0)->hostname, .optional = true, .no_space = true, .unit = "", .check = check_hostname, .key = "hostname"},
	{"DHCP", .offset = offsetof(config_t, dhcp), .is_switch = true, .key = "dhcp"},
	IP_FIELD("IP address", ip, "ip", NET_IP, check_cidr),
	IP_FIELD("Gateway", gateway, "gateway", NET_GATEWAY, check_ip),
	IP_FIELD("DNS server", dns, "dns", NET_DNS, check_ip),
	{"NTP server", .offset = offsetof(config_t, ntp_server), .size = sizeof((config_t *)0)->ntp_server, .min = 1, .no_space = true, .unit = "", .key = "ntp_server"},
	{"Config secret", .offset = offsetof(config_t, config_secret), .size = sizeof((config_t *)0)->config_secret, .min = 8, .optional = true, .secret = true, .unit = "", .key = "config_secret"},
#endif
	{"Time zone", .offset = offsetof(config_t, tz_rule), .size = sizeof((config_t *)0)->tz_rule, .min = 1, .no_space = true, .unit = "", .key = "tz"},
	{"Re-sync interval", .is_number = true, .offset = offsetof(config_t, resync_interval_s), .min = 15, .max = 86400, .unit = " s", .key = "resync_interval"},
#if !TIME_FROM_GPS
	// Only the Wi-Fi status label uses it.
	{"Maximum sync age", .is_number = true, .offset = offsetof(config_t, max_sync_age_s), .min = 75, .max = 2592000, .unit = " s", .key = "max_sync_age"},
#endif
	{"Blink LED", .offset = offsetof(config_t, blink_led), .is_switch = true, .key = "blink_led"},
	{"Clock layout", .offset = offsetof(config_t, clock_layout), .choices = layout_names, .choice_count = LAYOUT_COUNT, .key = "layout"},
	{"Face style", .offset = offsetof(config_t, face_style), .choices = face_style_names, .choice_count = FACE_STYLE_COUNT, .key = "face_style"},
	{"Digit style", .offset = offsetof(config_t, digit_style), .choices = digit_style_names, .choice_count = DIGIT_STYLE_COUNT, .key = "digit_style"},
	{"Text font", .offset = offsetof(config_t, text_font), .choices = text_font_names, .choice_count = TEXT_FONT_COUNT, .key = "text_font"},
	{"Colour", .offset = offsetof(config_t, fg_colour), .choices = fg_colour_names, .choice_count = FG_COLOUR_COUNT, .key = "colour"},
	{"Background", .offset = offsetof(config_t, bg_colour), .choices = bg_colour_names, .choice_count = BG_COLOUR_COUNT, .key = "background"},
	{"Rotation", .offset = offsetof(config_t, rotation), .choices = rotation_names, .choice_count = 4, .key = "rotation"},
	{"Pixel shift", .offset = offsetof(config_t, pixel_shift), .is_switch = true, .key = "pixel_shift"},
	{"Screen flash", .offset = offsetof(config_t, screen_flash), .choices = screen_flash_names, .choice_count = SCREEN_FLASH_COUNT, .key = "screen_flash"},
	{"Display detect", .offset = offsetof(config_t, hpd), .is_switch = true, .key = "hpd"},
	{"Title", .offset = offsetof(config_t, title), .size = sizeof((config_t *)0)->title, .min = 1, .optional = true, .unit = "", .key = "title"},
};

#define ZONE_ROWS 14
#define FIELD_COUNT (sizeof fields / sizeof fields[0])
#define ITEM_SET_TIME FIELD_COUNT
#define ITEM_SAVE (FIELD_COUNT + 1)
#define ITEM_QUIT (FIELD_COUNT + 2)
#define ITEM_FLASH (FIELD_COUNT + 3)
#define ITEM_COUNT (FIELD_COUNT + 4)
#define TIME_TEXT_LEN 19 // YYYY-MM-DD HH:MM:SS
#define MSG_CHANGED "Changed. Choose \"Save and reboot\" to keep it."
#define MSG_NOT_SAVED "Menu closed. Nothing saved."

typedef enum {
	KEY_UP = 256,
	KEY_DOWN,
	KEY_ESC,
} special_key_t;

typedef enum {
	MODE_CLOSED,
	MODE_LIST,
	MODE_EDIT,
	MODE_ZONE,
} menu_mode_t;

#define ESC_WAIT_US 50000

static menu_mode_t mode = MODE_CLOSED;
static config_t draft;
static size_t selected;
// Row 0 of the zone picker is the custom rule, row i + 1 is zones[i].
static size_t zone_row;
static char edit[64];
static size_t edit_len;
static const char *message = "";
// 0: no escape sequence, 1: got ESC, 2: got ESC [
static int escape_state;
static absolute_time_t escape_time;
static menu_get_time_t get_time;
static menu_set_time_t set_time;

void menu_init(menu_get_time_t get, menu_set_time_t set) {
	get_time = get;
	set_time = set;
}

// Writes the current local time as ISO 8601 text. Returns false if the clock is not set.
static bool current_time_text(char *out, size_t size) {
	int64_t utc_s = get_time();
	if (utc_s < 0) {
		return false;
	}
	struct tm t;
	timekeep_local(utc_s, zone_rule(config.tz_rule), &t);
	snprintf(out, size, "%04d-%02d-%02d %02d:%02d:%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
	return true;
}

// True if the menu item is the time zone, which has its own picker.
static bool is_zone_item(size_t item) {
	return item < FIELD_COUNT && fields[item].offset == offsetof(config_t, tz_rule);
}

static void *value_of(config_t *c, const field_t *f) {
	return (char *)c + f->offset;
}

// True for an address that DHCP sets, while DHCP is on in c. The field then
// shows the address in use and is read only.
static bool from_dhcp(const config_t *c, const field_t *f) {
	return f->address && c->dhcp;
}

// The text of a field's value, or the address in use for a field from DHCP.
static const char *text_of(const config_t *c, const field_t *f) {
#if !TIME_FROM_GPS
	if (from_dhcp(c, f)) {
		static char live[sizeof((config_t *)0)->ip];
		net_address_text(f->address - 1, live, sizeof live);
		return live;
	}
#endif
	return (const char *)c + f->offset;
}

// Turning DHCP off starts the fixed addresses from the ones in use.
static void copy_addresses(config_t *c) {
	for (size_t i = 0; i < FIELD_COUNT; i++) {
		if (from_dhcp(c, &fields[i])) {
			snprintf((char *)c + fields[i].offset, fields[i].size, "%s", text_of(c, &fields[i]));
		}
	}
}

static void print_value(const field_t *f) {
	if (f->is_switch) {
		printf("%s", *(bool *)value_of(&draft, f) ? "on" : "off");
		return;
	}
	if (f->choices) {
		uint8_t i = *(uint8_t *)value_of(&draft, f);
		printf("%s", i < f->choice_count ? f->choices[i] : f->choices[0]);
		return;
	}
	if (f->is_number) {
		printf("%lu%s", (unsigned long)*(uint32_t *)value_of(&draft, f), f->unit);
		return;
	}
	const char *text = text_of(&draft, f);
	if (!text[0]) {
		printf(from_dhcp(&draft, f) ? "(none yet)" : "(not set)");
	} else if (f->secret) {
		for (size_t i = 0; text[i]; i++) {
			putchar('*');
		}
	} else {
		printf("%s", text);
	}
}

static void render_zones(void) {
	printf("\x1b[2J\x1b[H");
	printf("Pico HDMI clock - choose a time zone\r\n");
	printf("====================================\r\n\r\n");
	size_t first = zone_row < ZONE_ROWS / 2 ? 0 : zone_row - ZONE_ROWS / 2;
	if (first + ZONE_ROWS > zone_count + 1) {
		first = zone_count + 1 > ZONE_ROWS ? zone_count + 1 - ZONE_ROWS : 0;
	}
	for (size_t row = first; row < first + ZONE_ROWS && row <= zone_count; row++) {
		bool on = row == zone_row;
		printf(on ? "\x1b[7m> " : "  ");
		if (row == 0) {
			printf("Custom POSIX rule...");
		} else {
			printf("%-32s%s", zones[row - 1].name, zones[row - 1].rule);
		}
		printf("\x1b[0m\r\n");
	}
	printf("\r\nUp/Down: move   Enter: choose   Esc: cancel\r\n");
}

static void render(void) {
	if (mode == MODE_ZONE) {
		render_zones();
		return;
	}
	printf("\x1b[2J\x1b[H");
	printf("Pico HDMI clock - configuration\r\n");
	printf("===============================\r\n\r\n");
	for (size_t i = 0; i < ITEM_COUNT; i++) {
		bool on = i == selected;
		printf(on ? "\x1b[7m> " : "  ");
		if (i < FIELD_COUNT) {
			printf("%-18s", fields[i].label);
			if (on && mode == MODE_EDIT) {
				printf("%.*s_", (int)edit_len, edit);
			} else {
				print_value(&fields[i]);
			}
		} else if (i == ITEM_SET_TIME) {
			printf("%-18s", "Date and time");
			char text[24];
			if (on && mode == MODE_EDIT) {
				printf("%.*s_", (int)edit_len, edit);
			} else {
				printf("%s", current_time_text(text, sizeof text) ? text : "(not set)");
			}
		} else {
			printf(i == ITEM_SAVE ? "Save and reboot" : i == ITEM_QUIT ? "Quit without saving" : "Enter flash mode (BOOTSEL)");
		}
		printf("\x1b[0m\r\n");
	}
	printf("\r\n%s\r\n\r\n", message);
	if (mode == MODE_EDIT) {
		printf("Type the new value.  Enter: accept   Esc: cancel\r\n");
	} else {
		printf("Up/Down: move   Enter: edit or select   q: quit\r\n");
	}
}

static void close_menu(const char *text) {
	mode = MODE_CLOSED;
	printf("\x1b[2J\x1b[H%s\r\n", text);
}

static void start_edit(void) {
	if (selected == ITEM_SET_TIME) {
		// The current local time is the start. Without a time, a generic one.
		if (!current_time_text(edit, sizeof edit)) {
			strcpy(edit, "2026-01-01 00:00:00");
		}
		edit_len = strlen(edit);
		mode = MODE_EDIT;
#if TIME_FROM_GPS
		message = "Local time in the zone now in use. Applies at once; also set in the RTC.";
#else
		message = "Local time in the zone now in use. Applies at once; not saved.";
#endif
		return;
	}
	const field_t *f = &fields[selected];
	if (is_zone_item(selected)) {
		// A custom rule starts from the rule of the current zone.
		const char *rule = zone_rule(draft.tz_rule);
		edit_len = strlen(rule);
		memcpy(edit, rule, edit_len);
	} else if (f->is_number) {
		edit_len = (size_t)snprintf(edit, sizeof edit, "%lu", (unsigned long)*(uint32_t *)value_of(&draft, f));
	} else {
		edit_len = strlen(value_of(&draft, f));
		memcpy(edit, value_of(&draft, f), edit_len);
	}
	edit[edit_len] = 0;
	mode = MODE_EDIT;
	message = "";
}

// Checks a value for a setting and stores it in c. A switch takes on or off, a
// choice its name or the name's first word, for example 90 for "90 degrees
// clockwise". Returns an error text or NULL.
static const char *store_value(config_t *c, const field_t *f, const char *text) {
	size_t len = strlen(text);
	if (f->is_switch) {
		if (strcmp(text, "on") != 0 && strcmp(text, "off") != 0) {
			return "Use on or off.";
		}
		*(bool *)value_of(c, f) = strcmp(text, "on") == 0;
		return NULL;
	}
	if (f->choices) {
		for (uint8_t i = 0; i < f->choice_count; i++) {
			const char *name = f->choices[i];
			size_t word = strcspn(name, " ");
			if (strcmp(text, name) == 0 || (len == word && strncmp(text, name, word) == 0)) {
				*(uint8_t *)value_of(c, f) = i;
				return NULL;
			}
		}
		return "This choice does not exist.";
	}
	if (f->is_number) {
		char *end;
		unsigned long n = strtoul(text, &end, 10);
		if (len == 0 || *end || n < f->min || n > f->max) {
			return "The value is out of range.";
		}
		*(uint32_t *)value_of(c, f) = (uint32_t)n;
		return NULL;
	}
	if (len == 0 ? !f->optional : len < f->min) {
		return f->secret ? "The password needs 8 characters or more." : "The text is too short.";
	}
	if (len >= f->size) {
		return "The text is too long.";
	}
	if (f->no_space && strchr(text, ' ')) {
		return "The text must not contain spaces.";
	}
	// The menu takes only printable keys. Remote values could hold a tab, which
	// would break the settings list.
	for (const char *p = text; *p; p++) {
		if ((unsigned char)*p < 0x20 || *p == 0x7f) {
			return "The text must not contain control characters.";
		}
	}
	if (len > 0 && f->check) {
		const char *err = f->check(text);
		if (err) {
			return err;
		}
	}
	memcpy(value_of(c, f), text, len + 1);
	return NULL;
}

// Checks the typed value and stores it in the draft. Returns an error text or NULL.
static const char *accept_edit(void) {
	edit[edit_len] = 0;
	if (selected == ITEM_SET_TIME) {
		int64_t utc_s;
		if (!timekeep_parse_local(edit, zone_rule(config.tz_rule), &utc_s)) {
			return "Use YYYY-MM-DD HH:MM:SS, for example 2026-12-02 18:30:00.";
		}
		set_time(utc_s, 0, time_us_64());
		return NULL;
	}
	return store_value(&draft, &fields[selected], edit);
}

const char *menu_set_setting(config_t *c, const char *key, const char *value) {
	for (size_t i = 0; i < FIELD_COUNT; i++) {
		if (strcmp(fields[i].key, key) == 0) {
			return store_value(c, &fields[i], value);
		}
	}
	return "There is no such setting.";
}

size_t menu_list_settings(const config_t *c, char *out, size_t size) {
	size_t n = 0;
	for (size_t i = 0; i < FIELD_COUNT && n < size; i++) {
		const field_t *f = &fields[i];
		const void *v = (const char *)c + f->offset;
		n += snprintf(out + n, size - n, "%s\t%s\t", f->key, f->label);
		if (n >= size) {
			break;
		}
		if (f->is_switch) {
			n += snprintf(out + n, size - n, "switch\t%s\n", *(const bool *)v ? "on" : "off");
		} else if (f->choices) {
			n += snprintf(out + n, size - n, "choice:");
			for (uint8_t k = 0; k < f->choice_count && n < size; k++) {
				n += snprintf(out + n, size - n, "%s%s", k ? "," : "", f->choices[k]);
			}
			uint8_t k = *(const uint8_t *)v;
			if (n < size) {
				n += snprintf(out + n, size - n, "\t%s\n", f->choices[k < f->choice_count ? k : 0]);
			}
		} else if (f->is_number) {
			n += snprintf(out + n, size - n, "number:%s\t%lu\n", f->unit, (unsigned long)*(const uint32_t *)v);
		} else if (f->secret) {
			n += snprintf(out + n, size - n, "secret\t%s\n", *(const char *)v ? "(set)" : "");
		} else if (f->address) {
			n += snprintf(out + n, size - n, "address\t%s\n", text_of(c, f));
		} else {
			n += snprintf(out + n, size - n, "text\t%s\n", (const char *)v);
		}
	}
	return n < size ? n : size - 1;
}

static void save_and_reboot(void) {
	message = config_check(&draft);
	if (message) {
		render();
		return;
	}
	if (!config_save(&draft)) {
		message = "Writing to flash failed.";
		render();
		return;
	}
	close_menu("Saved. Rebooting...");
	sleep_ms(300);
	watchdog_reboot(0, 0, 10);
}

static void handle_list_key(int key) {
	switch (key) {
	case KEY_UP:
	case 'k':
		selected = (selected + ITEM_COUNT - 1) % ITEM_COUNT;
		message = "";
		break;
	case KEY_DOWN:
	case 'j':
		selected = (selected + 1) % ITEM_COUNT;
		message = "";
		break;
	case '\r':
	case '\n':
		if (selected == ITEM_SAVE) {
			save_and_reboot();
			return;
		}
		if (selected == ITEM_QUIT) {
			close_menu(MSG_NOT_SAVED);
			return;
		}
		if (selected == ITEM_FLASH) {
			close_menu("Flash mode (BOOTSEL). Nothing saved. Copy the .uf2 file to the RP2350 drive.");
			sleep_ms(300);
			reset_usb_boot(0, 0);
		}
		if (is_zone_item(selected)) {
			zone_row = 0;
			for (size_t i = 0; i < zone_count; i++) {
				if (strcmp(zones[i].name, draft.tz_rule) == 0) {
					zone_row = i + 1;
				}
			}
			mode = MODE_ZONE;
			message = "";
		} else if (selected < FIELD_COUNT && from_dhcp(&draft, &fields[selected])) {
			message = "Set by DHCP. Switch DHCP off to change it.";
		} else if (selected < FIELD_COUNT && fields[selected].is_switch) {
			bool *on = value_of(&draft, &fields[selected]);
			if (on == &draft.dhcp && *on) {
				copy_addresses(&draft);
			}
			*on = !*on;
		} else if (selected < FIELD_COUNT && fields[selected].choices) {
			uint8_t *i = value_of(&draft, &fields[selected]);
			*i = (uint8_t)((*i + 1) % fields[selected].choice_count);
		} else {
			start_edit();
		}
		break;
	case 'q':
	case KEY_ESC:
		close_menu(MSG_NOT_SAVED);
		return;
	}
	render();
}

static void handle_edit_key(int key) {
	bool is_time = selected == ITEM_SET_TIME;
	const field_t *f = &fields[is_time ? 0 : selected]; // Unused for the time.
	size_t max_len = is_time ? TIME_TEXT_LEN : f->is_number ? 9 : f->size - 1;
	if (key == KEY_ESC) {
		mode = MODE_LIST;
		message = "Cancelled.";
	} else if (key == '\r' || key == '\n') {
		message = accept_edit();
		if (!message) {
			mode = MODE_LIST;
#if TIME_FROM_GPS
			message = is_time ? "Time set. It applies at once; the RTC gets it within a second." : MSG_CHANGED;
#else
			message = is_time ? "Time set. It applies at once and is not saved." : MSG_CHANGED;
#endif
		}
	} else if (key == 127 || key == 8) {
		if (edit_len > 0) {
			edit_len--;
		}
	} else if (key >= 0x20 && key < 0x7f && edit_len < max_len) {
		if (is_time || !f->is_number || (key >= '0' && key <= '9')) {
			edit[edit_len++] = (char)key;
		}
	}
	render();
}

static void handle_zone_key(int key) {
	switch (key) {
	case KEY_UP:
	case 'k':
		zone_row = (zone_row + zone_count) % (zone_count + 1);
		break;
	case KEY_DOWN:
	case 'j':
		zone_row = (zone_row + 1) % (zone_count + 1);
		break;
	case '\r':
	case '\n':
		if (zone_row == 0) {
			start_edit();
			render();
			return;
		}
		strcpy(draft.tz_rule, zones[zone_row - 1].name);
		mode = MODE_LIST;
		message = MSG_CHANGED;
		break;
	case KEY_ESC:
		mode = MODE_LIST;
		message = "Cancelled.";
		break;
	}
	render();
}

static void handle_key(int key) {
	if (mode == MODE_CLOSED) {
		draft = config;
		selected = 0;
		message = "";
		mode = MODE_LIST;
		render();
	} else if (mode == MODE_LIST) {
		handle_list_key(key);
	} else if (mode == MODE_ZONE) {
		handle_zone_key(key);
	} else {
		handle_edit_key(key);
	}
}

// The time command: "T" and the Unix time, while the menu is closed.
#define COMMAND_MAX 24
#define COMMAND_MIN_UTC_S 1735689600ll // 2025-01-01
static bool command_on;
static char command[COMMAND_MAX];
static size_t command_len;
static uint64_t command_mono_us;

// Sets the clock from the collected "seconds[.fraction]".
static void run_time_command(void) {
	command[command_len] = 0;
	char *end;
	unsigned long long utc_s = strtoull(command, &end, 10);
	uint32_t utc_us = 0;
	if (*end == '.') {
		uint32_t scale = 100000;
		for (end++; isdigit((unsigned char)*end); end++) {
			utc_us += (uint32_t)(*end - '0') * scale;
			scale /= 10;
		}
	}
	if (end == command || *end || utc_s < COMMAND_MIN_UTC_S || utc_s > UINT32_MAX) {
		printf("time: use T<unix time>, for example T1764783000.25\r\n");
		return;
	}
	set_time((int64_t)utc_s, utc_us, command_mono_us);
	printf("time set\r\n");
}

// Collects the time command. Returns false for a byte that is not part of it.
static bool handle_command_byte(int c) {
	if (!command_on) {
		if (c != 'T' || mode != MODE_CLOSED) {
			return false;
		}
		// The whole line comes in one USB packet, so its start is the time it belongs to.
		command_on = true;
		command_len = 0;
		command_mono_us = time_us_64();
		return true;
	}
	if (c == '\r' || c == '\n') {
		command_on = false;
		run_time_command();
		return true;
	}
	if ((isdigit(c) || c == '.') && command_len < COMMAND_MAX - 1) {
		command[command_len++] = (char)c;
		return true;
	}
	// Anything else: no command after all. The byte opens the menu.
	command_on = false;
	return false;
}

// Turns the raw bytes into keys. The arrow keys send ESC [ A and ESC [ B.
static void handle_byte(int c) {
	if (handle_command_byte(c)) {
		return;
	}
	if (escape_state == 1) {
		if (c == '[' || c == 'O') {
			escape_state = 2;
			return;
		}
		escape_state = 0;
		handle_key(KEY_ESC);
	} else if (escape_state == 2) {
		if (c >= '@') { // The last byte of the sequence.
			escape_state = 0;
			if (c == 'A') {
				handle_key(KEY_UP);
			} else if (c == 'B') {
				handle_key(KEY_DOWN);
			}
		}
		return;
	}
	if (c == 0x1b) {
		escape_state = 1;
		escape_time = get_absolute_time();
		return;
	}
	handle_key(c);
}

void menu_poll(void) {
	int c;
	while ((c = getchar_timeout_us(0)) != PICO_ERROR_TIMEOUT) {
		handle_byte(c);
	}
	// A lone ESC key has no bytes after it.
	if (escape_state == 1 && absolute_time_diff_us(escape_time, get_absolute_time()) > ESC_WAIT_US) {
		escape_state = 0;
		handle_key(KEY_ESC);
	}
}

bool menu_is_open(void) {
	return mode != MODE_CLOSED;
}
