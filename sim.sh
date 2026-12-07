#!/bin/sh
# Build the REAL firmware C code for the Mac (USB replaced by a virtual serial port): firmware/build-sim/pico_sim
set -e
cd "$(dirname "$0")/firmware"
mkdir -p build-sim
cc -O2 -Wall -Wextra -Wno-unused-parameter -I sim -I . -o build-sim/pico_sim main.c display.c input.c gfx.c sim/sim_usb.c -lm
echo "built firmware/build-sim/pico_sim"
