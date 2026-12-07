#!/bin/sh
# Copy the firmware to the Pico. If it already runs this firmware it is rebooted into BOOTSEL by itself
# (port opened at 1200 baud); otherwise hold BOOTSEL while plugging in USB.
cd "$(dirname "$0")" || exit 1
UF2=firmware/build/pico_usb_display.uf2
[ -f "$UF2" ] || ./build.sh || exit 1
if [ ! -d /Volumes/RP2350 ]; then
  P=$(ls /dev/cu.usbmodem* 2>/dev/null | head -1)
  if [ -n "$P" ]; then
    echo "rebooting $P into BOOTSEL..."
    .venv/bin/python -c "import serial,sys;serial.Serial(sys.argv[1],1200).close()" "$P" 2>/dev/null
  fi
  for i in $(seq 1 20); do [ -d /Volumes/RP2350 ] && break; sleep 0.5; done
fi
[ -d /Volumes/RP2350 ] || { echo "No RP2350 drive. Unplug the Pico, hold BOOTSEL, plug in USB, release, rerun."; exit 1; }
cp "$UF2" /Volumes/RP2350/ && echo "flashed. The drive disappears and the Pico restarts."
