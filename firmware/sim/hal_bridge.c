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
static uint8_t c8[SCREEN_W * SCREEN_H], p8[SCREEN_W * SCREEN_H];  // the same picture as RGB332 (1 byte per pixel)

uint32_t hal_time_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000000u + ts.tv_nsec / 1000u);
}
void hal_present_rect(const uint16_t *fb, rect_t r) {
    for (int y = r.y; y < r.y + r.h; y++) memcpy(&lcd[y * SCREEN_W + r.x], &fb[y * SCREEN_W + r.x], (size_t)r.w * 2);
}
void hal_audio(const int16_t *s, int n) { (void)s; (void)n; }

// The same controls as the Mac window build of the game (hal_sdl.c, sticks build): see README "Play LIGHTKEEP".
static uint8_t hid[256];
static int mdx, mdy, wheel, mbtn;
static uint16_t tap;
#define H(sc) hid[sc]

static void fill(input_t *in) {
    uint16_t held = 0;
    for (int sc = 4; sc <= 101; sc++) if (hid[sc]) input_key_set(in, key_from_hid(sc));
    for (int sc = 224; sc <= 231; sc++) if (hid[sc]) input_key_set(in, key_from_hid(sc));
    in->lx = (int8_t)((H(7) ? 127 : 0) - (H(4) ? 127 : 0));   // D, A
    in->ly = (int8_t)((H(26) ? 127 : 0) - (H(22) ? 127 : 0)); // W, S
    in->mx = (int16_t)mdx; in->my = (int16_t)mdy; mdx = mdy = 0;
    in->mbtn = (uint8_t)(mbtn & 7);
    int w = wheel < -127 ? -127 : wheel > 127 ? 127 : wheel; in->wheel = (int8_t)w; wheel -= w;
    if (H(82) || H(9))  held |= BTN_UP;      // up arrow, F
    if (H(81) || H(10)) held |= BTN_DOWN;    // down arrow, G
    if (H(80)) held |= BTN_LEFT;
    if (H(79)) held |= BTN_RIGHT;
    if (H(44) || H(40)) held |= BTN_A;       // space, enter
    if (H(225) || H(229)) held |= BTN_SNEAK; // shift
    if (H(29) || H(27)) held |= BTN_X;       // Z, X
    if (H(6)) held |= BTN_Y;                 // C
    if (H(5) || H(42)) held |= BTN_B;        // B, backspace
    if (mbtn & 1) held |= BTN_R;             // left click
    if (mbtn & 2) held |= BTN_L;             // right click
    if (H(8) || H(11) || H(43)) held |= BTN_SELECT;  // E, H, Tab
    if (H(16)) held |= BTN_SNEAK;            // M
    if (H(20)) held |= BTN_KEY_L;            // Q
    if (H(21)) held |= BTN_KEY_R;            // R
    in->held = held | tap; tap = 0;
}

int main(void) {
    display_init();
    display_set_format(PX_FMT_RGB565);
    display_set_packed(true);
    runner_init();
    int frames = 0;
    uint64_t t0 = hal_time_us(), last = t0;
    while (1) {
        input_event e;
        while (input_poll(&e)) {
            if (e.kind == IN_KIND_HID) {
                if (e.value && !hid[e.code] && e.code == 41) tap |= BTN_START;  // Esc: pause
                hid[e.code] = e.value;
            } else if (e.kind == IN_KIND_CMD && e.code == CMD_FORMAT) { display_set_format(e.value ? PX_FMT_RGB565 : PX_FMT_RGB332); display_force_keyframe(); }
            else if (e.kind == IN_KIND_MOUSE) { mdx += (int8_t)e.code; mdy += (int8_t)e.value; }
            else if (e.kind == IN_KIND_MBTN && e.code < 3) mbtn = e.value ? mbtn | (1 << e.code) : mbtn & ~(1 << e.code);
            else if (e.kind == IN_KIND_WHEEL) { int d = (int8_t)e.code; wheel += d; tap |= d > 0 ? BTN_X | BTN_WHEEL : BTN_Y | BTN_WHEEL; }
        }
        input_t in;
        memset(&in, 0, sizeof in);
        fill(&in);
        runner_step(in);
        if (display_connected()) {
            if (display_format() == PX_FMT_RGB565) {
                display_send_frame_delta((const uint8_t *)prev, (const uint8_t *)lcd, SCREEN_W, SCREEN_H);
                memcpy(prev, lcd, sizeof lcd);
            } else {
                for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
                    uint16_t c = lcd[i];
                    c8[i] = (uint8_t)(((c >> 8) & 0xE0) | ((c >> 6) & 0x1C) | ((c >> 3) & 3));
                }
                display_send_frame_delta(p8, c8, SCREEN_W, SCREEN_H);
                memcpy(p8, c8, sizeof c8);
            }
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
