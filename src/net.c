#include "net.h"

#include <stdio.h>
#include <string.h>

#include "config.h"
#include "log.h"
#include "lwip/apps/sntp.h"
#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"

#define RETRY_US (15 * 1000000ll)
#define SCAN_TIMEOUT_MS 10000
#define FIRST_RESCAN_MS (60 * 1000)
#define NEXT_RESCAN_MS (10 * 60 * 1000)

static net_sync_callback_t sync_callback;
static bool link_up;
static bool sntp_ready;
static absolute_time_t last_attempt;
static absolute_time_t next_rescan;
static int found_channel;
static int16_t found_rssi;

static void join(void) {
	last_attempt = get_absolute_time();
	if (!config.ssid[0]) {
		LOG("wifi: no SSID set\n");
		return;
	}
	int err = cyw43_arch_wifi_connect_async(config.ssid, config.password, CYW43_AUTH_WPA2_MIXED_PSK);
	LOG("wifi: join %s (error %d)\n", config.ssid, err);
}

// lwIP asks for the re-sync interval each time it schedules a request.
uint32_t net_sntp_update_delay_ms(void) {
	return config.resync_interval_s * 1000;
}

// lwIP calls this in the main loop, from cyw43_arch_poll().
void net_sntp_hook(uint32_t utc_s, uint32_t utc_us) {
	sync_callback(utc_s, utc_us, time_us_64());
}

bool net_init(net_sync_callback_t on_sync) {
	sync_callback = on_sync;
	if (cyw43_arch_init_with_country(CYW43_COUNTRY_GERMANY) != 0) {
		return false;
	}
	cyw43_arch_enable_sta_mode();
	sntp_setoperatingmode(SNTP_OPMODE_POLL);
	sntp_setservername(0, config.ntp_server);
	next_rescan = make_timeout_time_ms(FIRST_RESCAN_MS);
	return true;
}

// Keeps the strongest access point with the saved SSID.
static int on_scan_result(void *env, const cyw43_ev_scan_result_t *r) {
	(void)env;
	if (r->ssid_len == strlen(config.ssid) && memcmp(r->ssid, config.ssid, r->ssid_len) == 0 && (!found_channel || r->rssi > found_rssi)) {
		found_channel = r->channel;
		found_rssi = r->rssi;
	}
	return 0;
}

static int scan(void) {
	found_channel = 0;
	if (!config.ssid[0]) {
		return 0;
	}
	// A join in progress blocks the scan.
	cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
	cyw43_wifi_scan_options_t opts = {0};
	int err = cyw43_wifi_scan(&cyw43_state, &opts, NULL, on_scan_result);
	if (err != 0) {
		LOG("wifi: scan failed (error %d)\n", err);
		return 0;
	}
	absolute_time_t end = make_timeout_time_ms(SCAN_TIMEOUT_MS);
	while (cyw43_wifi_scan_active(&cyw43_state) && !time_reached(end)) {
		cyw43_arch_poll();
		sleep_ms(1);
	}
	if (found_channel) {
		LOG("wifi: %s on channel %d (%d dBm)\n", config.ssid, found_channel, found_rssi);
	} else {
		LOG("wifi: %s not found\n", config.ssid);
	}
	return found_channel;
}

int net_find_channel(void) {
	int channel = scan();
	join();
	return channel;
}

bool net_rescan_due(void) {
	if (link_up || !time_reached(next_rescan)) {
		return false;
	}
	next_rescan = make_timeout_time_ms(NEXT_RESCAN_MS);
	return true;
}

void net_poll(void) {
	cyw43_arch_poll();

	bool up = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP;
	if (up != link_up) {
		link_up = up;
		LOG("wifi: link %s\n", up ? "up" : "down");
		if (!up) {
			next_rescan = make_timeout_time_ms(FIRST_RESCAN_MS);
		}
		if (up) {
			// A fresh start syncs at once instead of waiting for a retry timer.
			if (sntp_ready) {
				sntp_stop();
			}
			sntp_init();
			sntp_ready = true;
		}
	}
	if (!up && absolute_time_diff_us(last_attempt, get_absolute_time()) > RETRY_US) {
		join();
	}
}

bool net_link_up(void) {
	return link_up;
}
