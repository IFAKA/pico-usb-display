// Display-bridge demo firmware. The Mac viewer picks the demo/format/size with CMD messages.
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "display.h"
#include "input.h"
#include "gfx.h"

#define MAXW 320
#define MAXH 240
static uint8_t fb[2][MAXW * MAXH * 2] __attribute__((aligned(4)));

enum { DEMO_TEXT, DEMO_BARS, DEMO_PATTERN, DEMO_SQUARE, DEMO_SPRITE, DEMO_ROWS };
static struct { uint8_t demo, fmt, size, delta; } cfg = {DEMO_TEXT, PX_FMT_RGB332, 0, 0};
static uint8_t strip[MAXW * 16 * 2] __attribute__((aligned(4)));  // 16-row strip: the only buffer the rows demo needs
static bool keys[16];
static float sq_x = 100, sq_y = 60;
static uint8_t sq_col = C_YELLOW;

static void size_of(uint16_t *w, uint16_t *h) {
    *w = cfg.size ? 320 : 240;
    *h = cfg.size ? 240 : 135;
}

static void draw_bars(gfx_t *g, bool with_text) {
    static const uint8_t bars[8] = {C_WHITE, C_YELLOW, C_CYAN, C_GREEN, C_MAGENTA, C_RED, C_BLUE, C_BLACK};
    int bh = g->h * 2 / 3;
    gfx_rect(g, 0, 0, g->w, g->h, C_DARK);
    for (int i = 0; i < 8; i++) gfx_rect(g, i * g->w / 8, 0, (i + 1) * g->w / 8 - i * g->w / 8, bh, bars[i]);
    for (int x = 0; x < g->w; x++) gfx_rect(g, x, bh, 1, g->h / 8, (uint8_t)(x * 255 / g->w));  // grey-ish ramp
    if (with_text) {
        char s[40];
        snprintf(s, sizeof s, "%dX%d %s", g->w, g->h, g->fmt ? "RGB565" : "RGB332");
        int sc = 2;
        gfx_text(g, (g->w - gfx_text_width(s, sc)) / 2, g->h - 24, s, C_WHITE, sc);
    }
}

static void render(gfx_t *g, uint32_t frame, float dt) {
    switch (cfg.demo) {
    case DEMO_BARS: draw_bars(g, true); break;
    case DEMO_PATTERN: gfx_pattern(g, frame); break;
    case DEMO_SQUARE: {
        float v = 90.0f * dt;
        if (keys[KEY_W] || keys[KEY_UP]) sq_y -= v;
        if (keys[KEY_S] || keys[KEY_DOWN]) sq_y += v;
        if (keys[KEY_A] || keys[KEY_LEFT]) sq_x -= v;
        if (keys[KEY_D] || keys[KEY_RIGHT]) sq_x += v;
        if (sq_x < 0) sq_x = 0;
        if (sq_y < 0) sq_y = 0;
        if (sq_x > g->w - 16) sq_x = g->w - 16;
        if (sq_y > g->h - 16) sq_y = g->h - 16;
        gfx_rect(g, 0, 0, g->w, g->h, C_DARK);
        for (int x = 0; x < g->w; x += 20) gfx_rect(g, x, 0, 1, g->h, C_GRAY);
        for (int y = 0; y < g->h; y += 20) gfx_rect(g, 0, y, g->w, 1, C_GRAY);
        gfx_text(g, 4, 4, "WASD/ARROWS MOVE  SPACE COLOUR  ENTER RESET", C_WHITE, 1);
        gfx_rect(g, (int)sq_x, (int)sq_y, 16, 16, sq_col);
        break;
    }
    case DEMO_SPRITE: {  // static scene + one bouncing sprite + frame counter: a typical "game" frame
        draw_bars(g, false);
        int rx = g->w - 24, ry = g->h - 24 - 16;
        int px = (int)(frame * 2) % (2 * rx), py = (int)(frame * 1) % (2 * ry);
        px = px > rx ? 2 * rx - px : px;
        py = py > ry ? 2 * ry - py : py;
        gfx_rect(g, px, py, 24, 24, C_WHITE);
        gfx_rect(g, px + 4, py + 4, 16, 16, C_RED);
        char s[16];
        snprintf(s, sizeof s, "F%lu", (unsigned long)frame);
        gfx_text(g, 4, g->h - 12, s, C_WHITE, 1);
        break;
    }
    default: break;
    }
}

static void apply_cmd(uint8_t code, uint8_t v) {
    switch (code) {
    case CMD_DEMO: cfg.demo = v; break;
    case CMD_FORMAT: cfg.fmt = v ? PX_FMT_RGB565 : PX_FMT_RGB332; display_set_format(cfg.fmt); break;
    case CMD_SIZE: cfg.size = v ? 1 : 0; break;
    case CMD_DELTA: cfg.delta = v ? 1 : 0; break;
    }
    display_force_keyframe();
}

int main(void) {
    gfx_init();
    display_init();
    input_init();

    uint32_t frame = 0, fps_frames = 0;
    uint64_t t_last = time_us_64(), t_fps = t_last, bytes_fps = 0;
    int cur = 0;
    for (;;) {
        input_event e;
        while (input_poll(&e)) {
            if (e.kind == IN_KIND_CMD) apply_cmd(e.code, e.value);
            else if (e.code < 16) {
                keys[e.code] = e.value;
                if (e.value && e.code == KEY_SPACE) sq_col = (uint8_t)(sq_col * 5 + 0x31) | 0x40;
                if (e.value && e.code == KEY_ENTER) { sq_x = 100; sq_y = 60; }
            }
        }
        uint64_t now = time_us_64();
        if (!display_connected()) { t_fps = now; continue; }

        if (cfg.demo == DEMO_TEXT) {  // milestone 1: one text line per second
            if (now - t_fps >= 1000000) {
                t_fps = now;
                display_print("hello from pico2, uptime %lu s", (unsigned long)(now / 1000000));
            }
            continue;
        }
        if (cfg.demo == DEMO_BARS && frame > 0 && !cfg.delta) { /* static: keep sending, USB-bound */ }

        uint16_t w, h;
        size_of(&w, &h);
        if (cfg.demo == DEMO_ROWS) {  // no full frame buffer: draw and send 16 rows at a time
            bool ok = true;
            for (uint16_t y0 = 0; y0 < h && ok; y0 += 16) {
                uint16_t rows = h - y0 < 16 ? h - y0 : 16;
                gfx_t s = {strip, w, rows, cfg.fmt};
                gfx_pattern_at(&s, frame, y0);
                ok = display_send_rows(strip, y0, rows, w, h, y0 + rows >= h);
            }
            if (ok) { fps_frames++; frame++; }
            goto stats;
        }
        gfx_t g = {fb[cur], w, h, cfg.fmt};
        render(&g, frame, (now - t_last) / 1e6f);
        t_last = now;
        bool ok = cfg.delta ? display_send_frame_delta(fb[cur ^ 1], fb[cur], w, h)
                            : display_send_frame(fb[cur], w, h);
        if (ok) { cur ^= 1; fps_frames++; frame++; }
        // the frame we just sent is now the "previous" one for the next delta

    stats:
        now = time_us_64();
        if (now - t_fps >= 1000000) {
            uint64_t b = display_bytes_sent();
            display_print("PICO fps=%lu kBps=%lu", (unsigned long)fps_frames, (unsigned long)((b - bytes_fps) / 1000));
            bytes_fps = b; fps_frames = 0; t_fps = now;
        }
    }
}
