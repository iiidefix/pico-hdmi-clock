# pico-hdmi-clock

A digital clock on an HDMI monitor, driven by a Raspberry Pi Pico 2 W (RP2350). It gets the time from the internet with NTP (Network Time Protocol).

The screen shows:

- the time as `HH:MM:SS` (24-hour),
- the date as `YYYY-MM-DD` (ISO 8601),
- the time zone and its offset from UTC, for example `EUROPE/BERLIN  UTC+01:00`,
- a status label when the time is not fresh.

The picture is 640×480 at 60 Hz, grey on black.

## Hardware

- Raspberry Pi Pico 2 W
- [Adafruit DVI Sock for Pico](https://www.adafruit.com/product/5957)
- A monitor with an HDMI input, and an HDMI cable
- USB power for the Pico

Connect the DVI Sock to these pins, and connect the grounds:

| Signal | Pins |
|---|---|
| D0± | GP12, GP13 |
| CK± | GP14, GP15 |
| D2± | GP16, GP17 |
| D1± | GP18, GP19 |

## Build

You need:

- the [Pico SDK](https://github.com/raspberrypi/pico-sdk) 2.3.1 with its submodules,
- `arm-none-eabi-gcc`, CMake and Make.

If `picotool` is not installed, the Pico SDK downloads and builds it during the first build.

```sh
export PICO_SDK_PATH=/path/to/pico-sdk
make
```

The firmware is `build/pico_hdmi_clock.uf2`.

### Build-time defaults

All settings can be changed later in the settings menu. To set other defaults, pass them to the build:

```sh
make CMAKE_FLAGS="-DWIFI_SSID=name -DWIFI_PASSWORD=secret"
```

| Variable | Default |
|---|---|
| `WIFI_SSID` | empty |
| `WIFI_PASSWORD` | empty |
| `NTP_SERVER` | `pool.ntp.org` |
| `TZ_RULE` | `UTC` (a zone name such as `Europe/Berlin`, or a POSIX rule) |
| `RESYNC_INTERVAL_S` | `3600` |
| `MAX_SYNC_AGE_S` | `86400` |

CMake remembers these values until you run `make clean`. A Wi-Fi password passed this way is stored in `build/CMakeCache.txt` and in the firmware file. Do not share them.

## Flash

1. Hold the BOOTSEL button and plug the Pico into a computer.
2. Copy `build/pico_hdmi_clock.uf2` to the drive named `RP2350`.

To flash a Pico that is connected to another computer, use SSH (needs root login there):

```sh
test/flash_remote.sh HOST build/pico_hdmi_clock.uf2
```

## Settings menu

1. Open the Pico's USB serial port in a terminal program, for example `picocom /dev/ttyACM0`.
2. Press any key.

| Key | Action |
|---|---|
| Up, Down (or `k`, `j`) | Move |
| Enter | Edit or select |
| Esc | Cancel |
| `q` | Quit |

| Menu entry | Meaning |
|---|---|
| Wi-Fi SSID | Network name |
| Wi-Fi password | 8 to 63 characters |
| NTP server | Time server |
| Time zone | One of 50 named zones, or a custom POSIX rule |
| Re-sync interval | 15 to 86400 seconds |
| Maximum sync age | 75 to 2592000 seconds, at least the re-sync interval + 60 |
| Date and time | Sets the clock by hand |
| Save and reboot | Saves the settings and restarts the clock |
| Quit without saving | Drops the changes |

The settings survive power cycles and firmware updates.

### Set the time by hand

Use this without a network. Choose "Date and time" and enter the local time as `YYYY-MM-DD HH:MM:SS`.

- The time applies at once, in the time zone now in use.
- It is lost at power off.
- The next NTP sync replaces it.

## Status

| Screen | Meaning |
|---|---|
| No label | The time is fresh |
| `STALE` | Wi-Fi is down, or a re-sync is overdue |
| `NOT SYNCHRONIZED` with `--:--:--` | No time yet |
| `NOT SYNCHRONIZED` with a time | The last sync is older than the maximum sync age |

A time set by hand counts as a sync. Without Wi-Fi, the label shows `STALE`.

## Tests

```sh
make test
```

The tests run on the build computer and need `gcc` and the system time zone data. They check the status rules, the time conversion and every named time zone.

## Limits

- The Blackmagic ATEM Mini Pro does not show this picture, because it does not accept 640×480.

## License

Copyright (C) 2026 iiidefix

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR
A PARTICULAR PURPOSE. See the [GNU General Public License](LICENSE) for more details.

If you would like to use pico-hdmi-clock under a different license, contact the author.
