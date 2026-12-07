// Mac stand-in for pico/stdlib.h (host simulation only)
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
uint32_t time_us_32(void);
uint64_t time_us_64(void);
