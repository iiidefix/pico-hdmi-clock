cmake_minimum_required(VERSION 3.13)

# pico2_w (Pico 2 W with Wi-Fi, DVI Sock) or adafruit_feather_rp2350 (GPS and
# RTC FeatherWings, FPC adapter).
set(PICO_BOARD pico2_w CACHE STRING "Board")

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(pico_hdmi_clock C CXX ASM)
pico_sdk_init()

add_executable(pico_hdmi_clock
	src/clocks.c
	src/config.c
	src/draw.c
	src/main.c
	src/menu.c
	src/timekeep.c
	src/video.c
	src/zones.c
)

target_include_directories(pico_hdmi_clock PRIVATE src)

# Default settings. The USB serial menu overrides them and keeps its own values in
# flash. Pass them as CMake variables, for example -DNTP_SERVER=time.example.org.
# A Wi-Fi password given here ends up in build/CMakeCache.txt.
set(WIFI_SSID "" CACHE STRING "Default Wi-Fi network name (empty: set it in the menu)")
set(WIFI_PASSWORD "" CACHE STRING "Default Wi-Fi password")
set(NTP_SERVER "pool.ntp.org" CACHE STRING "NTP server name")
set(TZ_RULE "UTC" CACHE STRING "Time zone: a name from src/zones.c or a POSIX rule")
set(RESYNC_INTERVAL_S 3600 CACHE STRING "Seconds between NTP syncs")
set(MAX_SYNC_AGE_S 86400 CACHE STRING "Seconds after which the last sync counts as lost")
target_compile_definitions(pico_hdmi_clock PRIVATE
	WIFI_SSID="${WIFI_SSID}"
	WIFI_PASSWORD="${WIFI_PASSWORD}"
	NTP_SERVER="${NTP_SERVER}"
	TZ_RULE="${TZ_RULE}"
	RESYNC_INTERVAL_S=${RESYNC_INTERVAL_S}
	MAX_SYNC_AGE_S=${MAX_SYNC_AGE_S}
)

target_link_libraries(pico_hdmi_clock PRIVATE
	hardware_dma
	hardware_vreg
	hardware_watchdog
	pico_flash
	pico_multicore
	pico_stdlib
)

# Video: 640x480 DVI, 800x480 for small HDMI displays, or 720p50 HDMI for the
# ATEM. The Feather uses 720p50 by default.
if(PICO_BOARD STREQUAL "pico2_w")
	set(VIDEO_MODE_DEFAULT 640x480)
else()
	set(VIDEO_MODE_DEFAULT 1280x720)
endif()
set(VIDEO_MODE ${VIDEO_MODE_DEFAULT} CACHE STRING "Video mode: 640x480, 800x480 or 1280x720")
set_property(CACHE VIDEO_MODE PROPERTY STRINGS 640x480 800x480 1280x720)
if(VIDEO_MODE STREQUAL "1280x720")
	target_sources(pico_hdmi_clock PRIVATE src/video_720p.c)
	target_compile_definitions(pico_hdmi_clock PRIVATE VIDEO_720P=1)
elseif(VIDEO_MODE STREQUAL "800x480")
	target_sources(pico_hdmi_clock PRIVATE src/video_dvi.c)
	target_compile_definitions(pico_hdmi_clock PRIVATE VIDEO_800X480=1)
elseif(VIDEO_MODE STREQUAL "640x480")
	target_sources(pico_hdmi_clock PRIVATE src/video_dvi.c)
else()
	message(FATAL_ERROR "VIDEO_MODE must be 640x480, 800x480 or 1280x720")
endif()

if(PICO_BOARD STREQUAL "pico2_w")
	# Time from NTP over Wi-Fi.
	target_sources(pico_hdmi_clock PRIVATE src/net.c src/remote.c)
	target_link_libraries(pico_hdmi_clock PRIVATE pico_cyw43_arch_lwip_poll pico_lwip_sntp pico_rand pico_sha256)
	if(NOT VIDEO_MODE STREQUAL "640x480")
		# The Wi-Fi chip bus clock: at 720p 185 MHz / 3 = 62 MHz PIO clock. The
		# default divider 2 gives 93 MHz, which is too fast. At 800x480 the
		# divider 2 would give 74 MHz; 3 gives 49 MHz.
		target_compile_definitions(pico_hdmi_clock PRIVATE CYW43_PIO_CLOCK_DIV_INT=3)
	endif()
else()
	# No Wi-Fi chip: time from the Ultimate GPS FeatherWing and the PCF8523 RTC on
	# the Adalogger FeatherWing, or set in the serial menu.
	set(GPS_NMEA_DELAY_MS 0 CACHE STRING "Delay from the start of the second to the GPS RMC sentence")
	target_sources(pico_hdmi_clock PRIVATE src/gps.c src/net_gps.c src/rtc.c)
	target_compile_definitions(pico_hdmi_clock PRIVATE TIME_FROM_GPS=1 GPS_NMEA_DELAY_MS=${GPS_NMEA_DELAY_MS})
	target_link_libraries(pico_hdmi_clock PRIVATE hardware_i2c hardware_uart)
endif()

# USB serial for the log. The port resets the board into BOOT mode at 1200 baud.
# GP12 to GP19 belong to video, so no UART.
pico_enable_stdio_usb(pico_hdmi_clock 1)
pico_enable_stdio_uart(pico_hdmi_clock 0)

pico_add_extra_outputs(pico_hdmi_clock)
