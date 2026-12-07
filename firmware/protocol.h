// Wire protocol shared by firmware and host/pdlink.py. Keep both in sync.
#pragma once
#include <stdint.h>

// ---- Pico -> Mac: frame packet = header (20 B) + payload + trailer (4 B) ----
// Anything between packets is plain ASCII text (log lines ending in '\n').
#define PX_MAGIC0 'P'
#define PX_MAGIC1 'X'
#define PX_MAGIC2 'F'
#define PX_MAGIC3 '1'

enum { PX_TYPE_FULL = 0, PX_TYPE_DELTA = 1, PX_TYPE_ROWS = 2, PX_TYPE_PACKED = 3 };
// PACKED = a whole frame, run-length coded in pixels (control byte, top 2 bits = kind, low 6 bits = n-1):
//   00 literal: n pixels follow   01 repeat: the next pixel, n+1 times   10 copy: n pixels from the row above (row -1 is black)
#define PX_FLAG_FRAME_END 1  // in 'reserved': last strip of a frame (ROWS packets)
enum { PX_FMT_RGB332 = 0, PX_FMT_RGB565 = 1 };  // 1 and 2 bytes/pixel (565 little endian)

typedef struct __attribute__((packed)) {
    uint8_t  magic[4];     // "PXF1"
    uint8_t  type;         // PX_TYPE_*
    uint8_t  fmt;          // PX_FMT_*
    uint16_t w, h;         // full frame size (also for delta packets)
    uint16_t seq;          // frame counter, wraps
    uint32_t payload_len;  // bytes between header and trailer
    uint16_t hdr_check;    // (sum of header bytes 0..15) ^ 0x5A5A
    uint16_t reserved;     // PX_FLAG_*
} px_header_t;  // hdr_check covers bytes 0..15 only             // 20 bytes
// Payload FULL : w*h*bpp pixel bytes, row-major.
// Payload DELTA: repeated { u16 x, y, w, h; w*h*bpp pixel bytes } rectangles.
// Payload ROWS : one rectangle {0, y, w, rows, pixels}; needs no keyframe and no full frame buffer on the Pico.
// Trailer: u32 little endian = sum of all payload bytes mod 2^32.

// ---- Mac -> Pico: fixed 4-byte messages ----
#define IN_SYNC 0xA5
enum { IN_KIND_KEY = 1, IN_KIND_CMD = 2, IN_KIND_HID = 3, IN_KIND_MOUSE = 4, IN_KIND_MBTN = 5, IN_KIND_WHEEL = 6 };
// HID: code = USB HID key number (= SDL scancode), value 1/0.  MOUSE: code = dx, value = dy (int8 each, since the last message).
// MBTN: code 0 left, 1 right, 2 middle, value 1/0.  WHEEL: code = notches (int8, + is up).
// message = { IN_SYNC, kind, code, value }
//   KEY: code = KEY_*, value = 1 down / 0 up
//   CMD: code = CMD_*, value = argument
enum { PXK_W = 1, PXK_A, PXK_S, PXK_D, PXK_UP, PXK_DOWN, PXK_LEFT, PXK_RIGHT, PXK_SPACE, PXK_ENTER, PXK_Z, PXK_X, PXK_K, PXK_J, PXK_Q, PXK_E };
enum { CMD_DEMO = 1, CMD_FORMAT = 2, CMD_SIZE = 3, CMD_DELTA = 4 };
// CMD_DEMO: 0 text, 1 static bars, 2 moving pattern, 3 key-controlled square, 4 bouncing sprite
// CMD_FORMAT: 0 RGB332, 1 RGB565.  CMD_SIZE: 0 = 240x135, 1 = 320x240.  CMD_DELTA: 0/1.
