# Shortcuts for the CMake build. Pass CMake options in CMAKE_FLAGS, for example:
#	make CMAKE_FLAGS="-DWIFI_SSID=name -DWIFI_PASSWORD=secret"
# CMake remembers them until "make clean".
CMAKE_FLAGS ?=
JOBS ?= $(shell nproc)
# Use one build folder per board, for example:
#	make BUILD=build/feather CMAKE_FLAGS="-DPICO_BOARD=adafruit_feather_rp2350"
BUILD ?= build

.PHONY: all test clean

# Builds build/pico_hdmi_clock.uf2.
all:
ifndef PICO_SDK_PATH
	$(error Set PICO_SDK_PATH to the folder of the Pico SDK)
endif
	cmake -S . -B $(BUILD) $(CMAKE_FLAGS)
	cmake --build $(BUILD) --parallel $(JOBS)

# Runs the tests that need no hardware.
test:
	test/host/run.sh

clean:
	rm -rf build
