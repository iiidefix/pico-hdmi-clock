#ifndef GPS_H
#define GPS_H

#include <stdbool.h>
#include <stdint.h>

// Ultimate GPS FeatherWing on UART0 (GPIO0 TX, GPIO1 RX), 9600 baud, NMEA.

// Sets up the UART and asks the GPS for RMC sentences only.
void gps_init(void);

// One RMC sentence. `start_us` is the monotonic timer when its "$" arrived.
typedef struct {
	bool valid;      // The GPS has a fix (status "A").
	int64_t utc_s;   // UTC from the sentence. The GPS applies leap seconds. Without
	                 // a fix it comes from the module's own clock, if it has a time.
	uint32_t utc_ms; // Milliseconds of the sentence time, usually 0.
	bool has_pos;    // The sentence has a position.
	double lat, lon; // Position in degrees: north and east are positive.
	uint64_t start_us;
} gps_rmc_t;

// Checks for a new RMC sentence. Returns true and fills `rmc` when one arrived.
// `rmc->valid` is false while the GPS has no fix.
bool gps_poll(gps_rmc_t *rmc);

// The monotonic time of the last NMEA sentence of any kind, or 0 if none came.
uint64_t gps_last_sentence_us(void);

#endif
