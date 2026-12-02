#ifndef LOG_H
#define LOG_H

#include <stdio.h>

#include "menu.h"

// Prints a log line to the USB serial port, unless the menu is open.
#define LOG(...) \
	do { \
		if (!menu_is_open()) { \
			printf(__VA_ARGS__); \
		} \
	} while (0)

#endif
