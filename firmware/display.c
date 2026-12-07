#include "display.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "tusb.h"

#define TILE 8
#define KEYFRAME_EVERY 60
#define TX_STALL_US 300000  // host stopped reading: give up on this frame

static uint8_t fmt = PX_FMT_RGB332;
static uint16_t seq;
static uint32_t csum;
static bool need_key = true, was_connected;
static uint64_t bytes_sent;
static uint32_t since_key;

static inline uint32_t bpp(void) { return fmt == PX_FMT_RGB565 ? 2 : 1; }

void display_init(void) { tusb_init(); }
void display_poll(void) { tud_task(); }
bool display_connected(void) {
    tud_task();
    bool c = tud_cdc_connected();
    if (c && !was_connected) need_key = true;
    was_connected = c;
    return c;
}
void display_set_format(uint8_t f) { fmt = f; need_key = true; }
uint8_t display_format(void) { return fmt; }
void display_force_keyframe(void) { need_key = true; }
uint64_t display_bytes_sent(void) { return bytes_sent; }

// Queue n bytes into the CDC FIFO, pumping USB until they fit. Optionally sums them.
static bool tx(const void *data, uint32_t n, bool sum) {
    const uint8_t *p = data;
    uint32_t last = time_us_32();
    while (n) {
        tud_task();
        if (!tud_cdc_connected()) return false;
        uint32_t room = tud_cdc_write_available();
        if (room) {
            uint32_t k = n < room ? n : room;
            if (sum) { uint32_t s = 0; for (uint32_t i = 0; i < k; i++) s += p[i]; csum += s; }
            tud_cdc_write(p, k);
            p += k; n -= k; bytes_sent += k;
            last = time_us_32();
        } else if (time_us_32() - last > TX_STALL_US) {
            return false;
        }
    }
    return true;
}

static bool send_header(uint8_t type, uint16_t w, uint16_t h, uint32_t len, uint16_t flags) {
    px_header_t hd = {.magic = {PX_MAGIC0, PX_MAGIC1, PX_MAGIC2, PX_MAGIC3}, .type = type, .fmt = fmt,
                      .w = w, .h = h, .seq = seq++, .payload_len = len, .reserved = flags};
    uint32_t s = 0;
    for (int i = 0; i < 16; i++) s += ((uint8_t *)&hd)[i];
    hd.hdr_check = (uint16_t)(s ^ 0x5A5A);
    csum = 0;
    return tx(&hd, sizeof hd, false);
}
static bool send_trailer(void) { uint32_t c = csum; return tx(&c, 4, false); }

static bool fail(void) { need_key = true; return false; }

bool display_send_frame(const uint8_t *px, uint16_t w, uint16_t h) {
    if (!display_connected()) return false;
    uint32_t len = (uint32_t)w * h * bpp();
    if (!send_header(PX_TYPE_FULL, w, h, len, 0) || !tx(px, len, true) || !send_trailer()) return fail();
    tud_cdc_write_flush();
    need_key = false; since_key = 0;
    return true;
}

bool display_send_rows(const uint8_t *px, uint16_t y, uint16_t rows, uint16_t w, uint16_t h, bool last) {
    if (!display_connected() || y + rows > h) return false;
    uint32_t n = (uint32_t)w * rows * bpp();
    uint16_t r[4] = {0, y, w, rows};
    if (!send_header(PX_TYPE_ROWS, w, h, 8 + n, last ? PX_FLAG_FRAME_END : 0) || !tx(r, 8, true) || !tx(px, n, true) ||
        !send_trailer())
        return false;
    tud_cdc_write_flush();
    return true;
}


// ---- packed frames: run-length coding in pixels, see protocol.h ----
static bool packed_on;
void display_set_packed(bool on) { packed_on = on; }
static uint8_t pk[320 * 240 * 2 + 4096];
static const uint8_t zero_row[320 * 2];

// Encodes into pk, returns the byte count (0 if the frame is too big for pk).
static uint32_t pack(const uint8_t *px, uint16_t w, uint16_t h) {
    const uint32_t P = bpp(), N = (uint32_t)w * h, cap = w < 64 ? w : 64;
    if (w > 320 || N * P + N / 64 + 64 > sizeof pk) return 0;
#define PIX(i) (px + (size_t)(i) * P)
#define ABOVE(i) ((i) < w ? zero_row : PIX((i) - w))
#define EQ_A(i) (!memcmp(PIX(i), ABOVE(i), P))
#define EQ_N(i) ((i) + 1 < N && !memcmp(PIX(i), PIX((i) + 1), P))
    uint32_t o = 0, i = 0;
    while (i < N) {
        uint32_t a = 0, r = 1;
        while (i + a < N && a < cap && EQ_A(i + a)) a++;
        while (i + r < N && r < 65 && !memcmp(PIX(i), PIX(i + r), P)) r++;
        if (a >= 2 && a >= r) { pk[o++] = (uint8_t)(0x80 | (a - 1)); i += a; }
        else if (r >= 2) { pk[o++] = (uint8_t)(0x40 | (r - 2)); memcpy(pk + o, PIX(i), P); o += P; i += r; }
        else {
            uint32_t j = i + 1;
            while (j < N && j - i < 64 && !((EQ_A(j) && j + 1 < N && EQ_A(j + 1)) || (EQ_N(j) ))) j++;
            uint32_t n = j - i;
            pk[o++] = (uint8_t)(n - 1);
            memcpy(pk + o, PIX(i), n * P); o += n * P; i = j;
        }
    }
    return o;
}

static bool send_packed_buf(uint32_t o, uint16_t w, uint16_t h) {
    if (!send_header(PX_TYPE_PACKED, w, h, o, 0) || !tx(pk, o, true) || !send_trailer()) return fail();
    tud_cdc_write_flush();
    need_key = false; since_key = 0;
    return true;
}

bool display_send_packed(const uint8_t *px, uint16_t w, uint16_t h) {
    if (!display_connected()) return false;
    uint32_t o = pack(px, w, h);
    return o ? send_packed_buf(o, w, h) : display_send_frame(px, w, h);
}

typedef struct { uint16_t x, y, w, h; } rect_t;
#define MAX_RECTS 1024
static rect_t rects[MAX_RECTS];

static bool tile_differs(const uint8_t *a, const uint8_t *b, uint16_t w, uint16_t h, int tx_, int ty_) {
    uint32_t stride = (uint32_t)w * bpp();
    int x0 = tx_ * TILE, y0 = ty_ * TILE;
    int tw = (x0 + TILE > w ? w - x0 : TILE), th = (y0 + TILE > h ? h - y0 : TILE);
    for (int r = 0; r < th; r++) {
        uint32_t o = (uint32_t)(y0 + r) * stride + (uint32_t)x0 * bpp();
        if (memcmp(a + o, b + o, (uint32_t)tw * bpp())) return true;
    }
    return false;
}

bool display_send_frame_delta(const uint8_t *prev, const uint8_t *cur, uint16_t w, uint16_t h) {
    if (!display_connected()) return false;
    if (need_key || ++since_key >= KEYFRAME_EVERY) return packed_on ? display_send_packed(cur, w, h) : display_send_frame(cur, w, h);

    // Pass 1: find changed tiles, merge horizontal runs into rectangles.
    int cols = (w + TILE - 1) / TILE, rows = (h + TILE - 1) / TILE, n = 0;
    uint32_t len = 0;
    for (int ty = 0; ty < rows; ty++) {
        int tx_ = 0;
        while (tx_ < cols) {
            if (!tile_differs(prev, cur, w, h, tx_, ty)) { tx_++; continue; }
            int start = tx_;
            while (tx_ < cols && tile_differs(prev, cur, w, h, tx_, ty)) tx_++;
            if (n == MAX_RECTS) return packed_on ? display_send_packed(cur, w, h) : display_send_frame(cur, w, h);
            rect_t r = {(uint16_t)(start * TILE), (uint16_t)(ty * TILE), 0, 0};
            r.w = (uint16_t)(tx_ * TILE > w ? w - r.x : (tx_ - start) * TILE);
            r.h = (uint16_t)(r.y + TILE > h ? h - r.y : TILE);
            rects[n++] = r;
            len += 8 + (uint32_t)r.w * r.h * bpp();
        }
    }
    if (packed_on && len >= (uint32_t)w * h * bpp() / 8) {  // big change: the packed frame may be smaller
        uint32_t o = pack(cur, w, h);
        if (o && o < len) return send_packed_buf(o, w, h);
    }
    if (len >= (uint32_t)w * h * bpp()) return display_send_frame(cur, w, h);

    // Pass 2: stream them.
    if (!send_header(PX_TYPE_DELTA, w, h, len, 0)) return fail();
    uint32_t stride = (uint32_t)w * bpp();
    for (int i = 0; i < n; i++) {
        rect_t r = rects[i];
        if (!tx(&r, 8, true)) return fail();
        for (int row = 0; row < r.h; row++)
            if (!tx(cur + (uint32_t)(r.y + row) * stride + (uint32_t)r.x * bpp(), (uint32_t)r.w * bpp(), true))
                return fail();
    }
    if (!send_trailer()) return fail();
    tud_cdc_write_flush();
    return true;
}

void display_print(const char *f, ...) {
    char line[160];
    va_list ap;
    va_start(ap, f);
    int n = vsnprintf(line, sizeof line - 1, f, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof line - 2) n = sizeof line - 2;
    line[n++] = '\n';
    if (display_connected()) { tx(line, (uint32_t)n, false); tud_cdc_write_flush(); }
}
