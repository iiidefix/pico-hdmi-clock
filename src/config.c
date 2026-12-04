#include "config.h"

#include <stddef.h>
#include <string.h>

#include "hardware/flash.h"
#include "pico/flash.h"
#include "pico/stdlib.h"

#define CONFIG_MAGIC 0x434c4b31u // "CLK1"
// The second to last sector. The last sector is not safe: the UF2 file has an extra
// block at the end of the 16 MB flash window (the RP2350-E10 workaround), and the
// 4 MB flash repeats through that window, so that block lands in the last sector.
#define CONFIG_OFFSET (PICO_FLASH_SIZE_BYTES - 2 * FLASH_SECTOR_SIZE)
#define CONFIG_PAGES 2

_Static_assert(sizeof(config_t) <= CONFIG_PAGES * FLASH_PAGE_SIZE, "the settings must fit in two flash pages");

config_t config;

static uint32_t crc32(const void *data, size_t size) {
	const uint8_t *p = data;
	uint32_t crc = 0xffffffffu;
	while (size--) {
		crc ^= *p++;
		for (int bit = 0; bit < 8; bit++) {
			crc = (crc >> 1) ^ (0xedb88320u & -(crc & 1));
		}
	}
	return ~crc;
}

static uint32_t config_crc(const config_t *c) {
	return crc32(c, offsetof(config_t, crc));
}

static void load_defaults(void) {
	memset(&config, 0, sizeof config);
	config.magic = CONFIG_MAGIC;
	strncpy(config.ssid, WIFI_SSID, sizeof config.ssid - 1);
	strncpy(config.password, WIFI_PASSWORD, sizeof config.password - 1);
	strncpy(config.ntp_server, NTP_SERVER, sizeof config.ntp_server - 1);
	strncpy(config.tz_rule, TZ_RULE, sizeof config.tz_rule - 1);
	config.resync_interval_s = RESYNC_INTERVAL_S;
	config.max_sync_age_s = MAX_SYNC_AGE_S;
	config.dhcp = true;
#if TIME_FROM_GPS
	// The Feather's FPC adapter has the HPD wiring built in.
	config.hpd = true;
#endif
}

void config_load(void) {
	const config_t *saved = (const config_t *)(XIP_BASE + CONFIG_OFFSET);
	if (saved->magic == CONFIG_MAGIC && saved->crc == config_crc(saved)) {
		config = *saved;
		// A text that lost its end mark must not run past its buffer.
		config.ssid[sizeof config.ssid - 1] = 0;
		config.password[sizeof config.password - 1] = 0;
		config.ntp_server[sizeof config.ntp_server - 1] = 0;
		config.tz_rule[sizeof config.tz_rule - 1] = 0;
		config.config_secret[sizeof config.config_secret - 1] = 0;
		config.title[sizeof config.title - 1] = 0;
		config.hostname[sizeof config.hostname - 1] = 0;
		config.ip[sizeof config.ip - 1] = 0;
		config.gateway[sizeof config.gateway - 1] = 0;
		config.dns[sizeof config.dns - 1] = 0;
	} else {
		load_defaults();
	}
}

const char *config_check(const config_t *c) {
	if (c->ssid[0] && strlen(c->password) < 8) {
		return "The Wi-Fi password needs 8 to 63 characters.";
	}
#if !TIME_FROM_GPS
	if (!c->dhcp && (!c->ip[0] || !c->gateway[0])) {
		return "Without DHCP the clock needs an IP address and a gateway.";
	}
	// Without Wi-Fi the menu hides the maximum sync age.
	if (c->max_sync_age_s < c->resync_interval_s + 60) {
		return "The maximum sync age must be at least the re-sync interval + 60 s.";
	}
#endif
	return NULL;
}

static void write_flash(void *param) {
	flash_range_erase(CONFIG_OFFSET, FLASH_SECTOR_SIZE);
	flash_range_program(CONFIG_OFFSET, param, CONFIG_PAGES * FLASH_PAGE_SIZE);
}

bool config_save(const config_t *c) {
	// Zero the unused bytes, so the same settings always give the same CRC.
	static uint8_t page[CONFIG_PAGES * FLASH_PAGE_SIZE];
	memset(page, 0, sizeof page);
	config_t *out = (config_t *)page;
	*out = *c;
	out->magic = CONFIG_MAGIC;
	out->crc = config_crc(out);
	// Stops core 1 (video) while the flash is busy.
	return flash_safe_execute(write_flash, page, 1000) == PICO_OK;
}
