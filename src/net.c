#include "net.h"

#include <stdio.h>

#include "lwip/apps/sntp.h"
#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"

#define RETRY_US (15 * 1000000ll)

static net_sync_callback_t sync_callback;
static bool link_up;
static bool sntp_ready;
static absolute_time_t last_attempt;

static void join(void) {
	last_attempt = get_absolute_time();
	int err = cyw43_arch_wifi_connect_async(WIFI_SSID, WIFI_PASSWORD, CYW43_AUTH_WPA2_MIXED_PSK);
	printf("wifi: join %s (error %d)\n", WIFI_SSID, err);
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
	sntp_setservername(0, NTP_SERVER);
	join();
	return true;
}

void net_poll(void) {
	cyw43_arch_poll();

	bool up = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP;
	if (up != link_up) {
		link_up = up;
		printf("wifi: link %s\n", up ? "up" : "down");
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
