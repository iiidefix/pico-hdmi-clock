#ifndef NET_H
#define NET_H

#include <stdbool.h>
#include <stdint.h>

// The time source: Wi-Fi and NTP (net.c) or GPS and RTC (net_gps.c).

// Called for each NTP sync, with the UTC time and the monotonic timer.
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

#endif
