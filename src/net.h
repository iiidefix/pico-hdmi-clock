#ifndef NET_H
#define NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The time source: Wi-Fi and NTP (net.c) or GPS and RTC (net_gps.c).

// Called for each sync from the time source, with the UTC time and the
// monotonic timer.
typedef void (*net_sync_callback_t)(uint32_t utc_s, uint32_t utc_us, uint64_t mono_us);

// Starts Wi-Fi. net_poll() then joins the network. Returns false if the Wi-Fi
// chip fails.
bool net_init(net_sync_callback_t on_sync);

#if !TIME_FROM_GPS
// Scans for the saved network, then starts a join. Returns the network's Wi-Fi
// channel, or 0 if not found.
// Takes a few seconds.
int net_find_channel(void);

// True once the link has been down for a minute, then every 10 minutes while
// it stays down. Then it is time for net_find_channel().
bool net_rescan_due(void);
#endif

// Polls Wi-Fi and lwIP, retries the connection and restarts SNTP after a
// reconnect. Call it often from the main loop.
void net_poll(void);

bool net_link_up(void);

#if !TIME_FROM_GPS
// The addresses in use, in the order of net_address_t.
typedef enum {
	NET_IP, // with the prefix length, for example 192.168.1.20/24
	NET_GATEWAY,
	NET_DNS,
} net_address_t;

// Writes an address in use as dotted text, the IP address in CIDR form. Writes an empty text while there
// is none, for example before DHCP has answered.
void net_address_text(net_address_t which, char *out, size_t size);
#endif

#endif
