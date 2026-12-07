#!/bin/sh
# Build LIGHTKEEP (read only from its repo) with the bridge host: firmware/build-sim/lk_sim
set -e
LK=${LIGHTKEEP:-/Users/faka/code/mine/games/console/lightkeep}
C=${CONSOLE:-/Users/faka/code/mine/games/console/console-core}
cd "$(dirname "$0")/firmware"
mkdir -p build-sim
cc -O2 -std=c11 -Wall -Wno-unused-parameter -fno-common -DGAME_STRIPS -DWINDOW_TITLE='"LIGHTKEEP"' \
  -I"$C/include" -I"$C/core" -I"$C/hal" -I"$LK/src" -I sim -I . \
  -o build-sim/lk_sim sim/hal_bridge.c display.c input.c sim/sim_usb.c \
  "$C/core/gfx.c" "$C/core/budget.c" "$C/core/runner.c" "$LK"/src/*.c -lm
echo "built firmware/build-sim/lk_sim"
