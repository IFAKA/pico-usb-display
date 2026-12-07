# Pico 2 USB Display Bridge: stream frames from a Raspberry Pi Pico 2 (RP2350) to a Mac over USB

> Run game logic and rendering on a **Raspberry Pi Pico 2 W (RP2350)**. Show the pixels on your Mac and send key
> presses back, over one USB cable. C firmware (pico-sdk + TinyUSB CDC) and a Python viewer (pygame + pyserial).
> No extra hardware, no Wi-Fi, no display wiring.

**Keywords:** Raspberry Pi Pico 2, RP2350, pico-sdk, TinyUSB, USB CDC serial, USB display, framebuffer streaming,
remote display, delta frames, RGB332, RGB565, pygame, pyserial, macOS, embedded game development.

The Pico does all the work (game logic + drawing). The Mac only shows pixels and sends key presses.
Only a Pico 2 WH and a USB **data** cable. USB is CDC serial (full speed, 12 Mbit/s).

```
Pico (C, pico-sdk, TinyUSB CDC)  --frames-->  Mac (Python, pygame, pyserial)
                                 <--keys----
```

## Is my cable a data cable?
Plug the Pico in **while holding BOOTSEL**. A drive named **RP2350** must appear in Finder (Pico 2 uses
`RP2350`, not `RPI-RP2`). If nothing appears, or the Pico lights up but no drive shows, the cable is
charge-only: use another one. Check the same from the terminal: `ls /Volumes`.

## Install (once)
```sh
./setup.sh     # Python 3.13 venv + pygame + pyserial + numpy (pygame has no wheel for Python 3.15)
```
Firmware build needs the Arm toolchain with newlib. The Homebrew `arm-none-eabi-gcc` has no C library
(`nosys.specs` missing), so `build.sh` uses Arm GNU Toolchain 14.3 from
`~/toolchains/arm-gnu-14.3/` (download: developer.arm.com, `arm-gnu-toolchain-14.3.rel1-darwin-arm64-arm-none-eabi.tar.xz`)
and the SDK at `~/pico-sdk` (v2.2.0). cmake/ninja come from Homebrew. picotool is fetched by the SDK.

## Build
```sh
./build.sh     # -> firmware/build/pico_usb_display.uf2   (RAM: 323 KB of 520 KB)
./test.sh      # offline parser/resync tests (no Pico needed)
```

## Flash
First time: unplug the Pico, **hold BOOTSEL while plugging in USB**, release. Then:
```sh
./flash.sh     # copies the .uf2 to /Volumes/RP2350; the Pico restarts by itself
```
Later flashes need no button: `./flash.sh` opens the Pico's serial port at 1200 baud, which reboots it into BOOTSEL.

## Run and what you should see
| Milestone | Command | You should see |
|---|---|---|
| 1 text | `./run.sh m1` | `waiting for the Pico...` then `hello from pico2, uptime N s` once per second |
| 2 static frame | `./run.sh m2` | window with 8 colour bars, a grey ramp and the text `240X135 RGB332`; title shows fps + MB/s |
| 3 animation | `./run.sh m3` | full-screen moving diagonal colour pattern; **measured** fps and MB/s in the window title |
| 4 keys | `./run.sh m4` | dark grid; a yellow square moves with W A S D / arrows, Space changes colour, Enter resets |
| 5 benchmark | `./run.sh m5` (close any viewer first) | prints a table, writes `BENCH_RESULTS.md` (~100 s) |
| 6 delta frames | `./run.sh m6` (add `--fmt 16`, `--size 320x240` as wanted) | bouncing sprite scene sent as changed rectangles; compare title fps with `./run.sh --demo 4` (full frames) |
| 7 API | see below | |

Esc closes the viewer. Unplug/replug is handled: the viewer reconnects by itself. The port is
`/dev/cu.usbmodem*`; pass `--port` if you have several.

## Try it with no Pico, using the REAL firmware code (simulator)
`./run.sh sim 3` compiles the real firmware C files (`main.c`, `display.c`, `input.c`, `gfx.c`) for the Mac, with USB
replaced by a virtual serial port (`firmware/sim/`), and opens the real viewer on it. Demos 1-5 and `--fmt 16 --size 320x240 --delta` work.
The link is throttled to an **assumed** 1 MB/s (`PICO_SIM_MBPS`), so fps here is a rehearsal, **not a measurement**; the CPU is the Mac's, not the Pico's.
It exercises the real packet, delta, strip and key code. It cannot test USB, the descriptors or Pico timing.

## Try it with a Python fake Pico
`./run.sh fake 3` runs the real viewer against `host/fake_pico.py`, a fake Pico that speaks the same protocol
(demos 1-4, keys, delta; add `--fmt 16 --size 320x240 --delta`). Its fps/MB/s come from your Mac, **not from USB**; never quote them.

## Measured results
**NOT MEASURED YET.** No Pico was connected when this was written. Run `./run.sh m5`; it measures
(a) 240x135 16-bit, (b) 240x135 8-bit, (c) 320x240 8-bit, plus full vs delta for the sprite scene, and
writes the table to `BENCH_RESULTS.md`. Paste it here. Do not trust any number that is not in that file.
The bench reads headless (no drawing), so the viewer window can show a lower fps than the table if drawing is the limit.

## Protocol (`firmware/protocol.h`, `host/pdlink.py`)
- Pico -> Mac: `"PXF1"`, type (full/delta), format (RGB332/RGB565), w, h, seq, payload length, header checksum
  (20 bytes), payload, 32-bit payload byte-sum. Text lines (`\n`) may appear between packets.
- Resync: the viewer scans for the magic, validates header checksum + sizes, and checks the payload sum; on any
  mismatch it skips ahead and rescans. Starting mid-stream or a corrupt/truncated packet costs at most that frame
  (tested offline in `host/tests/test_parser.py`). The Pico also gives up on a frame if the host stops reading for 300 ms.
- Delta packets: list of rectangles `{x,y,w,h,pixels}` on an 8x8 tile grid. A full keyframe is sent on connect,
  after any dropped frame, and every 60 frames. A delta that would be larger than a full frame is sent as full.
- ROWS packets (type 2) carry one strip `{0,y,w,rows,pixels}`, need no keyframe, and set a frame-end flag on the last strip. Use them when RAM is too small for a whole frame (`./run.sh fake 5` / demo 5).
- Mac -> Pico: 4 bytes `0xA5, kind, code, value` (kind 1 = key, 2 = command). Keys: W A S D, arrows, space, enter.

## Pico-side API (milestone 7)
`firmware/display.h`, `firmware/input.h` (drawing helpers in `gfx.h`):
```c
display_init();                                   // once
display_set_format(PX_FMT_RGB332 /*or RGB565*/);
display_send_frame(px, w, h);                     // full frame in the current format
display_send_frame_delta(prev, cur, w, h);        // only changed tiles
display_send_rows(strip, y, rows, w, h, last);    // no full frame buffer: stream 16-row strips as you draw them
input_event e; while (input_poll(&e)) { if (e.kind == IN_KIND_KEY) /* e.code = KEY_*, e.value = down */ }
```
`main.c` is the demo that uses it. A game replaces `render()` and keeps this loop.
Command messages (demo/format/size/delta) are only for the demo; a game ignores `IN_KIND_CMD`.

## Limits to expect (calculation, not a measurement)
12 Mbit/s = 1.5 MB/s raw; USB bulk overhead means real throughput is lower. 32 KB/frame (240x135 8-bit) at
1.0 MB/s would be ~30 fps; 16-bit or 320x240 are 2x and 2.4x bigger. Treat these as targets to compare to `BENCH_RESULTS.md`.

## Support

If this project helps you, you can support it on Ko-fi: https://ko-fi.com/zfaka

## Play LIGHTKEEP through the bridge (no Pico needed)

```sh
./run.sh lightkeep
```

The real LIGHTKEEP game code (read from `games/console/lightkeep`, never changed) runs on the Mac with the bridge
firmware code as its screen and input. The controls are the same as the original Mac window build:
click the window to capture the mouse; mouse = look; W A S D = move; Space/Enter = A (jump, OK);
Shift = sneak/back; left click = break, right click = use; wheel or Z / C = hotbar; E or Tab = inventory;
arrows / F / G = D-pad; Esc = pause and frees the mouse (click again to capture); close the window to quit.
Saves live in RAM and are lost when you quit.
Colors: 16-bit by default; `./run.sh lightkeep --fmt 8` uses half the bytes. Whole frames are sent run-length packed (packet type 3), so turning the camera stays near 27 game steps/s in the simulator at the assumed 1 MB/s link (raw frames gave 8).
At the ASSUMED 1 MB/s link the simulator showed about 20 game steps per second (not a real-hardware number).
