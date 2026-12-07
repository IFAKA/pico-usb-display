#!/bin/sh
# Build firmware/build/pico_usb_display.uf2
set -e
cd "$(dirname "$0")"
export PICO_SDK_PATH="${PICO_SDK_PATH:-$HOME/pico-sdk}"
TC="$HOME/toolchains/arm-gnu-14.3/arm-gnu-toolchain-14.3.rel1-darwin-arm64-arm-none-eabi/bin"
export PATH="$TC:$PATH"
cmake -S firmware -B firmware/build -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build firmware/build 2>&1 | grep -E "warning|error|Error|Linking|\.uf2" || true
ls -l firmware/build/pico_usb_display.uf2
arm-none-eabi-size firmware/build/pico_usb_display.elf
