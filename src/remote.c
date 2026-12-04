#include "remote.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "hardware/watchdog.h"
#include "lwip/udp.h"
#include "pico/rand.h"
#include "pico/sha256.h"
#include "pico/stdlib.h"

#include "config.h"
#include "log.h"
#include "menu.h"

#define REMOTE_PORT 7023
#define NONCE_VALID_US (30 * 1000000ll)
#define MAX_REQUEST 1024
#define MAX_REPLY 1400

// The last nonce handed out. Each signed request must carry it, once.
static char nonce[17];
static uint64_t nonce_time_us;

static struct udp_pcb *pcb;

static void reply(const ip_addr_t *addr, u16_t port, const char *text, size_t len) {
	struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, (u16_t)len, PBUF_RAM);
	if (!p) {
		return;
	}
	memcpy(p->payload, text, len);
	udp_sendto(pcb, p, addr, port);
	pbuf_free(p);
}

static void reply_text(const ip_addr_t *addr, u16_t port, const char *text) {
	reply(addr, port, text, strlen(text));
}

static void sha256(const uint8_t *a, size_t a_len, const uint8_t *b, size_t b_len, uint8_t out[32]) {
	pico_sha256_state_t state;
	sha256_result_t result;
	pico_sha256_start_blocking(&state, SHA256_BIG_ENDIAN, false);
	pico_sha256_update_blocking(&state, a, a_len);
	pico_sha256_update_blocking(&state, b, b_len);
	pico_sha256_finish(&state, &result);
	memcpy(out, result.bytes, 32);
}

// HMAC-SHA256 (RFC 2104) with a key of up to 64 bytes.
static void hmac_sha256(const char *key, const uint8_t *msg, size_t len, uint8_t out[32]) {
	uint8_t pad[64];
	uint8_t inner[32];
	size_t key_len = strlen(key);
	for (size_t i = 0; i < 64; i++) {
		pad[i] = (uint8_t)((i < key_len ? key[i] : 0) ^ 0x36);
	}
	sha256(pad, 64, msg, len, inner);
	for (size_t i = 0; i < 64; i++) {
		pad[i] ^= 0x36 ^ 0x5c;
	}
	sha256(pad, 64, inner, 32, out);
}

// Compares the hex text with the bytes, in a time that does not depend on where
// they differ.
static bool hex_equal(const char *hex, const uint8_t *bytes, size_t n) {
	uint8_t diff = 0;
	for (size_t i = 0; i < n; i++) {
		char two[3];
		snprintf(two, sizeof two, "%02x", bytes[i]);
		diff |= (uint8_t)(hex[2 * i] ^ two[0]) | (uint8_t)(hex[2 * i + 1] ^ two[1]);
	}
	return diff == 0;
}

static int64_t reboot_cb(alarm_id_t id, void *data) {
	(void)id;
	(void)data;
	watchdog_reboot(0, 0, 10);
	return 0;
}

// Runs a checked request: "get", or "set" with key=value lines.
static void run(const ip_addr_t *addr, u16_t port, char *cmd) {
	char *rest = strchr(cmd, '\n');
	if (rest) {
		*rest++ = 0;
	}
	static char out[MAX_REPLY];
	if (strcmp(cmd, "get") == 0) {
		size_t n = menu_list_settings(&config, out, sizeof out);
		reply(addr, port, out, n);
		return;
	}
	if (strcmp(cmd, "set") != 0) {
		reply_text(addr, port, "error: unknown command\n");
		return;
	}
	static config_t draft;
	draft = config;
	while (rest && *rest) {
		char *line = rest;
		rest = strchr(line, '\n');
		if (rest) {
			*rest++ = 0;
		}
		char *eq = strchr(line, '=');
		if (!eq) {
			reply_text(addr, port, "error: use key=value\n");
			return;
		}
		*eq = 0;
		const char *err = menu_set_setting(&draft, line, eq + 1);
		if (err) {
			snprintf(out, sizeof out, "error: %s: %s\n", line, err);
			reply_text(addr, port, out);
			return;
		}
	}
	const char *err = config_check(&draft);
	if (err) {
		snprintf(out, sizeof out, "error: %s\n", err);
		reply_text(addr, port, out);
		return;
	}
	if (!config_save(&draft)) {
		reply_text(addr, port, "error: writing to flash failed\n");
		return;
	}
	reply_text(addr, port, "Saved. Rebooting...\n");
	LOG("remote: settings saved, rebooting\n");
	// Reboot once the reply is out.
	add_alarm_in_ms(500, reboot_cb, NULL, true);
}

// A request is "nonce", or a signed command: the HMAC-SHA256 of the rest in hex,
// a line end, the nonce, a line end and the command.
static void on_recv(void *arg, struct udp_pcb *upcb, struct pbuf *p, const ip_addr_t *addr, u16_t port) {
	(void)arg;
	(void)upcb;
	static char req[MAX_REQUEST + 1];
	size_t len = pbuf_copy_partial(p, req, MAX_REQUEST, 0);
	bool too_long = p->tot_len > MAX_REQUEST;
	pbuf_free(p);
	req[len] = 0;
	if (too_long) {
		reply_text(addr, port, "error: request too long\n");
		return;
	}
	if (strcmp(req, "nonce") == 0) {
		snprintf(nonce, sizeof nonce, "%016llx", (unsigned long long)get_rand_64());
		nonce_time_us = time_us_64();
		char text[32];
		snprintf(text, sizeof text, "nonce %s\n", nonce);
		reply_text(addr, port, text);
		return;
	}
	// The HMAC line, then the nonce line.
	if (len < 64 + 1 + 16 + 1 || req[64] != '\n' || req[64 + 1 + 16] != '\n') {
		reply_text(addr, port, "error: bad request\n");
		return;
	}
	const char *signed_part = req + 65;
	uint8_t mac[32];
	hmac_sha256(config.config_secret, (const uint8_t *)signed_part, len - 65, mac);
	bool fresh = nonce[0] && time_us_64() - nonce_time_us < NONCE_VALID_US && memcmp(signed_part, nonce, 16) == 0;
	// Each nonce allows one try, right or wrong.
	nonce[0] = 0;
	if (!hex_equal(req, mac, 32) || !fresh) {
		reply_text(addr, port, "error: wrong secret or old nonce\n");
		return;
	}
	run(addr, port, req + 65 + 17);
}

void remote_init(void) {
	if (!config.config_secret[0]) {
		return;
	}
	pcb = udp_new();
	if (!pcb || udp_bind(pcb, IP_ANY_TYPE, REMOTE_PORT) != ERR_OK) {
		return;
	}
	udp_recv(pcb, on_recv, NULL);
}
