// Stand-in for boards without Wi-Fi. The time comes from the serial menu.

#include "net.h"

bool net_init(net_sync_callback_t on_sync) {
	(void)on_sync;
	return true;
}

void net_poll(void) {
}

bool net_link_up(void) {
	return false;
}
