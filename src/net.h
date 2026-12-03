#ifndef NET_H
#define NET_H

#include <stdbool.h>
#include <stdint.h>

// The time source: Wi-Fi and NTP (net.c) or GPS and RTC (net_gps.c).

// Called for each NTP sync, with the UTC time and the monotonic timer.
typedef void (*net_sync_callback_t)(uint32_t utc_s, uint32_t utc_us, uint64_t mono_us);

// Starts Wi-Fi and joins the network. Returns false if the Wi-Fi chip fails.
bool net_init(net_sync_callback_t on_sync);

// Polls Wi-Fi and lwIP, retries the connection and restarts SNTP after a
// reconnect. Call it often from the main loop.
void net_poll(void);

bool net_link_up(void);

#endif
