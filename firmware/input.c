#include "input.h"
#include "display.h"
#include "tusb.h"

#define QN 64
static input_event q[QN];
static uint32_t qh, qt;
static uint8_t msg[4];
static uint8_t have;

void input_init(void) { have = 0; qh = qt = 0; }

static void push(uint8_t kind, uint8_t code, uint8_t value) {
    if (qt - qh == QN) return;  // full: drop
    q[qt++ % QN] = (input_event){kind, code, value};
}

bool input_poll(input_event *e) {
    tud_task();
    while (tud_cdc_available()) {
        uint8_t c;
        if (tud_cdc_read(&c, 1) != 1) break;
        if (have == 0 && c != IN_SYNC) continue;  // resync: wait for the sync byte
        msg[have++] = c;
        if (have == 4) {
            have = 0;
            if (msg[1] >= IN_KIND_KEY && msg[1] <= IN_KIND_WHEEL) push(msg[1], msg[2], msg[3]);
        }
    }
    if (qh == qt) return false;
    *e = q[qh++ % QN];
    return true;
}
