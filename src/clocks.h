#ifndef CLOCKS_H
#define CLOCKS_H

// The video clocks radiate harmonics into the 2.4 GHz band and can jam the
// Wi-Fi channel of the access point. Each resolution has a few clock settings,
// each with its harmonics in other channels. These functions pick one.

// Sets the core voltage and the first clock setting. Call it first in main().
void clocks_init(void);

// Switches to a clock setting with no harmonic in the given Wi-Fi channel
// (1 to 13). Channel 0 means unknown: the first setting. Call it while the
// video output is off. It does not touch the clocks if the setting stays.
void clocks_for_channel(int channel);

#endif
