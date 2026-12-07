// Key events from the Mac viewer.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "protocol.h"

typedef struct {
    uint8_t kind;   // IN_KIND_KEY or IN_KIND_CMD
    uint8_t code;   // KEY_* or CMD_*
    uint8_t value;  // key: 1 down / 0 up; cmd: argument
} input_event;

void input_init(void);
bool input_poll(input_event *e);  // true and fills *e if an event was waiting (non-blocking)
