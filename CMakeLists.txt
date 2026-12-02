cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico2_w)

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(pico_hdmi_clock C CXX ASM)
pico_sdk_init()

add_executable(pico_hdmi_clock
	src/draw.c
	src/main.c
	src/net.c
	src/timekeep.c
	src/video.c
)

target_include_directories(pico_hdmi_clock PRIVATE src)

# Build-time settings. Pass them as CMake variables, for example
# -DWIFI_SSID=name -DWIFI_PASSWORD=secret. CMake keeps them in build/CMakeCache.txt.
if(NOT WIFI_SSID OR NOT WIFI_PASSWORD)
	message(FATAL_ERROR "Set WIFI_SSID and WIFI_PASSWORD, for example: make CMAKE_FLAGS=\"-DWIFI_SSID=name -DWIFI_PASSWORD=secret\"")
endif()
set(NTP_SERVER "pool.ntp.org" CACHE STRING "NTP server name")
set(TZ_RULE "CET-1CEST,M3.5.0,M10.5.0/3" CACHE STRING "POSIX time zone rule")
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
	pico_cyw43_arch_lwip_poll
	pico_lwip_sntp
	pico_multicore
	pico_stdlib
)

# USB serial for the log. The port resets the board into BOOT mode at 1200 baud,
# which test/flash_remote.sh uses. GP12 to GP19 belong to video, so no UART.
pico_enable_stdio_usb(pico_hdmi_clock 1)
pico_enable_stdio_uart(pico_hdmi_clock 0)

pico_add_extra_outputs(pico_hdmi_clock)
