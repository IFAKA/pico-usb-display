// Runs the REAL firmware (main.c, display.c, input.c, gfx.c) on the Mac. A pty plays the USB cable.
// The link is throttled to PICO_SIM_MBPS (default 1.0) MB/s: an ASSUMED USB speed, never a measurement.
#define _DARWIN_C_SOURCE
#include "tusb.h"
#include "pico/stdlib.h"
#include <fcntl.h>
#include <stdlib.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <util.h>

#define FIFO 4096
static int m = -1;
static uint8_t fifo[FIFO];
static uint32_t flen;
static bool connected;
static double rate, credit;
static uint64_t t_prev;

uint64_t time_us_64(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000u + t.tv_nsec / 1000; }
uint32_t time_us_32(void) { return (uint32_t)time_us_64(); }

void tusb_init(void) {
    int s;
    struct termios tio;
    cfmakeraw(&tio);
    if (openpty(&m, &s, NULL, &tio, NULL) < 0) { perror("openpty"); exit(1); }
    fcntl(m, F_SETFL, O_NONBLOCK);
    const char *pf = getenv("PICO_SIM_PORTFILE"), *r = getenv("PICO_SIM_MBPS");
    rate = (r ? atof(r) : 1.0) * 1e6;
    if (pf) { FILE *f = fopen(pf, "w"); fprintf(f, "%s", ttyname(s)); fclose(f); }
    else printf("%s\n", ttyname(s));
    fflush(stdout);
    t_prev = time_us_64();
}

static void drain(void) {  // move FIFO bytes to the pty, no faster than the simulated link
    uint64_t now = time_us_64();
    credit += (now - t_prev) * 1e-6 * rate;
    if (credit > 4096) credit = 4096;  // no big bursts, like a real endpoint
    t_prev = now;
    uint32_t n = flen < (uint32_t)credit ? flen : (uint32_t)credit;
    if (!n) return;
    ssize_t w = write(m, fifo, n);
    if (w <= 0) return;
    memmove(fifo, fifo + w, flen - (uint32_t)w);
    flen -= (uint32_t)w;
    credit -= (double)w;
}

void tud_task(void) { drain(); }
uint32_t tud_cdc_write_flush(void) { drain(); return 0; }
bool tud_cdc_connected(void) { return connected; }  // true once the viewer has sent its first byte
uint32_t tud_cdc_write_available(void) { return FIFO - flen; }
uint32_t tud_cdc_write(const void *p, uint32_t n) {
    if (n > FIFO - flen) n = FIFO - flen;
    memcpy(fifo + flen, p, n);
    flen += n;
    return n;
}
static int peeked = -1;  // FIONREAD is unreliable on a macOS pty master, so read one byte ahead
uint32_t tud_cdc_available(void) {
    if (peeked < 0) {
        uint8_t c;
        if (read(m, &c, 1) == 1) peeked = c;
    }
    if (peeked >= 0) connected = true;
    return peeked >= 0;
}
uint32_t tud_cdc_read(void *p, uint32_t n) {
    uint8_t *o = p;
    uint32_t k = 0;
    if (n && peeked >= 0) { o[k++] = (uint8_t)peeked; peeked = -1; }
    if (k < n) { ssize_t r = read(m, o + k, n - k); if (r > 0) k += (uint32_t)r; }
    return k;
}
