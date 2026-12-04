#ifndef REMOTE_H
#define REMOTE_H

// Remote configuration over UDP port 7023, if a config secret is set. The
// script clockctl.sh shows the settings menu with it. Each request needs a fresh
// nonce from the clock and an HMAC-SHA256 signature with the config secret. A
// change saves the settings and reboots the clock. Call it after net_init().
void remote_init(void);

#endif
