# pico-hdmi-clock

A digital clock on an HDMI monitor, driven by an RP2350 board. It runs on two boards:

| Board | Time source | Video output |
|---|---|---|
| Raspberry Pi Pico 2 W | NTP (Network Time Protocol) over Wi-Fi | Adafruit DVI Sock |
| Adafruit Feather RP2350 | GPS and a battery-backed RTC (real-time clock), or set by hand | 22-pin FPC to DVI adapter |

![The digital layout at 720p, time zone Europe/Berlin](docs/screenshot.png)

The screen shows:

- the time as `HH:MM:SS` (24-hour),
- the date in ISO 8601 order, with a dot at mid height between the parts: `YYYY·MM·DD`,
- the time zone and its offset from UTC, for example `Europe/Berlin  UTC+01:00`,
- a status label: on the Pico 2 W when the time is not fresh, on the Feather the time source.

The menu entry "Clock layout" picks one of five layouts. These are `digital`, `face` and `face-digits`:

![The digital layout at 720p, with the title "Test Room 1"](docs/screenshot-digital.png)

![The face layout at 720p, with a title](docs/screenshot-analogue.png)

![The face-digits-mirrored layout at 720p, with a title](docs/screenshot-both.png)

`face-mirrored` and `face-digits-mirrored` are `face` and `face-digits` with the clock face and the text swapped.

The menu entry "Face style" picks the look of the clock face: `classic`, `numbers`, `station` or `minimal`:

![The face layout in the four face styles: classic, numbers, station and minimal, rendered at 720p and shown at half size](docs/face-styles.png)

The menu entry "Digit style" picks the look of the digits in every layout: seven segments as `square` bars, seven segments as `soft` bars with round ends and corners, seven segments as `pointed` bars with small gaps, like an LED display, or `rounded` curved numerals:

![The digits in the four digit styles: square, soft, pointed and rounded, rendered at 720p and shown at half size](docs/digit-styles.png)

The menu entry "Text font" picks the font of the date, time zone, label and title: `pixel`, blocky 5x7 letters, `dots`, the 5x7 letters as round dots like an LED matrix, `smooth`, round strokes with clean curves and diagonals, or `italic`, the smooth strokes slanted to the right. All fonts have the same size, so the layouts stay the same:

![The digital layout in the four text fonts: pixel, dots, smooth and italic, rendered at 720p and shown at half size](docs/text-fonts.png)

The menu entries "Colour" and "Background" pick the colours of the lit and the dark pixels:

![The face-digits layout in four colour pairs: yellow on blue, green on black, black on cyan and magenta on black, rendered at 720p and shown at half size](docs/colours.png)

The colours as an MS2109 USB capture device shows them:

![The eight colours with their captured RGB values: grey #8b8b8b, red #9f0000, green #009900, blue #0000a5, yellow #8b9000, cyan #009490, magenta #99009a and black #000000](docs/colour-palette.svg)

The picture is grey on black by default, in one of three video modes. The settings "Colour" and "Background" change the colours:

| Mode | Default on | Works with |
|---|---|---|
| 640×480 at 60 Hz, DVI | – | Most monitors |
| 800×480 at 60 Hz, CVT (as `hdmi_group=2`, `hdmi_mode=87`, `hdmi_cvt=800 480 60 6 0 0 0`) | – | Small HDMI displays with 800×480 pixels |
| 1280×720 at 50 Hz, HDMI | Both boards | Monitors and the Blackmagic ATEM Mini Pro |

## Hardware

### Pico 2 W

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

#### Optional: display detect

With this wiring and the menu entry "Display detect" on, the clock switches its video output off while no display is connected. It reads the display's hot plug detect (HPD) line, HDMI pin 19. The DVI Sock breaks out HPD and 5V as pads but connects them to nothing.

![Display detect wiring on the Pico 2 W and DVI Sock, top view: a wire from the Sock pad 5 to VBUS (pin 40), R1 100 kΩ from the Sock pad HPD to GP11 (pin 15), R2 100 kΩ from GP11 to GND (pin 13), and an optional wire from the Sock pad CEC to GP10 (pin 14)](docs/wiring-display-detect.svg)

| From | To | Part |
|---|---|---|
| Sock 5V pad | Pico VBUS (pin 40) | Wire |
| Sock HPD pad | Pico GP11 (pin 15) | 100 kΩ resistor |
| Pico GP11 (pin 15) | Pico GND (pin 13) | 100 kΩ resistor, bridging pin 14 |
| Sock CEC pad | Pico GP10 (pin 14) | Wire, optional |

- The display raises HPD only while it gets 5 V on HDMI pin 18, so the 5V wire is needed.
- HPD comes at up to 5 V. The two resistors halve it for the Pico's 3.3 V input.
- VBUS has 5 V only while the Pico runs from USB power.
- R2 bridges pin 14. If you add the CEC wire there, keep R2's leads clear of it.
- The CEC wire is optional; the clock does not use CEC yet. GP11 (HPD) and GP10 (CEC) are the pins that the Feather's FPC adapter uses, so both boards match.

Without the resistors, leave "Display detect" off: GP11 then floats and could switch the video off.

### Feather RP2350

- [Adafruit Feather RP2350 with HSTX port](https://www.adafruit.com/product/6000)
- [Adafruit 22-pin FPC HSTX to DVI adapter](https://www.adafruit.com/product/6055) and its FPC cable, in the Feather's HSTX port
- Optional: [Adafruit Ultimate GPS FeatherWing](https://www.adafruit.com/product/3133)
- Optional: [Adafruit Adalogger FeatherWing](https://www.adafruit.com/product/2922) for its PCF8523 RTC
- Optional: a CR1220 coin cell for each wing

Each wing works alone or with the other one. The wings use these pins:

| Wing | Signal | Feather pin |
|---|---|---|
| GPS | GPS TX → Feather RX | GPIO1 |
| GPS | GPS RX ← Feather TX | GPIO0 |
| Adalogger | RTC SDA, SCL | GPIO2, GPIO3 (shared with STEMMA QT and the adapter's DDC lines) |
| Adalogger | SD card CS | GPIO10 |

The clock does not use the SD card. GPIO10 also connects to the adapter's CEC pad, so cut the adapter's CEC jumper if you want to use the SD card.

## Build

You need:

- the [Pico SDK](https://github.com/raspberrypi/pico-sdk) 2.3.1 with its submodules,
- `arm-none-eabi-gcc`, CMake and Make.

If `picotool` is not installed, the Pico SDK downloads and builds it during the first build.

```sh
export PICO_SDK_PATH=/path/to/pico-sdk
make
```

This builds for the Pico 2 W at 720p. The firmware is `build/pico2_w/1280x720/pico_hdmi_clock.uf2`.

Pick the board with `PICO_BOARD` and the video mode with `VIDEO_MODE`. Each board and video mode has its own build folder, `build/<board>/<video mode>`:

```sh
make PICO_BOARD=adafruit_feather_rp2350
make PICO_BOARD=adafruit_feather_rp2350 VIDEO_MODE=640x480
```

| Command | Firmware |
|---|---|
| `make` | `build/pico2_w/1280x720/pico_hdmi_clock.uf2` |
| `make VIDEO_MODE=640x480` | `build/pico2_w/640x480/pico_hdmi_clock.uf2` |
| `make VIDEO_MODE=800x480` | `build/pico2_w/800x480/pico_hdmi_clock.uf2` |
| `make PICO_BOARD=adafruit_feather_rp2350` | `build/adafruit_feather_rp2350/1280x720/pico_hdmi_clock.uf2` |
| `make PICO_BOARD=adafruit_feather_rp2350 VIDEO_MODE=640x480` | `build/adafruit_feather_rp2350/640x480/pico_hdmi_clock.uf2` |
| `make PICO_BOARD=adafruit_feather_rp2350 VIDEO_MODE=800x480` | `build/adafruit_feather_rp2350/800x480/pico_hdmi_clock.uf2` |

`make all` builds every board in every video mode, so all six files above. It stops at the first build that fails.

`make clean` removes all build folders.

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

CMake remembers these values per build folder until you run `make clean`. A Wi-Fi password passed this way is stored in the `CMakeCache.txt` of the build folder and in the firmware file. Do not share them.

These options pick the board and the video mode. Pass them to `make` directly, not in `CMAKE_FLAGS`:

| Variable | Default | Meaning |
|---|---|---|
| `PICO_BOARD` | `pico2_w` | `pico2_w` or `adafruit_feather_rp2350` |
| `VIDEO_MODE` | `1280x720` | `640x480`, `800x480` or `1280x720` |
| `GPS_NMEA_DELAY_MS` | `0` | Feather: delay from the start of the second to the GPS time message |

At 720p the RP2350 runs at about 185 MHz and 1.30 V.

The video clocks radiate harmonics that can jam the Wi-Fi channel. At startup, before the video starts, the Pico 2 W scans for the saved network and picks a pixel clock with no harmonic in its channel:

| Wi-Fi channel | 1280×720 | 640×480 | 800×480 |
|---|---|---|---|
| 1 | 74.7 MHz | 25.0 MHz | 29.64 MHz |
| 2 | 74.0 MHz | 24.8 MHz | 29.64 MHz |
| 3, 4, 5 | 74.1 MHz | 25.37 / 25.4 / 25.2 MHz | 29.4 / 29.4 / 29.52 MHz |
| 6 | 74.4 MHz | 25.0 MHz | 29.52 MHz |
| 7, 8, 9 | 74.7 MHz | 24.8 / 25.37 / 25.4 MHz | 29.64 / 29.64 / 29.4 MHz |
| 10 to 13 | 74.1 MHz | 25.2 / 25.0 / 24.8 / 25.37 MHz | 29.4 / 29.52 / 29.52 / 29.64 MHz |
| Network not found | 74.1 MHz | 25.2 MHz | 29.52 MHz |

If the link stays down for a minute, the Pico switches the video output off for a few seconds, scans again and changes the clock if the network moved. It repeats this every 10 minutes while the link is down. The Feather has no Wi-Fi and always uses the first clock.

## Flash

1. Hold the BOOTSEL button and plug the board into a computer.
2. Copy the `.uf2` file to the drive named `RP2350`.

## Settings menu

1. Open the board's USB serial port in a terminal program, for example `picocom /dev/ttyACM0`.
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
| Hostname | The name the clock gives the DHCP server, for example for the router's client list. Letters, digits and hyphens, up to 32 characters. Empty: `PicoW` |
| DHCP | On: the clock gets its addresses from the network, and the three entries below show the addresses in use, read only. Off: the three entries are fixed addresses. Switching DHCP off copies the addresses in use into them. Enter switches it on or off |
| IP address | Without DHCP: the clock's IPv4 address and prefix length (CIDR), for example `192.168.1.20/24`. Required |
| Gateway | Without DHCP: the router. Required |
| DNS server | Without DHCP: optional. It must be set if the NTP server is a name, not an address |
| NTP server | Time server |
| Config secret | 8 to 24 characters. Empty: settings over the network are off. See [Settings over the network](#settings-over-the-network) |
| Time zone | One of 50 named zones, or a custom POSIX rule |
| Re-sync interval | 15 to 86400 seconds. On the Feather: how often a GPS fix re-syncs the clock |
| Maximum sync age | 75 to 2592000 seconds, at least the re-sync interval + 60 |
| Blink LED | On: the board LED flashes for 0.1 s at the start of each second. Enter switches it on or off |
| Clock layout | `digital`: big digits. `face`: a clock face with hands, followed by the date, time zone and status. `face-digits`: `face` with small digits above the date. `face-mirrored` and `face-digits-mirrored`: the same with the face and the text swapped. Enter picks the next layout |
| Face style | The look of the clock face in the face layouts. `classic`: hour and minute marks. `numbers`: the numbers 1 to 12. `station`: flat bars and hands, with a disc on the second hand, like a railway clock. `minimal`: only a dot for each hour. Enter picks the next style |
| Digit style | The look of the digits. `square`: seven plain bars. `soft`: the square bars with round ends and corners. `pointed`: seven bars with pointed ends and small gaps, like an LED display. `rounded`: curved numerals drawn with a round pen, like the `smooth` text font. Enter picks the next style |
| Text font | The font of the date, time zone, label and title. `pixel`: blocky 5x7 letters. `dots`: the 5x7 letters as round dots, like an LED matrix. `smooth`: round strokes with clean curves and diagonals. `italic`: the smooth strokes, slanted to the right. All have the same size. Enter picks the next font |
| Colour | The colour of the lit pixels: `grey` (default), `red`, `green`, `blue`, `yellow`, `cyan`, `magenta` or `black`. All colours are at half brightness. Enter picks the next colour |
| Background | The colour of the dark pixels: `black` (default), `grey`, `red`, `green`, `blue`, `yellow`, `cyan` or `magenta`. Enter picks the next colour |
| Rotation | Turns the picture by 0, 90, 180 or 270 degrees clockwise, for a monitor on its side or upside down. At 90 and 270 degrees the face and the text stack instead of sitting side by side. Enter picks the next step |
| Pixel shift | On: the picture moves once a minute, so LCD and OLED screens do not keep a ghost image (burn-in). Each move is the width of the thickest digit or letter stroke, for example 22 pixels for the big digits at 720p. See [Pixel shift](#pixel-shift). Enter switches it on or off |
| Screen flash | `off`, or every 1, 5, 10, 15, 30 or 60 minutes. The picture then shows inverted, black on white, for 0.2 s at the start of each interval. The intervals count from the full hour in local time, so 15 minutes flashes at :00, :15, :30 and :45. Enter picks the next step |
| Display detect | On: the video output goes off while no display is connected, read from the HDMI hot plug detect (HPD) line on GPIO11. The Feather's adapter has this wiring built in, so it is on by default there. The Pico 2 W needs [extra wiring](#optional-display-detect), so it is off by default. Enter switches it on or off |
| Title | Up to 32 characters, shown above the time. The screen knows the letters A to Z and a to z, the digits and `- / _ + :`; other characters show as a gap. The tails of g, j, p, q and y reach a little below the line. Empty: no title |
| Date and time | Sets the clock by hand |
| Save and reboot | Saves the settings and restarts the clock |
| Quit without saving | Drops the changes |
| Enter flash mode (BOOTSEL) | Drops the changes and restarts the board in flash mode, as if BOOTSEL were held at power-on. The board then shows up as the USB drive `RP2350`; copy a `.uf2` file to it to install new firmware |

The Feather has no Wi-Fi, so its menu does not show the Wi-Fi SSID, Wi-Fi password, Hostname, DHCP, IP address, Gateway, DNS server, NTP server, Config secret and Maximum sync age entries.

The settings survive power cycles and firmware updates.

### Pixel shift

With "Pixel shift" on, the picture moves to the next of 9 positions once a minute, counted from power-on. After 9 minutes it starts over. The positions form a 3x3 grid around the normal position, visited clockwise:

| Minute | Direction |
|---|---|
| 0 | None: the normal position |
| 1 | Right |
| 2 | Down and right |
| 3 | Down |
| 4 | Down and left |
| 5 | Left |
| 6 | Up and left |
| 7 | Up |
| 8 | Up and right |

The directions are those of the monitor's panel, also when the picture is rotated.

Each step is the width of the thickest digit or letter stroke in the layout, so a stroke moves fully off the pixels it covered. The clock hands do not count, because they move anyway. Steps in pixels:

| Layout | 1280x720 | 800x480 | 640x480 |
|---|---|---|---|
| `digital`, landscape | 22 | 15 | 12 |
| `digital`, portrait | 16 | 10 | 10 |
| `face-digits`, `face-digits-mirrored` | 14 | 8 | 6 |
| `face`, `face-mirrored` | 7 | 5 | 3 |

### Settings over the network

On the Pico 2 W, `clockctl.sh` shows the same menu over the network, once a config secret is set. It runs on macOS and Linux and needs `bash`, `nc` and `openssl`:

```sh
./clockctl.sh CLOCK_ADDRESS
```

Replace `CLOCK_ADDRESS` with the clock's IP address. The script asks for the config secret, or reads it from the variable `CLOCK_SECRET`. The keys work as in the USB menu. Text values are typed on a line of their own; Enter alone keeps the old value. "Save and reboot" sends the changes, and the clock saves them and restarts. The script does not set the date and time.

How it works: the clock listens on UDP port 7023. Each request needs a fresh one-time number (nonce) from the clock and an HMAC-SHA256 signature made with the config secret. A wrong secret uses up the nonce. The settings travel unencrypted, except the passwords, which the clock never sends. Use a long random secret: someone who records a request can try to guess the secret offline.

### Set the time by hand

Choose "Date and time" and enter the local time as `YYYY-MM-DD HH:MM:SS`. The time applies at once, in the time zone now in use.

- **Pico 2 W:** the time is lost at power off. The next NTP sync replaces it.
- **Feather:** the time is also written to the RTC, if present. The next GPS fix replaces it.

### Set the time from a computer

To copy the date and time of the computer the board is plugged into, run:

```sh
./set_time.sh [SERIAL]
```

With several boards, `SERIAL` picks one: part of its USB serial number, as shown in `/dev/serial/by-id/`. For a board on another computer:

```sh
ssh root@HOST sh -s -- [SERIAL] < set_time.sh
```

The script uses a serial command that works while the menu is closed: `T` and the Unix time in UTC, with an optional fraction, then Enter. For example `T1764783000.25`. The board answers `time set`, or an error line. Any other character after the `T` cancels the command and opens the menu.

## How the time propagates

Each sync stores the UTC time and the timer value at the same moment. Between syncs, the clock counts on from there with the RP2350's microsecond timer.

![How the time propagates: every sync stores the UTC time and the timer value, the main loop adds the time passed and draws each new second; on the Pico 2 W the status moves between NOT SYNCHRONIZED, NORMAL and STALE; on the Feather the time source moves from RTC, NONE, GPS CLOCK or MANUAL to GPS at a fix, and to GPS LOST without a fix for 3 s](docs/time-propagation.svg)

## Feather time sources

The Feather picks its time in this order:

1. **At start:** the RTC, if it has a valid time.
2. **Without that:** the GPS module's own clock, until the first fix. It needs the coin cell in the GPS wing and one earlier fix.
3. **GPS fix:** syncs the clock at the first fix, after each re-sync interval, and when the clock is more than 0.5 s off.

Each GPS sync and each time set by hand is written to the RTC. Without a coin cell, the RTC keeps the time over a reboot but not over a power cut.

The GPS needs a view of the sky. The first fix can take several minutes.

## Status

### Pico 2 W

| Screen | Meaning |
|---|---|
| No label | The time is fresh |
| `STALE` | Wi-Fi is down, or a re-sync is overdue |
| `NOT SYNCHRONIZED` with `--:--:--` | No time yet |
| `NOT SYNCHRONIZED` with a time | The last sync is older than the maximum sync age |

A time set by hand counts as a sync. Without Wi-Fi, the label shows `STALE`.

### Feather

The label shows the time source and the time of the last GPS fix, in local time. A fix from an earlier day shows with its date. While the GPS has a fix, the label also shows the position.

| Screen | Meaning |
|---|---|
| `GPS  52.5200N 13.4050E` | The GPS has a fix and the clock follows it |
| `GPS LOST  LAST FIX 14:02:11` | The fix was lost; the clock runs on from the last fix |
| `RTC  LAST GPS FIX …` | The time came from the RTC, or was set by hand (`MANUAL`) |
| `RTC  NO GPS FIX` | Time from the RTC; the GPS sends data but has no fix yet |
| `RTC  NO GPS` | Time from the RTC; no GPS data |
| `GPS CLOCK  NO GPS FIX` | Time from the GPS module's clock, before the first fix |
| `WAITING FOR GPS FIX` | No time yet; the GPS sends data |
| `NOT SYNCHRONIZED` | No time yet and no GPS data |

`MANUAL` takes the place of `RTC` after a time set by hand.

## Limits

- The Blackmagic ATEM Mini Pro does not accept 640×480. Use the 720p mode for it.
- The Feather does not use the GPS PPS (pulse per second) signal. The time comes from the GPS messages. Their delay after the start of the second depends on the module, so set `GPS_NMEA_DELAY_MS` to it for the best accuracy.

## License

Copyright (C) 2026 iiidefix

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR
A PARTICULAR PURPOSE. See the [GNU General Public License](LICENSE) for more details.

If you would like to use pico-hdmi-clock under a different license, contact the author.
