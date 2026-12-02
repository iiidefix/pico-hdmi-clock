#include "zones.h"

#include <string.h>

// Generated from the footer line of the IANA tzdata files (tzdata 2026). The
// host test compares every rule with the system's tzdata.
const zone_t zones[] = {
	{"UTC", "UTC0"},
	{"Europe/London", "GMT0BST,M3.5.0/1,M10.5.0"},
	{"Europe/Dublin", "IST-1GMT0,M10.5.0,M3.5.0/1"},
	{"Europe/Lisbon", "WET0WEST,M3.5.0/1,M10.5.0"},
	{"Europe/Paris", "CET-1CEST,M3.5.0,M10.5.0/3"},
	{"Europe/Berlin", "CET-1CEST,M3.5.0,M10.5.0/3"},
	{"Europe/Madrid", "CET-1CEST,M3.5.0,M10.5.0/3"},
	{"Europe/Rome", "CET-1CEST,M3.5.0,M10.5.0/3"},
	{"Europe/Amsterdam", "CET-1CEST,M3.5.0,M10.5.0/3"},
	{"Europe/Zurich", "CET-1CEST,M3.5.0,M10.5.0/3"},
	{"Europe/Vienna", "CET-1CEST,M3.5.0,M10.5.0/3"},
	{"Europe/Stockholm", "CET-1CEST,M3.5.0,M10.5.0/3"},
	{"Europe/Warsaw", "CET-1CEST,M3.5.0,M10.5.0/3"},
	{"Europe/Athens", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
	{"Europe/Helsinki", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
	{"Europe/Kyiv", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
	{"Europe/Istanbul", "<+03>-3"},
	{"Europe/Moscow", "MSK-3"},
	{"Africa/Cairo", "EET-2EEST,M4.5.5/0,M10.5.4/24"},
	{"Africa/Lagos", "WAT-1"},
	{"Africa/Nairobi", "EAT-3"},
	{"Africa/Johannesburg", "SAST-2"},
	{"Asia/Jerusalem", "IST-2IDT,M3.4.4/26,M10.5.0"},
	{"Asia/Dubai", "<+04>-4"},
	{"Asia/Karachi", "PKT-5"},
	{"Asia/Kolkata", "IST-5:30"},
	{"Asia/Dhaka", "<+06>-6"},
	{"Asia/Bangkok", "<+07>-7"},
	{"Asia/Shanghai", "CST-8"},
	{"Asia/Singapore", "<+08>-8"},
	{"Asia/Tokyo", "JST-9"},
	{"Asia/Seoul", "KST-9"},
	{"Australia/Perth", "AWST-8"},
	{"Australia/Adelaide", "ACST-9:30ACDT,M10.1.0,M4.1.0/3"},
	{"Australia/Brisbane", "AEST-10"},
	{"Australia/Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
	{"Pacific/Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3"},
	{"Pacific/Honolulu", "HST10"},
	{"America/Anchorage", "AKST9AKDT,M3.2.0,M11.1.0"},
	{"America/Los_Angeles", "PST8PDT,M3.2.0,M11.1.0"},
	{"America/Denver", "MST7MDT,M3.2.0,M11.1.0"},
	{"America/Phoenix", "MST7"},
	{"America/Chicago", "CST6CDT,M3.2.0,M11.1.0"},
	{"America/Mexico_City", "CST6"},
	{"America/Bogota", "<-05>5"},
	{"America/New_York", "EST5EDT,M3.2.0,M11.1.0"},
	{"America/Halifax", "AST4ADT,M3.2.0,M11.1.0"},
	{"America/St_Johns", "NST3:30NDT,M3.2.0,M11.1.0"},
	{"America/Sao_Paulo", "<-03>3"},
	{"America/Argentina/Buenos_Aires", "<-03>3"},
};

const size_t zone_count = sizeof zones / sizeof zones[0];

const char *zone_rule(const char *setting) {
	for (size_t i = 0; i < zone_count; i++) {
		if (strcmp(zones[i].name, setting) == 0) {
			return zones[i].rule;
		}
	}
	return setting;
}
