#ifndef LWIPOPTS_H
#define LWIPOPTS_H

#include <stdint.h>

// lwIP without an operating system. The main loop polls it (no Wi-Fi interrupt
// work runs on the video core).
#define NO_SYS 1
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0

#define MEM_LIBC_MALLOC 0
#define MEM_ALIGNMENT 4
#define MEM_SIZE 4000
#define MEMP_NUM_TCP_SEG 32
#define MEMP_NUM_ARP_QUEUE 10
#define PBUF_POOL_SIZE 24

#define LWIP_ARP 1
#define LWIP_ETHERNET 1
#define LWIP_ICMP 1
#define LWIP_RAW 1
#define LWIP_IPV4 1
#define LWIP_TCP 1
#define LWIP_UDP 1
#define LWIP_DHCP 1
#define LWIP_DNS 1
#define LWIP_NETIF_STATUS_CALLBACK 1
#define LWIP_NETIF_LINK_CALLBACK 1
#define LWIP_NETIF_HOSTNAME 1
#define LWIP_NETIF_TX_SINGLE_PBUF 1
#define DHCP_DOES_ARP_CHECK 0
#define LWIP_DHCP_DOES_ACD_CHECK 0
#define LWIP_CHKSUM_ALGORITHM 3

#define TCP_MSS 1460
#define TCP_WND (8 * TCP_MSS)
#define TCP_SND_BUF (8 * TCP_MSS)
#define TCP_SND_QUEUELEN ((4 * (TCP_SND_BUF) + (TCP_MSS - 1)) / (TCP_MSS))

// SNTP. The server is a name, so DNS must resolve it. The update delay is the
// re-sync interval in milliseconds. The menu limits it to 15 s or more, which
// lwIP requires, so lwIP's build-time check is off.
void net_sntp_hook(uint32_t utc_s, uint32_t utc_us);
uint32_t net_sntp_update_delay_ms(void);
#define SNTP_SERVER_DNS 1
#define SNTP_MAX_SERVERS 1
#define SNTP_STARTUP_DELAY 0
#define SNTP_SUPPRESS_DELAY_CHECK 1
#define SNTP_UPDATE_DELAY net_sntp_update_delay_ms()
#define SNTP_SET_SYSTEM_TIME_US(sec, us) net_sntp_hook((sec), (us))

#endif
