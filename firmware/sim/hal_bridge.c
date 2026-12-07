// LIGHTKEEP host that shows the game through the USB bridge: picture out over the pty "USB", keys in.
// Built only by lightkeep.sh; nothing in the LIGHTKEEP repo is changed.
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "hal.h"
#include "runner.h"
#include "display.h"
#include "input.h"
#include "svc_mem.h"  // saves live in RAM: gone when the game stops

static uint16_t lcd[SCREEN_W * SCREEN_H], prev[SCREEN_W * SCREEN_H];

uint32_t hal_time_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000000u + ts.tv_nsec / 1000u);
}
void hal_present_rect(const uint16_t *fb, rect_t r) {
    for (int y = r.y; y < r.y + r.h; y++) memcpy(&lcd[y * SCREEN_W + r.x], &fb[y * SCREEN_W + r.x], (size_t)r.w * 2);
}
void hal_audio(const int16_t *s, int n) { (void)s; (void)n; }

static uint32_t down;  // bit per KEY_* id
static uint16_t buttons(void) {
#define K(id) ((down >> (id)) & 1)
    uint16_t b = 0;
    if (K(PXK_W) || K(PXK_UP))    b |= BTN_UP;
    if (K(PXK_S) || K(PXK_DOWN))  b |= BTN_DOWN;
    if (K(PXK_A) || K(PXK_LEFT))  b |= BTN_LEFT;
    if (K(PXK_D) || K(PXK_RIGHT)) b |= BTN_RIGHT;
    if (K(PXK_K) || K(PXK_Z))     b |= BTN_A;
    if (K(PXK_J) || K(PXK_X))     b |= BTN_B;
    if (K(PXK_SPACE) || K(PXK_ENTER)) b |= BTN_START;
    if (K(PXK_Q) || K(PXK_E))     b |= BTN_SELECT;
    return b;
}

int main(void) {
    display_init();
    display_set_format(PX_FMT_RGB565);
    runner_init();
    int frames = 0;
    uint64_t t0 = hal_time_us(), last = t0;
    while (1) {
        input_event e;
        while (input_poll(&e))
            if (e.kind == IN_KIND_KEY && e.code < 32) down = e.value ? down | (1u << e.code) : down & ~(1u << e.code);
        input_t in;
        memset(&in, 0, sizeof in);
        in.held = buttons();
        runner_step(in);
        if (display_connected()) {
            display_send_frame_delta((const uint8_t *)prev, (const uint8_t *)lcd, SCREEN_W, SCREEN_H);
            memcpy(prev, lcd, sizeof lcd);
        } else display_poll();
        frames++;
        uint64_t now = hal_time_us();
        if (now - t0 > 1000000) { display_print("LIGHTKEEP game steps/s=%d", frames); frames = 0; t0 = now; }
        // pace to 30 steps/s
        int64_t wait = 33333 - (int64_t)(now - last);
        if (wait > 0) { struct timespec s = {0, (long)wait * 1000}; nanosleep(&s, NULL); }
        last = hal_time_us();
    }
}
