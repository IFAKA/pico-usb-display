// Tiny display API: push pixels to the Mac viewer over USB CDC.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "protocol.h"

void display_init(void);                    // start USB; call once
void display_poll(void);                    // service USB (called by the send/poll functions too)
bool display_connected(void);               // true when the Mac viewer has the port open
void display_set_format(uint8_t fmt);       // PX_FMT_RGB332 (default) or PX_FMT_RGB565
uint8_t display_format(void);
// Send a full frame in the current format (w*h*bpp bytes). Blocks until queued. false = dropped.
bool display_send_frame(const uint8_t *px, uint16_t w, uint16_t h);
// Send only the 8x8 tiles that differ between prev and cur (falls back to a full frame when
// that is smaller, on the first frame and every 60 frames).
bool display_send_frame_delta(const uint8_t *prev, const uint8_t *cur, uint16_t w, uint16_t h);
// Stream a frame in horizontal strips so the game needs no full frame buffer: draw `rows` rows
// (w*rows*bpp bytes) at row y into a small buffer, send, reuse the buffer. Call with last=true for the
// final strip of the frame. Needs no keyframe. Blocks until the strip is queued.
bool display_send_rows(const uint8_t *px, uint16_t y, uint16_t rows, uint16_t w, uint16_t h, bool last);
bool display_send_packed(const uint8_t *px, uint16_t w, uint16_t h);  // whole frame, run-length coded
void display_set_packed(bool on);           // delta frames fall back to the packed frame (not a raw one) when it is smaller
void display_force_keyframe(void);
void display_print(const char *fmt, ...) __attribute__((format(printf, 1, 2)));  // text line to the viewer
uint64_t display_bytes_sent(void);
