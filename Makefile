# Shortcuts for the CMake build. Each board and video mode has its own build
# folder: build/<board>/<video mode>, for example build/pico2_w/1280x720.
#	make                                    Pico 2 W at 720p
#	make VIDEO_MODE=640x480                 Pico 2 W at 640x480
#	make PICO_BOARD=adafruit_feather_rp2350 Feather at 720p
#	make all                                Every board in every video mode
# Pass other CMake options in CMAKE_FLAGS, for example:
#	make CMAKE_FLAGS="-DWIFI_SSID=name -DWIFI_PASSWORD=secret"
# CMake remembers them per build folder until "make clean".
PICO_BOARD ?= pico2_w
VIDEO_MODE ?= 1280x720
CMAKE_FLAGS ?=
JOBS ?= $(shell nproc)
BUILD ?= build/$(PICO_BOARD)/$(VIDEO_MODE)
BOARDS = pico2_w adafruit_feather_rp2350
VIDEO_MODES = 1280x720 800x480 640x480

.PHONY: firmware all clean

# Builds $(BUILD)/pico_hdmi_clock.uf2.
firmware:
ifndef PICO_SDK_PATH
	$(error Set PICO_SDK_PATH to the folder of the Pico SDK)
endif
	cmake -S . -B $(BUILD) -DPICO_BOARD=$(PICO_BOARD) -DVIDEO_MODE=$(VIDEO_MODE) $(CMAKE_FLAGS)
	cmake --build $(BUILD) --parallel $(JOBS)

# Builds the firmware for every board in every video mode. Stops at the first
# failed build.
all:
	@for board in $(BOARDS); do \
		for mode in $(VIDEO_MODES); do \
			$(MAKE) --no-print-directory firmware PICO_BOARD=$$board VIDEO_MODE=$$mode BUILD=build/$$board/$$mode || exit 1; \
		done; \
	done

# Removes all build folders.
clean:
	rm -rf build
