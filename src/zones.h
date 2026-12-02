#ifndef ZONES_H
#define ZONES_H

#include <stddef.h>

// Named time zones for the settings menu. Each has the POSIX rule that the
// clock uses. This module makes no SDK calls, so the host tests can run it.
typedef struct {
	const char *name; // IANA name, for example "Europe/Berlin"
	const char *rule;
} zone_t;

extern const zone_t zones[];
extern const size_t zone_count;

// The time zone setting is a zone name from the list, or a custom POSIX rule.
// Returns the POSIX rule to use for a setting.
const char *zone_rule(const char *setting);

#endif
