// Mac stand-in for the few TinyUSB calls the firmware uses (host simulation only)
#pragma once
#include <stdbool.h>
#include <stdint.h>
void tusb_init(void);
void tud_task(void);
bool tud_cdc_connected(void);
uint32_t tud_cdc_write_available(void);
uint32_t tud_cdc_write(const void *p, uint32_t n);
uint32_t tud_cdc_write_flush(void);
uint32_t tud_cdc_available(void);
uint32_t tud_cdc_read(void *p, uint32_t n);
