cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico2_w)

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(pico_hdmi_clock C CXX ASM)
pico_sdk_init()

add_executable(pico_hdmi_clock
	src/config.c
	src/draw.c
	src/main.c
	src/menu.c
	src/net.c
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
	pico_cyw43_arch_lwip_poll
	pico_flash
	pico_lwip_sntp
	pico_multicore
	pico_stdlib
)

# USB serial for the log. The port resets the board into BOOT mode at 1200 baud,
# which test/flash_remote.sh uses. GP12 to GP19 belong to video, so no UART.
pico_enable_stdio_usb(pico_hdmi_clock 1)
pico_enable_stdio_uart(pico_hdmi_clock 0)

pico_add_extra_outputs(pico_hdmi_clock)
