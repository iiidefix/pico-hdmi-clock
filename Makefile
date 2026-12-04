# Shortcuts for the CMake build. Each board and video mode has its own build
# folder: build/<board>/<video mode>, for example build/pico2_w/1280x720.
#	make                                    Pico 2 W at 720p
#	make VIDEO_MODE=640x480                 Pico 2 W at 640x480
#	make PICO_BOARD=adafruit_feather_rp2350 Feather at 720p
# Pass other CMake options in CMAKE_FLAGS, for example:
#	make CMAKE_FLAGS="-DWIFI_SSID=name -DWIFI_PASSWORD=secret"
# CMake remembers them per build folder until "make clean".
PICO_BOARD ?= pico2_w
VIDEO_MODE ?= 1280x720
CMAKE_FLAGS ?=
JOBS ?= $(shell nproc)
BUILD ?= build/$(PICO_BOARD)/$(VIDEO_MODE)

.PHONY: all clean

# Builds $(BUILD)/pico_hdmi_clock.uf2.
all:
ifndef PICO_SDK_PATH
	$(error Set PICO_SDK_PATH to the folder of the Pico SDK)
endif
	cmake -S . -B $(BUILD) -DPICO_BOARD=$(PICO_BOARD) -DVIDEO_MODE=$(VIDEO_MODE) $(CMAKE_FLAGS)
	cmake --build $(BUILD) --parallel $(JOBS)

# Removes all build folders.
clean:
	rm -rf build
